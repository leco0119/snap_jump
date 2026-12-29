# SPDX-License-Identifier: Apache-2.0
"""Lossless wire representation for snapshot streams. All multi-byte fields are little-endian."""

from collections import deque
from struct import Struct
from zlib import crc32

HISTORY = 6
MAX_EDGES = 32
MAX_MESSAGE = 8192

# JSON control messages always begin with '['. These tags cannot be confused
# with a control message, and binary payloads may contain arbitrary newlines.
PATCH, INPUT = 0, 1
PREFIX = Struct("<BHI")  # tag, payload length, link generation
CRC = Struct("<I")
BUNDLE = Struct("<II")  # first consecutive sequence, highest queued input
FRAME = Struct("<IhIHB4s")  # input epoch, demo, replay hash, progress, patch length, SJ checksum
KEYS = Struct("<IIIBB")  # epoch, latest edge, total smoothed, held, pending count
RECEIPT = Struct("<IIH")  # seq, replay hash, progress


def envelope(tag, generation, payload):
    message = PREFIX.pack(tag, len(payload), generation) + payload
    return message + CRC.pack(crc32(message))


def open_envelope(message, generation):
    if len(message) < PREFIX.size + CRC.size:
        raise ConnectionError("Truncated binary message")
    tag, length, actual = PREFIX.unpack_from(message)
    if generation != actual or len(message) != PREFIX.size + length + CRC.size:
        raise ConnectionError("Unexpected snapshot generation or length")
    if crc32(message[: -CRC.size]) != CRC.unpack_from(message, len(message) - CRC.size)[0]:
        raise ConnectionError("Corrupt snapshot stream")
    payload = message[PREFIX.size : -CRC.size]
    if tag == PATCH:
        return ["patch", payload]
    if tag == INPUT:
        return ["input", *unpack_input(payload)]
    raise ConnectionError("Unknown binary message")


class History:
    """Precompute each transition once, then select the unconfirmed suffix per guest."""

    def __init__(self):
        self.rows = deque(maxlen=HISTORY)
        self.previous = None

    def clear(self):
        self.rows.clear()
        self.previous = None

    def append(self, frame):
        seq, epoch, demo, packet, (signature, cleared) = frame
        body, checksum = packet[:-4], packet[-4:]
        fields = epoch, demo, int(signature, 16), cleared
        full = FRAME.pack(*fields, 0, checksum) + body
        delta = full
        # A level switch can change the meaning of packed fields (SJ v3 mail).
        if (self.previous is not None and len(self.previous) == len(body)
                and self.previous[:4] == body[:4] and not ((self.previous[4] ^ body[4]) & 0x20)):
            changes = bytearray()
            for i, (a, b) in enumerate(zip(self.previous, body)):
                if a != b:
                    changes.append(i)
                    changes.append(b)
            if len(changes) < len(body):
                # 0 denotes a full body. 1 is an unchanged body, 3 one edit, etc.
                delta = FRAME.pack(*fields, 1 + len(changes), checksum) + changes
        self.rows.append((seq, full, delta))
        self.previous = body

    def bundle(self, confirmed, ack_input):
        first = max(confirmed + 1, self.rows[0][0])
        # Beyond the retained window the first transition has no shared base.
        # Make this packet self-contained, including on every retry.
        chunks = [BUNDLE.pack(first, ack_input)]
        for seq, full, delta in self.rows:
            if seq >= first:
                chunks.append(full if seq == first and first > confirmed + 1 else delta)
        return b"".join(chunks)


def unpack_bundle(payload, current, packet):
    """Rebuild only the unseen suffix. Validate it before installing any state.

    Each delta depends on exactly the preceding step. Even when an old ACK
    causes overlap, the first unseen delta applies to the viewer's latest
    installed SJ body. No cache of arbitrarily old acknowledged states is needed.
    """
    if len(payload) < BUNDLE.size + FRAME.size:
        raise ConnectionError("Truncated snapshot bundle")
    first, ack = BUNDLE.unpack_from(payload)
    pos = BUNDLE.size
    seq = first
    body = bytearray(packet[:-4])
    frames = []
    while pos < len(payload):
        if seq - first >= HISTORY or len(payload) - pos < FRAME.size:
            raise ConnectionError("Invalid snapshot history")
        epoch, demo, signature, cleared, code, checksum = FRAME.unpack_from(payload, pos)
        pos += FRAME.size
        size = code - 1 if code else len(body)
        if pos + size > len(payload) or (code and (size % 2 or size >= len(body))):
            raise ConnectionError("Truncated or oversized snapshot")
        if seq > current:
            if not code:
                body[:] = payload[pos : pos + size]
            else:
                if seq != current + 1:
                    raise ConnectionError("Missing snapshot base")
                for at in range(pos, pos + size, 2):
                    index = payload[at]
                    if index >= len(body):
                        raise ConnectionError("Invalid patch offset")
                    body[index] = payload[at + 1]
            if CRC.pack(crc32(body)) != checksum:
                raise ConnectionError("Snapshot base or checksum mismatch")
            frames.append((seq, epoch, demo, bytes(body) + checksum, [f"{signature:08x}", cleared]))
            current = seq
        pos += size
        seq += 1
    return frames, ack


def pack_input(epoch, edges, latest, held, receipts, smooth):
    # The unconfirmed edges always form a contiguous suffix of the input log.
    head = KEYS.pack(epoch, latest, smooth, held, len(edges))
    keys = bytes(mask for _, mask in edges)
    return head + keys + b"".join(RECEIPT.pack(seq, int(h, 16), cleared) for seq, (h, cleared) in receipts)


def unpack_input(payload):
    if len(payload) < KEYS.size:
        raise ConnectionError("Truncated input")
    epoch, latest, smooth, held, count = KEYS.unpack_from(payload)
    if count > min(latest, MAX_EDGES) or held > 8:  # 8 cancels a hold without sending mail
        raise ConnectionError("Invalid input count or mask")
    start = KEYS.size + count
    n, extra = divmod(len(payload) - start, RECEIPT.size)
    if not 1 <= n <= HISTORY or extra:
        raise ConnectionError("Invalid receipt list")
    edges = list(enumerate(payload[KEYS.size : start], latest - count + 1))
    receipts = [(s, [f"{h:08x}", c]) for s, h, c in RECEIPT.iter_unpack(payload[start:])]
    return epoch, edges, latest, held, receipts, smooth
