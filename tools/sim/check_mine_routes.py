#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise the two fixed-order mines on the native model with ordinary inputs."""

import argparse
from pathlib import Path
import tempfile
import zlib

from check_mine_ride import COUNT, JUMP, LEFT, PAUSE, RIGHT, Ride, require
from duo import GenericHostRuntime, PROJECT
from duo_codec import Codec
from duo_snapshot import snapshot_room
from mine_demo import fixed_script, fixed_stretch, frames

HEAD, RUN = 10, 12
PRACTICE = {HEAD: 148, RUN: 149}
ACTION = {HEAD: 92, RUN: 94}


def route(n, level, section):
    return [keys for keys, _ in fixed_stretch(n, level, section)]


class Train(Ride):
    def __init__(self, host, n, level, section=1, active=None):
        self.host = host
        host.action(COUNT+n, True)
        host.action(ACTION[level] if active is None else PRACTICE[level], True)
        if active is not None:
            host.action(20+active, True)
        for prior in range(1, section):
            self.replay(route(n, level, prior))


def verify_packet(host, codec, state, invalid=()):
    packet = codec.pack_bytes()
    require(packet[2] == 9, "new mine event missing version")
    codec.load(packet)
    require(host.metadata() == state and codec.pack_bytes() == packet, "event restore")
    for byte, val in invalid:
        body = bytearray(packet[:-4])
        body[byte] = val
        try:
            codec.load(bytes(body) + zlib.crc32(body).to_bytes(4, "little"))
        except ValueError:
            require(host.metadata() == state, "invalid frame changed live state")
        else:
            raise AssertionError(("bad event accepted", byte, val))


def check_lesson(host):
    codec = Codec(host)
    for direction, expected in ((RIGHT, 1), (LEFT, 3), (0, 3)):
        r = Train(host, 3, HEAD)
        r.advance((RIGHT, 0, 0))
        s = r.advance((0, 0, 0), 143)
        require(s["mine"]["swing"] and s["mine"]["tilted"] == 1 and not s["retry"], "soft lamp")
        verify_packet(host, codec, s, ((28, 2), (29, 4)))
        s = r.advance((0, direction, 0), 54)
        require(s["mine"]["tilted"] == expected and not s["mine"]["swing"], "lamp chain")
        require(r.advance((0, 0, RIGHT), 54)["mine"]["tilted"] == expected, "third hat")
    r = Train(host, 2, HEAD)
    r.advance((RIGHT, 0), 144)
    s = r.advance((0, 0), 54)
    require(s["mine"]["tilted"] == 2 and not s["mine"]["swing"], "tail catch")
    require(r.advance((0, 0), 100)["mine"]["beam"] == 1, "missed solid beam")

    r = Train(host, 2, HEAD, 2)
    r.advance((0, 0))  # Releasing the previous section clears both controllers.
    r.advance((RIGHT, 0), 151)
    s = r.advance((0, 0), 60)
    require(s["mine"]["lesson"] and s["mine"]["step"] == 163, ("first stop", s["mine"]))
    r.advance((JUMP, LEFT))
    s2 = r.advance((0, LEFT), 30)
    require(s2["mine"]["lesson"] and s2["elapsed"] == s["elapsed"] and
            s2["mine"]["queued"][0], "wrong lever released brake")
    verify_packet(host, codec, s2)
    require(r.advance((0, RIGHT), 5)["mine"]["lesson"], "short press")
    require(not r.advance((0, RIGHT))["mine"]["lesson"], "charged but stopped")
    s = r.advance((0, RIGHT), 35)
    require(s["mine"]["source"] == [2, 0] and not s["retry"], "lost takeoff at stop")
    # Hold the wrong direction as the lead cart lands. An early tap from P2
    # must survive the brake and use P1's weight on the way out.
    r.advance((RIGHT, RIGHT), 8)  # P2 is still under the first beam.
    s = r.advance((RIGHT, 0), 14)
    require(s["mine"]["lesson"] and s["mine"]["air"] == [0, 0] and
            s["mine"]["action"] == [LEFT, 4], "missing return lesson")
    r.advance((RIGHT, JUMP))
    stopped = r.advance((RIGHT, 0), 100)
    require(stopped["mine"]["step"] == 220 and stopped["elapsed"] == s["elapsed"] and
            stopped["mine"]["queued"][1] and not stopped["retry"], "return brake drift")
    verify_packet(host, codec, stopped)
    require(r.advance((LEFT, 0), 5)["mine"]["lesson"], "short return press")
    r.advance((0, 0))
    require(r.advance((LEFT, 0), 5)["mine"]["lesson"], "release kept partial charge")
    require(not r.advance((LEFT, 0))["mine"]["lesson"], "full return press stuck")
    s = r.advance((LEFT, 0), 32)
    require(s["mine"]["source"] == [0, 1] and not s["retry"], "lost P2 jump at stop")

    r = Train(host, 2, HEAD, 3)
    bad = [(a, RIGHT if b == LEFT else b) for a, b in route(2, HEAD, 3)[:198]]
    m = r.replay(bad)["mine"]
    require((m["roof"], m["blame"]) == (1, 2), "canopy needs wrong-pedal feedback")
    m = r.advance((), 96)["mine"]
    require(m["section"] == 3 and not m["step"], "wrong roof checkpoint")


