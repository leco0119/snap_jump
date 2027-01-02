#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise both mandatory 3-4 transfers with ordinary player inputs on the native Host."""

import tempfile
from pathlib import Path

from check_mine_ride import JUMP, LEFT, PAUSE, RIGHT, require
from check_mine_routes import RUN, Train, moving_ticks, route, verify_packet
from duo import GenericHostRuntime, PROJECT
from duo_codec import Codec
from mine_demo import centre, hook_groups, hook_stretch, runaway_order


def stop(host, count, section):
    ride = Train(host, count, RUN, section)
    state = ride.replay(route(count, RUN, section)[:moving_ticks(count, RUN, section)])
    m = state["mine"]
    require(m["transfer"] and not m["linked"] and not m["used"] and not state["retry"], m)
    return ride


def check_choices(host, count):
    """Every legal combination of independently chosen first catchers can finish cleanly."""
    codec = Codec(host)
    choices = sum(1 << group[0] for group in hook_groups(count))
    lineups = set()
    for flips in range(choices+1):
        if flips & ~choices:
            continue
        ride = Train(host, count, RUN)
        for section in (1, 2, 3):
            rows = route(count, RUN, section, flips)
            s = ride.replay(rows[:moving_ticks(count, RUN, section)])
            m = s["mine"]
            require(not s["retry"] and not m["used"] and m["section"] == section, m)
            require(tuple(m["order"]) == runaway_order(count, section, flips), ("wrong order", flips, m))
            if section == 2:
                lineups.add(tuple(m["order"]))
            if section == 3:
                require(s["phase"] == "won", ("clean exit", count, flips, m))
                continue
            require(m["transfer"] and not m["linked"], ("bypassed stop", count, flips, m))
            end = s["elapsed"]
            s = ride.replay(rows[m["step"]:])
            m = s["mine"]
            require(m["linked"] == (1<<count)-1 and m["flips"] == flips and s["elapsed"] == end, m)
            verify_packet(host, codec, s)
    require(len(lineups) == 1 << len(hook_groups(count)), ("indistinguishable choices", lineups))
    print(f"{count}P: {len(lineups)} distinct first-stop choices, each cleared without the safety hook")


def check_missing(host, count):
    """Remove only one player's halt inputs. All preceding obstacles remain perfect."""
    for section in (1, 2):
        ride = stop(host, count, section)
        codec = Codec(host)
        packet = codec.pack_bytes()
        masks = [row for row, _ in hook_stretch(count, section)]
        for seat in range(count):
            codec.load(packet)
            ride.replay([row[:seat]+(0,)+row[seat+1:] for row in masks])
            s = ride.advance((0,)*count, 180)
            m = s["mine"]
            pos = m["order"].index(seat)
            require(m["transfer"] and m["section"] == section and not m["linked"] & (1<<pos),
                    ("idle partner carried", count, section, seat, m))


def check_timing(host):
    ride = stop(host, 2, 1)
    codec = Codec(host)
    verify_packet(host, codec, host.metadata(), ((2, 9), (21, 1), (30, 1), (28, 32)))
    for keys in ((LEFT, RIGHT), (JUMP, JUMP), (LEFT, JUMP), (0, 0), (LEFT, 0)):
        m = ride.advance(keys, 30)["mine"]
        require(not m["linked"], ("held or premature jump stuck", keys, m))
    require(m["pull"] == 2, "fully braced")
    m = ride.advance((0, JUMP))["mine"]
    require(not m["linked"], "released on the catch frame")
    ride.advance((LEFT, 0), 4)
    require(not ride.advance((LEFT, JUMP))["mine"]["linked"], "five ticks counted as six")
    ride.advance((LEFT, 0), 6)
    s = ride.advance((LEFT, JUMP))
    require(s["mine"]["linked"] == 2, s)
    verify_packet(host, codec, s, ((21, 1), (30, 1)))
    host.action(PAUSE, True)
    require(ride.advance((), 60)["mine"]["linked"] == 2, "pause reset the first catch")
    host.action(PAUSE, True)
    ride.advance((LEFT, 0), 30)
    require(ride.advance((LEFT, JUMP))["mine"]["linked"] == 2, "same rider caught twice")
    ride.advance((0, RIGHT), 6)
    require(ride.advance((JUMP, RIGHT))["mine"]["linked"] == 3, "failed to switch roles")
    s = ride.replay(route(2, RUN, 2)[:moving_ticks(2, RUN, 2)])
    require(s["mine"]["order"] == [1, 0] and s["mine"]["transfer"], s)
    old = [row for row, _ in hook_stretch(2, 1)]
    m = ride.replay(old)["mine"]
    require(not m["linked"] and m["section"] == 2, "old directions worked after changing places")
    ride.advance((RIGHT, 0), 6)
    require(not ride.advance((RIGHT, JUMP))["mine"]["linked"], "front first permitted at stop two")
    ride.advance((0, LEFT), 6)
    require(ride.advance((JUMP, LEFT))["mine"]["linked"] == 2, "rear could not go first")
    ride.advance((RIGHT, 0), 6)
    require(ride.advance((RIGHT, JUMP))["mine"]["linked"] == 3, "new rear could not pull")
    require(ride.replay(route(2, RUN, 3))["phase"] == "won", "corrected pair failed to exit")


