# SPDX-License-Identifier: Apache-2.0
"""One 60 Hz owner, one nonblocking duplex stream per snapshot viewer."""

import base64
from collections import deque
from contextlib import ExitStack, contextmanager
import heapq
import signal
import socket
import time
import uuid

import duo_wire as wire
from duo import DEFAULT_PORT, child, host_simulator, simulator
from duo_codec import Codec
from duo_stats import RoomStats
from duo_http import CANCEL, HOLD_TIMEOUT, STAGE_ACTIONS
from duo_network import LOOPBACK, RETRY_DELAY, STEP_TIMEOUT, Link, Network

PROTOCOL = 6  # 16-bit completion mask in frames and receipts.
POLL = 0.002


class SnapshotNetwork(Network):
    def __init__(self, profile, seed):
        super().__init__(profile, seed)
        self.ack_seq = self.snapshots = self.smooth = 0

    def snapshot(self):
        data = super().snapshot()
        with self.lock:
            data.update(mode="snapshot", ack_seq=self.ack_seq, snapshots=self.snapshots, smooth=self.smooth)
        return data

    def acknowledge(self, seq, smooth):
        with self.lock:
            self.ack_seq = max(self.ack_seq, seq)
            self.smooth = max(self.smooth, smooth)


class Viewer:
    """Decode on the guest's C thread. Only the displayed pixels are interpolated."""

    def __init__(self, node, trace=None):
        self.node = node
        self.trace = trace
        self.codec = Codec(node.runtime)
        self.smooth = 0
        self.receipts = deque(maxlen=wire.HISTORY)
        self.packet = self.previous = None
        self.epoch = None

    def restore(self, frame):
        seq, epoch, demo, packet, expected = frame
        self.codec.load(packet)
        node = self.node
        node.runtime.frames = seq
        node.capture(seq, demo)
        if node.signature != expected:
            raise RuntimeError(f"Snapshot {seq}: {node.signature} != {expected}")
        if self.trace is not None:
            # An ACK may be lost even after this process verified the entire bundle.
            self.trace.write(f"{seq} {node.signature[0]} {node.signature[1]}\n")
        self.receipts.append((seq, node.signature))
        self.packet = packet
        if epoch != self.epoch:
            self.epoch = epoch
            self.inputs = deque()
            self.number = self.mask = 0
            node.preview.inputs.sample(True)
        node.state.update(synced=True, error="")

    def baseline(self, link, frame):
        self.receipts.clear()
        self.previous = None
        if self.compact:
            frame[3] = base64.b64decode(frame[3], validate=True)
        self.restore(frame)
        self.node.preview.publish(self.node.state, self.node.pixels)
        self.node.preview.set_connected(True)
        link.send("ready", frame[0], self.node.signature)
        link.sock.setblocking(False)

    def display(self):
        node = self.node
        pixels, alpha = node.pixels, 1.0
        if self.previous:
            now = time.perf_counter()
            if now < self.next_draw:
                return
            alpha = min(1.0, 0.2 + (now - self.start) * 60)
            pixels = self.codec.smooth(self.previous, alpha)
            if pixels == node.pixels:
                self.previous, alpha = None, 1.0
            else:
                self.smooth += 1
                self.next_draw = now + 0.006
        node.preview.publish({**node.state, "render_alpha": alpha}, pixels)

    def accept(self, frames, ack):
        seq = self.node.state["seq"]
        if frames[-1][0] <= seq:
            return  # Out-of-order and duplicated bundles cannot rewind the view.
        before, epoch = self.packet, self.epoch
        for frame in frames:
            if frame[0] > seq:
                self.restore(frame)
        while self.inputs and self.inputs[0][0] <= ack:
            self.inputs.popleft()
        self.previous = before if self.epoch == epoch else None
        self.next_draw = self.start = time.perf_counter()
        self.display()

    def run(self, link):
        deadline = 0
        while True:
            changed = False
            for kind, *fields in link.poll():
                if kind == "freeze":
                    self.node.preview.set_connected(False)
                    link.sock.settimeout(STEP_TIMEOUT + 5)
                    link.flush()
                    link.send("frozen", fields[0])
                    return
                if kind == "patch" and self.compact:
                    frames, ack = wire.unpack_bundle(fields[0], self.node.state["seq"], self.packet)
                    if frames:
                        self.accept(frames, ack)
                elif kind == "snapshot" and not self.compact:
                    self.accept(*fields)
                else:
                    raise RuntimeError(f"Unexpected message {kind}")
                changed = True
            if self.previous:
                self.display()
            if len(self.inputs) < wire.MAX_EDGES:
                _, mask = self.node.preview.inputs.sample(bool(self.node.state["demo"]))
                if self.mask != mask:
                    self.mask = mask
                    self.number += 1
                    self.inputs.append((self.number, mask))
                    changed = True
            now = time.perf_counter()
            if changed or now >= deadline:
                # Resend every unacknowledged transition, including a quick key-up.
                if self.compact:
                    payload = wire.pack_input(
                        self.epoch, self.inputs, self.number, self.mask, self.receipts, self.smooth
                    )
                    link.queue(wire.INPUT, payload)
                else:
                    link.queue(
                        "input", self.epoch, list(self.inputs), self.number, self.mask, list(self.receipts), self.smooth
                    )
                deadline = now + (0.010 if self.inputs else 0.080)
            time.sleep(POLL)