def check_handoff(host):
    for n in range(2, 7):
        r = Train(host, n, HEAD, active=0)
        r.replay([(row[0],) for row in route(n, HEAD, 1)])
        r.advance((0,), 10)
        require(r.advance((RIGHT,), 150)["mine"]["waiting"], "missing P1 jump cue")
        r.advance((JUMP,))
        s = r.advance((0,), 180)
        require(s["mine"]["lesson"] and s["mine"]["step"] == 220 and
                not s["mine"]["air"][0] and not s["retry"], ("AI skipped return lesson", n))
        require(r.advance((RIGHT,), 30)["mine"]["lesson"], "wrong direction resumed")
        require(r.advance((LEFT,), 5)["mine"]["lesson"], "short left press")
        require(not r.advance((LEFT,))["mine"]["lesson"], "six ticks did not release")
        s = r.advance((LEFT,), 32)
        require(s["mine"]["source"][1] & 1 and not s["retry"], ("no P1 assist", n))
        require(not r.advance((LEFT,), 8)["mine"]["release"] & 1, "beam still overhead")
        require(r.advance((0,))["mine"]["release"] & 1, "missing safe release cue")
        s = r.advance((0,), len(route(n, HEAD, 2))-261+1)
        require(s["mine"]["section"] == 3 and not s["retry"], ("handoff failed", n))


def miss(n, beat, seats, *, jump=True):
    """Take weight off the named carts, still ducking under each beam."""
    at = 144+48*beat
    rows = route(n, RUN, 3)
    for t in range(at-39, at+1):
        keys = list(rows[t-1])
        for i in seats:
            if i:
                keys[i-1] = RIGHT
            if i+1 < n:
                keys[i+1] = LEFT
            if not jump:
                keys[i] = 0
        rows[t-1] = tuple(keys)
    return rows[:at]


