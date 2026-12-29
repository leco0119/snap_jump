#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Deterministic wire checks without a compiler, browser or network."""

from collections import deque
import random
import unittest
from zlib import crc32

import duo_wire as wire
from duo_network import Link


class FragmentedSocket:
    """Short writes and nonblocking reads, including one-byte fragments."""

    def __init__(self):
        self.chunks = deque()
        self.sent = bytearray()

    def recv(self, size):
        if not self.chunks:
            raise BlockingIOError
        return self.chunks.popleft()

    def sendall(self, data):
        self.sent.extend(data)

    def send(self, data):
        self.sent.extend(data[:2])
        return 2

    def setsockopt(self, *args):
        pass

    def settimeout(self, value):
        pass


class WireTests(unittest.TestCase):
    def test_tcp_stream(self):
        sock = FragmentedSocket()
        link = Link(sock, 12)
        payload = bytes(range(256))
        link.queue(wire.PATCH, payload)
        self.assertTrue(link.pending)
        link.send("freeze", 4321)
        self.assertFalse(link.pending)
        self.assertEqual(link.tx_bytes, len(wire.envelope(wire.PATCH, 12, payload)))
        for byte in sock.sent[:-3]:
            sock.chunks.append(bytes([byte]))
            messages = list(link.poll())
            if messages:
                self.assertEqual(messages, [["patch", payload]])
        self.assertLess(len(link.buffer), 30)
        sock.chunks.append(sock.sent[-3:] + sock.sent)
        self.assertEqual(list(link.poll()), [["freeze", 4321], ["patch", payload], ["freeze", 4321]])

    def test_envelope(self):
        packet = wire.envelope(wire.PATCH, 12, b"\n\0[]")
        with self.assertRaises(ConnectionError):
            wire.open_envelope(packet, 11)
        for i in range(len(packet)):
            with self.assertRaises(ConnectionError):
                wire.open_envelope(packet[:i] + bytes([packet[i] ^ 1]) + packet[i + 1 :], 12)

    def test_malformed_stream_is_a_connection_error(self):
        # Both endpoints handle ConnectionError by resetting the link. A stray
        # byte must not be handed to json.loads as an unframed control packet.
        for invalid in (b"\x02\x00\n", b"[\xff]\n", b"[bad]\n", b"[]\n"):
            sock = FragmentedSocket()
            sock.chunks.append(invalid)
            with self.assertRaises(ConnectionError):
                list(Link(sock, 12).poll())

    def test_input(self):
        receipts = [(seq, ["00f33f0c", 1024 | 15]) for seq in (1, 546, 65537, 65538)]
        for n in (0, 1, 2, 32):
            edges = [(65537 - n + i, i % 8) for i in range(n)]
            args = (424242, edges, 65536, 5, receipts, 100000)
            payload = wire.pack_input(*args)
            self.assertEqual(wire.unpack_input(payload), args)
            with self.assertRaises(ConnectionError):
                wire.unpack_input(payload[:-1])

    def test_overlapping_history(self):
        rng = random.Random(73)
        for length in (63, 92):
            history = wire.History()
            trace = {}
            body = bytearray(length)
            for seq in range(65520, 65590):
                # Exercise identical, sparse, dense, and entirely different bodies.
                for i in rng.sample(range(length), (0, 3, 9, length)[seq % 4]):
                    body[i] = rng.randrange(256)
                packet = bytes(body) + wire.CRC.pack(crc32(body))
                frame = (seq, seq // 13, seq % 601 - 1, packet, [f"{seq:08x}", 1024 | (seq % 16)])
                trace[seq] = frame
                history.append(frame)
                if seq < 65533:
                    continue
                for lag in (1, 3, 6, 12):
                    payload = history.bundle(seq - lag, 70000)
                    for seen in range(seq - lag, seq + 1):
                        frames, ack = wire.unpack_bundle(payload, seen, trace[seen][3])
                        start = max(seen + 1, seq - wire.HISTORY + 1)
                        self.assertEqual(frames, [trace[i] for i in range(start, seq + 1)])
                        self.assertEqual(ack, 70000)

    def test_bad_base_and_truncation(self):
        history = wire.History()
        for seq in (99, 100, 101):
            body = bytes(91) + bytes([seq])
            packet = body + wire.CRC.pack(crc32(body))
            history.append((seq, 1, -1, packet, ["00000000", 0]))
        payload = history.bundle(99, 0)
        for bad_seq, base in ((98, bytes(96)), (99, bytes([1]) * 96)):
            with self.assertRaises(ConnectionError):
                wire.unpack_bundle(payload, bad_seq, base)
        with self.assertRaises(ConnectionError):
            wire.unpack_bundle(payload[:-1], 99, bytes(96))


if __name__ == "__main__":
    unittest.main()