def guest(sock, port, level, rendezvous, seat, players, trace_dir=None):
    signal.signal(signal.SIGINT, signal.SIG_IGN)
    link = Link(sock)
    try:
        with simulator(port, seat, level, players) as node, ExitStack() as files:
            trace = None
            if trace_dir is not None:
                path = trace_dir / f"{players}p-viewer-{seat+1}.log"
                trace = files.enter_context(path.open("w", encoding="ascii"))
            viewer = Viewer(node, trace)
            link.send("join", PROTOCOL, node.preview.server_port, node.pid, node.signature)
            ports, room_id, frame, viewer.compact = link.receive("start", PROTOCOL)
            with node.preview.serving(ports):
                while True:
                    viewer.baseline(link, frame)
                    try:
                        viewer.run(link)
                        (frame,) = link.receive("baseline", PROTOCOL)
                    except OSError:
                        node.preview.set_connected(False)
                        link.close()
                        if not rendezvous.poll(15):
                            return
                        address = rendezvous.recv()
                        sock = socket.create_connection((LOOPBACK, address), timeout=STEP_TIMEOUT)
                        link = Link(sock, link.generation + 1)
                        link.send("resume", PROTOCOL, room_id, node.pid)
                        (frame,) = link.receive("baseline", PROTOCOL)
    except (EOFError, ConnectionError, TimeoutError):
        return
    finally:
        link.close()
        rendezvous.close()


