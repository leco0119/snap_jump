# SPDX-License-Identifier: Apache-2.0
"""Faults at game-message boundaries on one private loopback TCP connection."""

from __future__ import annotations

import json
import random
import socket
import threading
import time
from collections import deque

import duo_wire as wire

# Nominal one-way delay, uniform jitter (+/-), message loss percentage.
PROFILES = {"normal": (0, 0, 0), "delay": (10, 3, 0), "loss": (0, 0, 10), "poor": (25, 10, 10)}
STEP_TIMEOUT = 4
RETRY_DELAY = 0.040
LOOPBACK = "127.0.0.1"


class Network:
    """One simulator thread drives the link. HTTP threads may select a preset or request a cut."""

    def __init__(self, profile, seed):
        self.lock = threading.Lock()
        self.rng = random.Random(seed)
        self.forced = {}
        self.profile = profile
        self.status = "online"
        self.cut = False
        self.generation = self.reconnects = self.sent = self.dropped = self.retries = 0
        self.samples = deque(maxlen=90)

    def snapshot(self):
        with self.lock:
            delay, jitter, loss = PROFILES[self.profile]
            hz = 0
            if self.status == "online" and len(self.samples) > 1:
                hz = (len(self.samples) - 1) / max(0.001, self.samples[-1] - self.samples[0])
            return dict(
                profile=self.profile,
                delay_ms=delay,
                jitter_ms=jitter,
                loss_pct=loss,
                sent=self.sent,
                dropped=self.dropped,
                retries=self.retries,
                reconnects=self.reconnects,
                generation=self.generation,
                status=self.status,
                hz=round(hz, 1),
            )

    def configure(self, data):
        with self.lock:
            if data == {"cut": True} and data["cut"] is True and self.status == "online":
                self.cut = True
            elif list(data) == ["profile"] and isinstance(data["profile"], str) and data["profile"] in PROFILES:
                self.profile = data["profile"]
                self.samples.clear()
            else:
                return False
        return True

    def take_cut(self):
        with self.lock:
            cut, self.cut = self.cut, False
            return cut

    def disconnect(self):
        with self.lock:
            self.status = "offline"
            self.samples.clear()
            self.generation += 1
            return self.generation

    def recovering(self):
        with self.lock:
            self.status = "recovering"

    def confirmed(self):
        with self.lock:
            if self.status == "recovering":
                self.status = "online"
                self.reconnects += 1
            self.samples.append(time.perf_counter())

    def retry(self):
        with self.lock:
            self.retries += 1

    def force(self, seq, kind, action):
        """Test-only one-shot fault. Natural losses also affect retries."""
        if kind not in ("poll", "keys", "step", "ok", "snapshot", "input") or action not in ("drop", "cut"):
            raise ValueError((seq, kind, action))
        self.forced[seq, kind] = action

    def plan(self, seq, kind):
        # Requests are impaired before send; responses after receive but before
        # the owner acts on them. This never touches the machine's network stack.
        with self.lock:
            delay, jitter, loss = PROFILES[self.profile]
            self.sent += 1
            fault = self.forced.pop((seq, kind), None)
            if loss and not fault and self.rng.random() * 100 < loss:
                fault = "drop"
            if fault == "drop":
                self.dropped += 1
            wait = (delay + self.rng.uniform(-jitter, jitter)) / 1000 if delay else 0
        if fault == "cut":
            raise ConnectionAbortedError(f"Test cut at {seq} {kind}")
        return wait, fault != "drop"

    def deliver(self, seq, kind):
        wait, accepted = self.plan(seq, kind)
        if wait:
            time.sleep(wait)
        return accepted


class Link:
    """Every new TCP connection gets a new generation within the same room."""

    def __init__(self, sock, generation=0):
        self.sock = sock
        self.generation = generation
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        sock.settimeout(STEP_TIMEOUT if generation else 180)
        self.tx_bytes = self.rx_bytes = 0
        self.buffer = bytearray()
        self.pending = bytearray()

    def encode(self, fields):
        return json.dumps([self.generation, *fields], separators=(",", ":")).encode() + b"\n"

    def send(self, *fields):
        # Blocking barriers must follow any unsent suffix of a data message.
        if self.pending:
            self.sock.sendall(self.pending)
            self.tx_bytes += len(self.pending)
            self.pending.clear()
        self.sock.sendall(self.encode(fields))

    def read(self):
        # Binary frames and JSON handshakes can share one TCP read. Leave
        # partial frames buffered when nonblocking recv raises BlockingIOError.
        while True:
            if self.buffer and self.buffer[0] in (wire.PATCH, wire.INPUT):
                if len(self.buffer) >= wire.PREFIX.size:
                    _, size, _ = wire.PREFIX.unpack_from(self.buffer)
                    if size > wire.MAX_MESSAGE:
                        raise ConnectionError("Oversized binary message")
                    end = wire.PREFIX.size + size + wire.CRC.size
                    if len(self.buffer) >= end:
                        message = bytes(self.buffer[:end])
                        del self.buffer[:end]
                        return wire.open_envelope(message, self.generation)
            else:
                if self.buffer and self.buffer[0] != ord("["):
                    raise ConnectionError("Unknown simulator message type")
                end = self.buffer.find(b"\n")
                if end > wire.MAX_MESSAGE or (end < 0 and len(self.buffer) > wire.MAX_MESSAGE):
                    raise ConnectionError("Oversized simulator message")
                if end >= 0:
                    try:
                        fields = json.loads(self.buffer[:end])
                    except (ValueError, RecursionError) as exc:
                        raise ConnectionError("Invalid control message") from exc
                    if len(fields) < 2 or not isinstance(fields[1], str):
                        raise ConnectionError("Invalid simulator message")
                    generation, *message = fields
                    del self.buffer[: end + 1]
                    if generation != self.generation:
                        raise RuntimeError("Stale link generation")
                    return message
            chunk = self.sock.recv(wire.MAX_MESSAGE)
            if not chunk:
                raise ConnectionError("Simulator disconnected")
            self.rx_bytes += len(chunk)
            self.buffer.extend(chunk)

    def receive(self, kind, seq):
        message = self.read()
        if message[:2] != [kind, seq]:
            raise RuntimeError(f"Expected {kind} {seq}, received {message!r}")
        return message[2:]

    def poll(self):
        """Drain complete messages without waiting for another TCP segment."""
        self.flush()
        while True:
            try:
                message = self.read()
            except BlockingIOError:
                return
            yield message

    def queue(self, *fields):
        if fields[0] in (wire.PATCH, wire.INPUT):
            self.pending.extend(wire.envelope(fields[0], self.generation, fields[1]))
        else:
            self.pending.extend(self.encode(fields))
        if len(self.pending) > 65536:
            raise ConnectionError("Peer stopped consuming snapshots")
        self.flush()

    def flush(self):
        if self.pending:
            try:
                sent = self.sock.send(self.pending)
            except BlockingIOError:
                return
            if not sent:
                raise ConnectionError("Simulator disconnected")
            self.tx_bytes += sent
            del self.pending[:sent]

    def close(self):
        self.sock.close()


def local_sockets():
    with socket.create_server((LOOPBACK, 0)) as listener:
        client = socket.create_connection(listener.getsockname(), timeout=STEP_TIMEOUT)
        try:
            server, addr = listener.accept()
            if addr != client.getsockname():
                server.close()
                raise ConnectionError("Unexpected local connection")
            return server, client
        except BaseException:
            client.close()
            raise
