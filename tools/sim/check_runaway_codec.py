#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Recover the alternate 3-4 train, including half-finished hooks and personal views."""

import argparse
import tempfile
import zlib
from pathlib import Path

from check_network import require
from duo import GenericHostRuntime, PROJECT
from duo_codec import Codec
from mine_demo import fixed_stretch, runaway_order


def choices(n):
    # Pairs 1 and 3 take the opposite choice to the default run. In the odd
    # rosters include the trio, which must also restore the middle catch.
    return 0b10001 if n == 6 else 0b101 & ((1 << (n - 1)) - 1)


def route(n):
    for section in (1, 2, 3):
        yield from fixed_stretch(n, 12, section, rescue=True, flips=choices(n))


def reject(codec, packet, byte, bad):
    body = bytearray(packet[:-4])
    body[byte] = bad
    invalid = bytes(body) + zlib.crc32(body).to_bytes(4, "little")
    for read in (codec.load, lambda raw: codec.smooth(raw, 0.25)):
        try:
            read(invalid)
        except ValueError:
            require(codec.pack_bytes() == packet, "invalid frame changed live state")
        else:
            raise AssertionError(("accepted invalid transfer", byte, bad))


def views(host, codec, n, previous, packet, edge):
    # A guest can restore any packet without inheriting the owner's focus.
    # Compare each endpoint to that same guest's native image.
    for seat in range(n):
        host.action(112 + seat, True)
        codec.load(packet)
        native = host.snapshot_rgb565()
        require(native == codec.smooth(previous, 1.0), f"lost P{seat+1} view")
        if edge:
            require(native == codec.smooth(previous, 0.25), "blended across a hook or hoist")
        require(codec.pack_bytes() == packet, "local focus changed the shared snapshot")


def replay(host, n):
    host.action(10 + n, True)
    host.action(94, True)
    host.action(112 + n - 1, True)
    codec = Codec(host)
    first = previous = codec.pack_bytes()
    require(first[:4] == b"SJ\x0b\x0c" and len(first) == (67 if n == 2 else 36 + 10*n),
            "wrong runaway version or packet size")
    for offset, bad in ((2, 9), (2, 10), (21, 1), (28, 32), (30, 1 << n)):
        reject(codec, first, offset, bad)
    partial, hoists, views_checked = set(), set(), 0
    full = (1 << n) - 1
    caught = at_station = False
    late_jump = False
    landed = set()
    for frame, (keys, _) in enumerate(route(n), 1):
        # Tap in the short runout after the last beam. Every rider would
        # still be airborne when the cable takes the train's weight.
        if late_jump:
            keys = (4,) * n
        for seat, mask in enumerate(keys):
            host.action(32 + 8*seat + mask, True)
        host.step(False, False, False)
        state = host.metadata()
        m = state["mine"]
        section = m["section"]
        if late_jump:
            require(all(m["air"]), "missing runout jumps")
        late_jump = section < 3 and m["beat"] == m["total"] and m["due"] == -14
        if m["transfer"] and not at_station:
            require(not any(m["air"] + m["source"] + m["wrong"] + m["queued"]) and
                    all(p["y"] == 345 and not p["vy"] for p in state["players"]),
                    "car still in the air at the station")
            landed.add(section)
        require(not state["retry"] and tuple(m["order"]) == runaway_order(n, section, choices(n)),
                (n, frame, m))
        packet = codec.pack_bytes()
        codec.load(first)
        codec.load(packet)
        require(host.metadata() == state and packet == codec.pack_bytes(), ("lost route", n, frame))
        require((packet[21], packet[30]) == (m["flips"], m["linked"]), "wrong transfer masks")
        if m["transfer"] and not at_station:
            reject(codec, packet, 39, 30)  # A clamped car cannot be in midair.
            reject(codec, packet, 34, 1)   # Nor can it keep a vertical velocity.
        require(bool(packet[28] & 32) == m["rotating"], "missing hoist flag")
        if section > 1:
            require(packet[21] == choices(n) and not state["bases"], "lost first station choices")
        if m["rotating"] and section not in hoists:
            hoists.add(section)
            reject(codec, packet, 28, 32 | 8)
            reject(codec, packet, 30, 1)
        if 0 < m["linked"] < full and section not in partial:
            partial.add(section)
            reject(codec, packet, 21, 2)  # Only the front position of a group can select its order.
            reject(codec, packet, 30, 1 << n)
            # Neither station allows a disconnected catch at the wrong end.
            reject(codec, packet, 30, 2 if section == 1 else 1)
        if m["hung"]:
            caught = True
            require(m["hung"] == m["order"][-1] + 1, "caught wrong hat after switching cars")
        edge = (at_station != m["transfer"] or m["due"] == m["cue"] or
                any(packet[i] != previous[i] for i in (21, 27, 28, 30)))
        if edge or (m["beat"] == 2 and m["due"] == 32):
            views(host, codec, n, previous, packet, edge)
            views_checked += n
        previous, at_station = packet, m["transfer"]
    require(landed == partial == {1, 2} and hoists == {2, 3} and caught and state["phase"] == "won",
            ("incomplete transfer run", n, partial, hoists, caught))
    print(f"3-4 {n}P flips={choices(n)} restores={frame} personal views={views_checked}", flush=True)


def network(n):
    from check_pilot_network import reconnect
    from check_six_inputs import Live
    from duo_snapshot import snapshot_room

    with snapshot_room(0, level=12, players=n, profile="poor") as room:
        test = Live(room, {})
        resumed = set()
        at_station = False
        for keys, _ in route(n):
            # Use independent HTTP controls during both exchanges. The
            # straight stretches replay the same ordinary per-seat masks.
            if at_station:
                test.inputs(keys)
                test.refresh()
                state = room.step()
            else:
                state = room.step(masks=keys)
            m = state["mine"]
            section = m["section"]
            at_station = m["transfer"]
            if not at_station:
                test.masks = (0,) * n
            if 0 < m["linked"] < (1 << n) - 1 and section not in resumed:
                after = reconnect(test, f"hook-{section}", state)
                require(after["elapsed"] == state["elapsed"] and not any(after["mine"]["press"]) and
                        all(after["mine"][k] == m[k] for k in ("linked", "flips", "order")),
                        "lost a catch or retained a lever")
                resumed.add(section)
        require(resumed == {1, 2} and all(test.posts) and state["phase"] == "won",
                "incomplete reconnect run")
        test.mark("exit", state, {"cleared": 1 << 11})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--network", action="store_true", help="Cut the last guest at both stations")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for count in range(2, 7):
                replay(runtime, count)
        finally:
            runtime.close()
    if args.network:
        for count in (2, 6):
            network(count)
