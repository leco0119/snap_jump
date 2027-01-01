#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Replay all three crashes and recoveries through native SJ v10 snapshots on 2–6 seats."""

import tempfile
import zlib
from pathlib import Path

from check_mine_ride import expected_impacts, expected_order
from duo import PROJECT, GenericHostRuntime
from duo_codec import Codec
from duo_http import MINE_ACTION, MINE_LEVEL
from mine_demo import frames


EARLIER = 0xA5  # Distinct, non-contiguous marks in both earlier chapters.
MINE = 1 << 10


def malformed(packet):
    yield "short packet", packet[:-1]
    yield "checksum", packet[:-1] + bytes([packet[-1] ^ 1])
    # The first actor starts at byte 32. Repair the CRC to exercise the
    # native field checks, not just the transport envelope.
    for name, offset, value in (
        ("old version", 2, 7), ("front-to-tail v8", 2, 8),
        ("track position", 11, 1), ("hit outside retry", 22, 1),
        ("section zero", 27, 0), ("section past exit", 27, 4), ("wrong checkpoint", 27, 2),
        ("early hoist", 28, 1), ("bad hoist", 28, 2), ("reserved", 29, 1),
        ("roster", 31, 0), ("pedal direction", 37, 3),
        ("pedal charge", 38, 7), ("flight clock", 39, 31), ("self assist", 40, 1),
    ):
        body = bytearray(packet[:-4])
        body[offset] = value
        yield name, bytes(body) + zlib.crc32(body).to_bytes(4, "little")


def attempts(count):
    """Also crash at the first and last lamps so the wire covers every restart."""
    idle = (0,) * count
    for section in (1, 2, 3):
        yield from frames(count, section, wrong=True)
        yield from (idle,) * 84
        yield from frames(count, section)
    yield from (idle,) * 30