def check_rescue(host):
    codec = Codec(host)
    r = Train(host, 2, RUN, 3)
    s = r.replay(miss(2, 1, [0], jump=False))
    require(s["retry"] and s["mine"]["missed"] == 1 and not s["mine"]["used"],
            "free rescue or wrong feedback for missing jump")
    r = Train(host, 6, RUN, 3)
    s = r.replay(miss(6, 5, [0, 4]))
    require(s["retry"] and s["mine"]["rock"] == 17 and not s["mine"]["hung"], "double miss")

    r = Train(host, 2, RUN, 3)
    held = [(JUMP if i>=153 else a, b) for i, (a, b) in enumerate(miss(2, 1, [0]))]
    s = r.replay(held)
    require(s["mine"]["hold"] == 240 and s["mine"]["hung"] == 1, "missing hook")
    verify_packet(host, codec, s, ((28, 3), (28, 15), (29, 0), (29, 241)))
    require(not r.advance((JUMP, RIGHT), 12)["mine"]["resuming"], "held jump rescued itself")
    host.action(PAUSE, True)
    require(r.advance((), 99)["mine"]["hold"] == 228, "pause consumed hook time")
    host.action(PAUSE, True)
    s = r.advance((0, 0), 227)
    require(s["mine"]["hold"] == 1 and s["elapsed"] == held_elapsed(2, 192), "hook timeout drift")
    require(r.advance(())["retry"] == 96, "hook survived four seconds")
    m = r.advance((), 96)["mine"]
    require(m["section"] == 3 and not (m["used"] or m["step"]), "hook not replenished")
    r.advance((RIGHT, 0))  # After a failed rescue the train waits at lamp 3.
    r.replay(miss(2, 1, [0])[1:])
    require(not r.advance((JUMP, LEFT))["mine"]["resuming"], "wrong neighbour direction")
    r.advance((0, RIGHT), 6)
    s = r.advance((JUMP, RIGHT))
    require(s["mine"]["resuming"] and s["mine"]["source"][0] == 2, ("rescue", s["mine"]))
    verify_packet(host, codec, s, ((29, 73),))
    r.advance((0, RIGHT), 72)
    require(r.replay(miss(2, 5, [0])[192:])["retry"], "second hook in one attempt")

    # A centre cart can take two hands at once. The car under the adjacent
    # canopy must resume exactly the same small arc after the rescue.
    r = Train(host, 6, RUN, 3)
    rows = miss(6, 3, [2])
    # A full early reversal by P2 would also boost P1 into the roof.
    # Duck only at the beam edge to isolate the missed assist on P3.
    for j in range(288-39, 288-9):
        rows[j] = rows[j][:1]+(0,)+rows[j][2:]
    s = r.replay(rows)
    require(s["mine"]["hung"] == 3, ("middle catch", s["mine"]))
    levers = (0, LEFT, 0, RIGHT, 0, 0)
    r.advance(levers, 6)
    saved = r.advance((0, LEFT, JUMP, RIGHT, 0, 0))
    require(saved["mine"]["source"][2] == 10, "two helpers not latched")
    require(max(saved["mine"]["action"]) <= RIGHT, "second jump prompted during relaunch")
    resumed = r.advance(levers, 72)
    require(resumed["mine"]["air"][0] == s["mine"]["air"][0] and
            resumed["players"][0]["y"] == s["players"][0]["y"], "other jump advanced")
    require(r.replay(route(6, RUN, 3)[288:])["phase"] == "won", "resumed wrong step")


def check_assist_feedback(host):
    # For both speeds, compare the last successful press with the very next tick.
    for level, center, interval in ((11, 360, 54), (RUN, 240, 48)):
        for lead, key in ((20, LEFT), (19, LEFT), (20, RIGHT)):
            if level == 11:
                r = Ride(host, 2)
                host.action(145, True)
                rows = frames(2, 1)
            else:
                r = Train(host, 2, RUN, active=0)
                r.replay([(row[0],) for row in route(2, RUN, 1)])
                rows = route(2, RUN, 2)
            r.replay([(row[0],) for row in rows[:center-interval+8]])
            r.advance((0,), interval-9-lead)
            m = r.advance((key,), lead-14)["mine"]
            require(m["step"] == center-15 and m["air"][1], "missing launch")
            require(m["press"][0] == lead-14, "incorrect charge at launch")
            s = r.advance((key,), 15)
            m = s["mine"]
            require(m["press"][0] == 6, "full charge by contact")
            if key == RIGHT:
                require(m["blame"] == 1 and not m["late"] and m["failed"] == 2, "wrong lever")
            elif lead == 19:
                require(m["late"] == 1 and m["failed"] == m["rock"] == 2 and not m["boosted"],
                        ("late press shown as boost", level, m))
            else:
                require(not s["retry"] and m["boosted"] == 2 and not m["late"], "valid boost")


def check_downhill_taps(host):
    # The first fast high jump follows a beam. Tap for just one tick when
    # the wheel meets the stripe, midway through the cue, or at the last tick.
    for lead in (39, 31, 8):
        r = Train(host, 2, RUN, 2)
        keys = route(2, RUN, 2)
        for tick in range(192-39, 193):
            keys[tick-1] = (JUMP if tick == 192-lead else 0, keys[tick-1][1])
        s = r.replay(keys[:192])
        require(not s["retry"] and s["mine"]["source"][0] == 2, ("fast tap", lead))
        s = r.replay(keys[192:])
        require(not s["retry"] and s["mine"]["step"] == len(keys), ("fast landing", lead))