class Channel:
    """All mutable per-guest state is owned by the room's simulation thread."""

    def __init__(self, link, rendezvous, seat, network):
        self.link, self.rendezvous = link, rendezvous
        self.seat, self.network = seat, network
        self.port, self.pid, self.initial = link.receive("join", PROTOCOL)
        self.events = []
        self.order = self.prior_bytes = 0
        self.verified = {}

    @property
    def tx_bytes(self):
        return self.prior_bytes + self.link.tx_bytes

    def clear_input(self):
        self.ack_input = self.held = 0
        self.expires = 0
        self.pending = deque()

    def sample(self, now):
        if now >= self.expires:
            cancel = bool(self.held & 4)
            self.held = 0
            self.pending.clear()
            if cancel:
                return CANCEL
        elif self.pending:
            self.held = self.pending.popleft()
        return self.held

    def verify(self, seq, signature):
        expected = self.room.expected.get(seq)
        if expected != signature:
            raise RuntimeError(f"P{self.seat + 1} mismatch at step {seq}: {signature} vs {expected}")
        self.verified[seq] = signature[0]

    def ready(self):
        (signature,) = self.link.receive("ready", self.room.seq)
        self.verify(self.room.seq, signature)
        self.network.acknowledge(self.room.seq, 0)
        self.link.sock.setblocking(False)
        self.last_progress = self.last_reply = self.last_sent = time.perf_counter()

    def freeze(self):
        link = self.link
        link.sock.settimeout(STEP_TIMEOUT)
        link.flush()
        link.send("freeze", self.room.seq)
        while True:
            message = link.read()
            if message == ["frozen", self.room.seq]:
                return
            if message[0] != "input":
                raise RuntimeError("Unexpected message during freeze")

    def close_link(self):
        self.prior_bytes = self.tx_bytes
        self.link.close()

    def rejoin(self):
        self.network.recovering()
        with socket.create_server((LOOPBACK, 0)) as listener:
            listener.settimeout(STEP_TIMEOUT)
            self.rendezvous.send(listener.getsockname()[1])
            sock, _ = listener.accept()
        self.link = Link(sock, self.network.generation)
        room_id, pid = self.link.receive("resume", PROTOCOL)
        if (room_id, pid) != (self.room.room_id, self.pid):
            raise RuntimeError("Cannot resume an unrelated viewer")

    def schedule(self, seq, kind, data):
        wait, accepted = self.network.plan(seq, kind)
        if accepted:
            self.order += 1
            heapq.heappush(self.events, (time.perf_counter() + wait, self.order, kind, data))

    def transmit(self):
        self.last_sent = time.perf_counter()
        with self.network.lock:
            self.network.snapshots += 1
        if self.room.compact:
            data = self.room.history.bundle(self.network.ack_seq, self.ack_input)
        else:
            frames = [f for f in self.room.history if f[0] > self.network.ack_seq]
            data = frames, self.ack_input
        self.schedule(self.room.seq, "snapshot", data)

    def receive(self, epoch, keys, latest, mask_now, receipts, smooth):
        self.last_reply = time.perf_counter()
        for seq, signature in receipts:
            self.verify(seq, signature)
        if receipts[-1][0] > self.network.ack_seq:
            self.last_progress = self.last_reply
        self.network.acknowledge(receipts[-1][0], smooth)
        if epoch != self.room.epoch:
            return
        # The first reply after expiry can arrive between two simulation ticks.
        # Fold a stale net before processing new edges, including a key-up.
        if self.last_reply >= self.expires and self.held & 4:
            self.pending.clear()
            self.pending.append(CANCEL)
            if self.ack_input == latest and mask_now & 3:
                self.pending.append(mask_now & 3)
        for number, mask in keys:
            if number <= self.ack_input:
                continue
            if number != self.ack_input + 1 or not 0 <= mask <= CANCEL:
                raise RuntimeError("Invalid input transition")
            if len(self.pending) >= 16:
                break  # Leave the rest unacknowledged for the next bundle.
            self.pending.append(mask)
            self.ack_input = number
        if not self.pending and self.ack_input == latest and self.last_reply >= self.expires:
            # A silent uplink may have expired a held direction. Never synthesize a jump.
            self.held = mask_now & 3
        self.expires = self.last_reply + HOLD_TIMEOUT

    def service(self):
        for kind, *fields in self.link.poll():
            if kind != "input":
                raise RuntimeError(f"Unexpected message {kind}")
            # Target test drops at an actual unacknowledged edge, regardless of host timing.
            keys = fields[1]
            self.schedule(keys[0][0] if keys else 0, kind, fields)
        now = time.perf_counter()
        if self.network.ack_seq == self.room.seq:
            self.last_progress = now
        if now - min(self.last_reply, self.last_progress) > STEP_TIMEOUT:
            raise TimeoutError("Viewer stopped responding")
        if now - self.last_sent >= RETRY_DELAY and self.network.ack_seq < self.room.seq:
            self.network.retry()
            self.transmit()
        while self.events and self.events[0][0] <= now:
            _, _, kind, data = heapq.heappop(self.events)
            if kind == "snapshot":
                if self.room.compact:
                    self.link.queue(wire.PATCH, data)
                else:
                    self.link.queue(kind, *data)
            else:
                self.receive(*data)