def replay(host, codec, count):
    frame = 0

    def check(condition, message):
        if not condition:
            raise AssertionError(f"3-3 {count}P frame {frame}: {message}")

    host.action(10 + count, True)
    host.action(81, True)
    check(not host.metadata()["cleared"], "progress leaked between rosters")
    blank = codec.pack_bytes()

    def restore(packet, state):
        # Erase the entire live level, including completion bits. Continue
        # the script from the restored state on every frame.
        codec.load(blank)
        codec.load(packet)
        check(host.metadata() == state, "restored metadata differs")
        check(codec.pack_bytes() == packet, "packet changed on re-encode")

    host.action(96 + (EARLIER & 15), True)
    host.action(128 + (EARLIER >> 4), True)
    host.action(MINE_ACTION, True)
    host.action(20 + count - 1, True)
    host.step(False, False, False)
    host.action(144, True)  # Mark restoration is only allowed before ticking.
    before = host.metadata()
    check(before["level"] == MINE_LEVEL == 11 and not before["mine"]["step"], "idle departure")
    check(before["cleared"] == EARLIER and before["active"] == count - 1, "initial progress or seat")
    previous = codec.pack_bytes()
    rejected = 0
    for name, bad in malformed(previous):
        try:
            codec.load(bad)
        except ValueError:
            check(host.metadata() == before and codec.pack_bytes() == previous, f"{name} changed live state")
            rejected += 1
        else:
            check(False, f"accepted malformed {name}")

    crashes = restarts = smooth = blended = 0
    impacts = expected_impacts(count)
    first = 144 + (count+3)*54 + 24
    offsets = (0, first, first*2 + 2*54)
    high = [0] * count
    small = [0] * count
    for frame, keys in enumerate(attempts(count), 1):
        for seat, mask in enumerate(keys):
            host.action(32 + 8 * seat + mask, True)
        host.step(False, False, False)
        state = host.metadata()
        m, old = state["mine"], before["mine"]
        packet = codec.pack_bytes()
        section = m["section"]
        check(packet[:4] == b"SJ\x0a\x0b" and packet[27] == section and packet[28] == m["rotating"],
              "wrong snapshot format")
        check(m["order"] == expected_order(count, section), "wrong cart order")
        check(len(packet) == (67 if count == 2 else 36 + 10 * count), "snapshot size")
        restore(packet, state)
        check(state["active"] == count-1 and state["elapsed"] == offsets[section-1]+m["step"],
              "lost seat or checkpoint offset")
        won = state["phase"] == "won"
        check(state["cleared"] == (EARLIER | MINE if won else EARLIER), "wrong progress")

        if state["retry"] and not before["retry"]:
            crashes += 1
            hit = (m["beat"], m["rock"], m["roof"], m["blame"])
            check(section == crashes and hit == impacts[section-1] and not m["beam"], "wrong impact")
            if section == 1:
                check(m["source"][0] == 2, "lost P2's wrong boost")
            elif section == 2:
                check(m["wrong"][count-1] == hit[3] and (count == 2 or m["source"][1] == hit[3]),
                      "lost takeoff decision behind the wrong pedal")
            else:
                check(m["wrong"][m["order"][-1]] == hit[3], "lost final car's missed boost")
        elif before["retry"] and not state["retry"]:
            restarts += 1
            check(section == restarts and not m["step"] and not any(m["air"] + m["press"] + m["source"]),
                  "stale retry or wrong lamp")
        elif section == restarts and not m["due"]:
            for i, action in enumerate(m["action"]):
                if action in (1, 2):
                    check(m["lean"][i] == action and m["press"][i] == 6, f"P{i+1} missed pedal")
                if action in (3, 4):
                    # At takeoff helpers may press from either side, or both.
                    x = state["players"][i]["x"]
                    sources = sum(1 << j for j, direction in enumerate(m["action"])
                                  if (state["players"][j]["x"] == x+54 and direction == 1) or
                                  (state["players"][j]["x"] == x-54 and direction == 2))
                    check(m["air"][i] and m["source"][i] == sources and bool(sources) == (action == 4),
                          f"P{i+1} wrong jump or helper mask")
                    (high if action == 4 else small)[i] += 1

        edge = (old["section"] != section or old["rotating"] != m["rotating"] or
                old["lean"] != m["lean"] or old["source"] != m["source"] or
                bool(before["retry"]) != bool(state["retry"]) or before["phase"] != state["phase"] or
                any(bool(a) != bool(b) for a, b in zip(old["air"], m["air"])) or
                any((a == 6) != (b == 6) for a, b in zip(old["press"], m["press"])))
        if edge or frame % 23 == 0:
            native = host.snapshot_rgb565()
            check(codec.smooth(previous, 1.0) == native, "smooth endpoint differs from native view")
            intermediate = codec.smooth(previous, 0.25)
            if edge:
                check(intermediate == native, "interpolated across a discrete event")
            blended += intermediate != native
            smooth += 1
            check(codec.pack_bytes() == packet, "render changed simulation")
        previous, before = packet, state

    check(crashes == restarts == 3 and won and state["ready"] == (1 << count) - 1, "incomplete replay")
    check(high == [5] * count and small == [4] * count and blended, "missing jump or smooth coverage")

    # Leave by the normal next-level command. Older wire versions must also
    # carry bit 10 and retain the two chapter masks in the low byte.
    for code, level in ((85, 12), (81, 1), (87, 5), (88, 6), (89, 7), (90, 8), (MINE_ACTION, 11)):
        host.action(code, True)
        state = host.metadata()
        check(state["level"] == level and state["cleared"] == EARLIER | MINE, "lost cross-level marks")
        restore(codec.pack_bytes(), state)
    codec.load(blank)
    host.action(144, True)
    state = host.metadata()
    check(state["cleared"] == MINE and state["phase"] == "playing", "fresh-session mine mark")
    restore(codec.pack_bytes(), state)
    print(f"3-3 {count}P steps={frame} smooth={smooth} blended={blended} rejected={rejected}")
    return frame, smooth, rejected


def main():
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            codec = Codec(host)
            results = [replay(host, codec, count) for count in range(2, 7)]
        finally:
            host.close()
    steps, smooth, rejected = map(sum, zip(*results))
    print(f"PASS 5 mine replays, {steps} snapshots, {smooth} smooth samples, {rejected} invalid packets")


if __name__ == "__main__":
    main()