def held_elapsed(n, step):
    return 144+(5+n-2)*54+24 + 144+(7+n-2)*48+24 + step


def check_tracks(host, n):
    codec = Codec(host)
    for level in (HEAD, RUN):
        r = Train(host, n, level)
        for j, (keys, _) in enumerate(fixed_script(n, level), 1):
            s = r.advance(keys)
            m = s["mine"]
            require(not s["retry"] and m["order"] == list(range(n)), (n, level, j, m))
            require(m["cue"] == (39 if level == RUN and m["section"]>1 else 45), "bad cue")
            verify_packet(host, codec, s)
        require(s["phase"] == "won" and s["cleared"] & (1 << (level-1)), "missing mark")
        require(m["used"] == (level == RUN), "wrong demo")
        host.action(85, True)
        require(host.metadata()["level"] == (11 if level == HEAD else 1), "chapter link")
        for code in (81, 90, 91, 92, 93, 94):
            host.action(code, True)
            codec.load(codec.pack_bytes())
            require(host.metadata()["cleared"] == s["cleared"], "dropped marks")
        print(f"{n}P 3-{level-8}: {j} snapshots, exit and marks OK", flush=True)


def check_solo(host, n):
    for level in (HEAD, RUN):
        for seat in range(n):
            r = Train(host, n, level, active=seat)
            host.action(32+seat*8+RIGHT, True)
            host.action(32+seat*8, True)
            for section in (1, 2, 3):
                masks = [(0,)*seat+(row[seat],) for row in route(n, level, section)]
                s = r.replay(masks)
                require(not s["retry"] and s["mine"]["section"] == section, ("solo", n, seat, s["mine"]))
            require(s["phase"] == "won" and not s["cleared"], ("solo finish", n, seat, s["mine"]))


def check_progress(host):
    # Two of the twelve completion bits share a byte with the primary keys.
    # Exercise all formats while a direction is down, then release it.
    codec = Codec(host)
    levels = (81, 82, 83, 84, 87, 88, 89, 90, 91, 92, 93, 94)
    for n in range(2, 7):
        host.action(COUNT+n, True)
        for code in (96+15, 128+15, 147, 150, 144, 151):
            host.action(code, True)
        for level, code in enumerate(levels, 1):
            host.action(code, True)
            for pressed in (True, False):
                host.step(False, pressed, False)
                state = host.metadata()
                packet = codec.pack_bytes()
                codec.load(packet)
                require(state["level"] == level and state["cleared"] == 0xfff, "missing marks")
                require(packet[6] == (0xc0 | (RIGHT if pressed else 0)), ("key and mark overlap", n, level))
                require(host.metadata() == state and packet == codec.pack_bytes(), "progress roundtrip")
    print("All twelve marks and primary keys restored on every level and roster")


def network(n, level):
    with snapshot_room(0, level, players=n, profile="poor") as room:
        for j in range(len(fixed_script(n, level))):
            s = room.step(86 if j == 0 else 0, (0,)*n)
            require(not s["retry"], (n, j, s["mine"]))
        room.pump(0.5)
        require(s["phase"] == "won" and s["cleared"] == 1<<(level-1), "network progress")
        for peer in room.peers:
            require(peer.verified.get(s["seq"]) == s["state_hash"], "network hash")
        print(f"{n} hosts 3-{level-8}: all confirmed step {s['seq']}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--network", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for count in range(2, 7):
                check_solo(host, count)
                check_tracks(host, count)
            check_lesson(host)
            check_handoff(host)
            check_assist_feedback(host)
            check_downhill_taps(host)
            check_rescue(host)
            check_progress(host)
            print("40 solo runs, lamps, lever stop, wrong boost, rescue, hook exhaustion and timeout OK")
        finally:
            host.close()
    if args.network:
        for count in (2, 6):
            for level in (HEAD, RUN):
                network(count, level)