def check_trio(host):
    ride = stop(host, 3, 1)
    ride.advance((0, LEFT, 0), 6)
    require(ride.advance((0, LEFT, JUMP))["mine"]["linked"] == 4, "trio rear catch")
    for left, right in ((LEFT, 0), (0, RIGHT), (LEFT, RIGHT)):
        ride.advance((left, 0, right), 6)
        m = ride.advance((left, JUMP, right))["mine"]
        require(m["linked"] == (6 if left and right else 4), ("trio requires both sides", m))
    ride.advance((0, RIGHT, 0), 6)
    require(ride.advance((JUMP, RIGHT, 0))["mine"]["linked"] == 7, "trio front catch")


def check_changed_partners(host):
    ride = stop(host, 6, 2)
    first = [keys for keys, _ in hook_stretch(6, 1)]
    m = ride.replay(first)["mine"]
    require(m["linked"] != 63 and m["section"] == 2, "old partners can still pull each other")
    m = ride.replay([keys for keys, _ in hook_stretch(6, 2)])["mine"]
    require(m["linked"] == 63, ("could not renegotiate", m))

    # Mixed choices, then deliberately run the *other* downhill assignment.
    ride = Train(host, 6, RUN)
    ride.replay(route(6, RUN, 1, flips=17))
    s = ride.replay(route(6, RUN, 2)[:centre(6, RUN, 2)])
    require(s["retry"] and s["mine"]["beam"], ("unchanged downhill script worked", s))
    m = ride.advance((), s["retry"])["mine"]
    require(m["section"] == 2 and not m["step"] and not m["linked"] and m["flips"] == 17 and
            m["order"] == [4, 1, 0, 2, 3, 5], ("retry lost decisions", m))
    ride.advance((RIGHT, 0, 0, 0, 0, 0))
    ride.replay(route(6, RUN, 2, flips=17)[1:])
    require(ride.replay(route(6, RUN, 3, flips=17))["phase"] == "won", "recovery after retry")


def check_common_shaft(host):
    """Two ready pairs cannot leave pair three behind, even on perfect rails."""
    ride = stop(host, 6, 2)
    seats = host.metadata()["mine"]["order"]

    def send(keys, ticks=1):
        hats = [0]*6
        for pos, key in enumerate(keys):
            hats[seats[pos]] = key
        return ride.advance(hats, ticks)["mine"]

    send([LEFT, 0, LEFT, 0, 0, 0], 15)
    m = send([LEFT, JUMP, LEFT, JUMP, 0, 0])
    require(not m["linked"] and not m["pull"], "last pair left behind")
    send([LEFT, 0, LEFT, 0, LEFT, 0], 6)
    m = send([LEFT, JUMP, LEFT, 0, LEFT, 0])
    require(m["linked"] == 2, "independent catch")
    verify_packet(host, Codec(host), host.metadata(), ((30, 3),))
    send([0, RIGHT, LEFT, 0, LEFT, 0], 8)
    m = send([JUMP, RIGHT, LEFT, JUMP, LEFT, JUMP])
    require(m["linked"] == 42, "fast pair skipped the return handoff")
    send([0, RIGHT, 0, RIGHT, 0, 0], 6)
    require(send([JUMP, RIGHT, JUMP, RIGHT, 0, 0])["linked"] == 42, "skipped final return")
    send([0, RIGHT, 0, RIGHT, 0, RIGHT], 6)
    require(send([JUMP, RIGHT]*3)["linked"] == 63, "all groups braced")
    require(ride.replay(route(6, RUN, 3))["phase"] == "won", "shaft failed to release")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for n in range(2, 7):
                check_choices(host, n)
                check_missing(host, n)
            check_timing(host)
            check_trio(host)
            check_changed_partners(host)
            check_common_shaft(host)
            print("40 missing-seat controls, early/held taps, role change, trio, pause and retry OK")
        finally:
            host.close()