class SnapshotRoom:
    """One authority and clock, with separate queues, faults and receipts for every guest."""

    def __init__(self, owner, peers, compact):
        self.owner, self.peers = owner, peers
        self.ports = (owner.preview.server_port, *(p.port for p in peers))
        self.pids = (owner.pid, *(p.pid for p in peers))
        self.codec = Codec(owner.runtime)
        self.room_id = uuid.uuid4().hex
        self.seq = self.epoch = 0
        self.demo = self.shown_demo = -1
        self.cancel_after_cut = False
        self.interval = 1 / owner.state["tick_hz"]
        self.compact = compact
        self.history = wire.History() if compact else deque(maxlen=wire.HISTORY)
        self.expected = {}
        self.stats = RoomStats(peers)
        self.network = peers[0].network if len(peers) == 1 else self.stats
        owner.preview.network = self.stats
        self.clear_input()
        frame = self.record(baseline=True)
        for peer in peers:
            peer.room = self
            peer.link.send("start", PROTOCOL, self.ports, self.room_id, frame, compact)
        self.ready()

    # Keep the two-seat diagnostics used by check_snapshot_inputs and check_snapshots.
    @property
    def verified(self):
        return self.peers[0].verified

    @property
    def link(self):
        return self.peers[0].link

    @property
    def ack_input(self):
        return self.peers[0].ack_input

    def clear_input(self):
        self.epoch += 1
        for peer in self.peers:
            peer.clear_input()

    def record(self, baseline=False):
        packet = self.codec.pack_bytes() if self.compact else self.codec.pack()
        frame = (self.seq, self.epoch, self.shown_demo, packet, self.owner.signature)
        self.history.append(frame)
        self.expected[self.seq] = self.owner.signature
        self.expected.pop(self.seq - 2048, None)
        for peer in self.peers:
            peer.verified.pop(self.seq - 2048, None)
        if baseline and self.compact:
            return (*frame[:3], base64.b64encode(packet).decode("ascii"), frame[4])
        return frame

    def ready(self):
        for peer in self.peers:
            peer.ready()
        self.owner.preview.set_connected(True)
        self.deadline = None
        self.stats.reset()

    def reconnect(self, failed, downtime):
        # Freeze the whole team. Only damaged streams are replaced. Healthy
        # streams drain up to a barrier so no pre-cut input can cross it.
        self.owner.preview.set_connected(False)
        self.cancel_after_cut = True
        self.clear_input()
        lost = []
        for peer in self.peers:
            peer.events.clear()
            if peer is not failed:
                try:
                    peer.freeze()
                    continue
                except OSError:
                    pass
            peer.network.disconnect()
            peer.close_link()
            lost.append(peer)
        time.sleep(downtime)
        for peer in lost:
            peer.rejoin()
        self.history.clear()
        frame = self.record(baseline=True)
        for peer in self.peers:
            peer.link.send("baseline", PROTOCOL, frame)
        self.ready()

    def pump(self, duration):
        """Service all streams until a wall-clock deadline without advancing physics."""
        end = time.perf_counter() + duration
        while True:
            for peer in self.peers:
                try:
                    peer.service()
                except OSError:
                    self.reconnect(peer, 0.75)
                    return
            remaining = end - time.perf_counter()
            if remaining <= 0:
                return
            time.sleep(min(POLL, remaining))

    def step(self, command=0, masks=None):
        for peer in self.peers:
            if peer.network.take_cut():
                self.reconnect(peer, 2.0)
        if self.deadline is None:
            self.deadline = time.perf_counter()
        self.pump(max(0, self.deadline - time.perf_counter()))
        now = time.perf_counter()
        if self.deadline is None or now - self.deadline > 2 * self.interval:
            self.deadline = now
        self.deadline += self.interval

        if masks is None:
            command, local = self.owner.preview.inputs.sample()
            masks = (local, *(peer.sample(now) for peer in self.peers))
        if len(masks) != self.owner.count:
            raise ValueError("One input mask is required per seat")
        demo_code, script = self.owner.demonstration()
        if command:
            self.clear_input()
            self.demo = 0 if command == 86 else -1
            if command == 86:
                command = demo_code
            masks = (0,) * self.owner.count
        self.shown_demo = self.demo
        if self.demo >= 0:
            masks = script[self.demo][0]
            self.demo += 1
            if self.demo == len(script):
                self.demo = -1
                self.clear_input()

        self.seq += 1
        if self.cancel_after_cut:
            self.cancel_after_cut = False
            if self.owner.state["level"] in STAGE_ACTIONS and self.shown_demo < 0:
                for seat in range(self.owner.count):
                    self.owner.runtime.action(120 + seat, True)
        retrying = self.owner.state["retry"]
        self.owner.apply(self.seq, command, masks, self.shown_demo)
        # Late net presses must never trigger a jump in a new movement phase.
        if self.owner.changed_task or (retrying and not self.owner.state["retry"]):
            self.clear_input()
        self.owner.state.update(synced=True, error="")
        self.owner.preview.publish(self.owner.state, self.owner.pixels)
        self.record()
        for peer in self.peers:
            try:
                peer.transmit()
                peer.service()
            except OSError:
                self.reconnect(peer, 0.75)
                break
        for peer in self.peers:
            peer.network.confirmed()
        self.work_ms = (time.perf_counter() - now) * 1000
        self.stats.sample()
        return self.owner.state


@contextmanager
def snapshot_room(port=DEFAULT_PORT, level=3, *, profile="normal", seed=20261229,
                  players=2, compact=True, trace_dir=None):
    if players not in (2, 6):
        raise ValueError("Snapshot rooms support 2 or 6 players")
    with host_simulator(port, level, players) as owner, ExitStack() as stack:
        peers = []
        for seat in range(1, players):
            # Wait for each native build before starting the next one. The join
            # reply includes the actual ephemeral HTTP port used in tests.
            link, sender = stack.enter_context(child(guest, port, level, seat, seat, players, trace_dir))
            peer = Channel(link, sender, seat, SnapshotNetwork(profile, seed + seat - 1))
            owner.confirm(peer.initial)
            peers.append(peer)
            stack.callback(peer.close_link)
        room = SnapshotRoom(owner, peers, compact)
        with owner.preview.serving(room.ports):
            yield room
