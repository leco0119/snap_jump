#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Play 3-1 with ordinary inputs. Use --network for the dual and six-host demos."""

import argparse
import tempfile
from pathlib import Path

from check_mine_ride import COUNT, JUMP, KEYS, PAUSE, RESET, ROOM, require
from duo import GenericHostRuntime, PROJECT
from duo_codec import Codec
from duo_http import FIRST_ACTION, FIRST_LEVEL
from duo_snapshot import snapshot_room
from mine_demo import first_script, first_stretch

PRACTICE, SEAT, CLEAR = 146, 20, 1 << 8


def tap(host, seat):
    code = KEYS + 8 * seat
    host.action(code + JUMP, True)
    host.action(code, True)


def step(host, frames=1):
    for _ in range(frames):
        host.step(False, False, False)
    return host.metadata()


def play(host, rows):
    old = None
    for keys, _ in rows:
        if old != keys:
            for i, key in enumerate(keys):
                host.action(KEYS + 8*i + key, True)
            old = keys
        host.step(False, False, False)
    return host.metadata()


def solo(host, count):
    for seat in range(count):
        host.action(PRACTICE, True)
        host.action(SEAT+seat, True)
        host.action(KEYS+8*seat+1, True)
        require(not step(host, 4)["mine"]["step"], "left key launched train")
        tap(host, seat)
        for section, tile in ((1, 0), (2, 0), (2, 2), (3, 0)):
            s = step(host, 850)
            m = s["mine"]
            require(s["active"] == seat and m["waiting"] and m["section"] == section and
                    m["step"] == 144+54*(seat+tile)-38, ("unexpected stop", section, count, seat, m))
            require(step(host, 60)["state_hash"] == s["state_hash"], "practice drifted")
            if section == 1:
                host.action(PAUSE, True)
                require(step(host)["phase"] == "paused", "practice cannot pause")
                host.action(PAUSE, True)
                require(step(host)["mine"]["waiting"], "lost practice prompt")
            tap(host, seat)
        s = step(host, 500)
        require(s["phase"] == "won" and not s["cleared"], ("solo failed", count, seat))


def early_taps(host, count):
    # The tail can tap while the previous car still owns the main cue.
    for seat in range(count):
        center = 144 + 54*seat
        for lead in (54, 46, 45):
            host.action(PRACTICE, True)
            host.action(SEAT+seat, True)
            tap(host, seat)
            step(host, center-lead-1)
            tap(host, seat)
            m = step(host)["mine"]
            require(m["queued"][seat] and not m["air"][seat],
                    ("early tap not buffered", count, seat, lead))
            s = step(host, lead)
            require(not s["retry"] and s["mine"]["step"] == center and s["mine"]["air"][seat],
                    ("buffer missed obstacle", count, seat, lead))


def manual(host, count):
    codec = Codec(host)
    host.action(FIRST_ACTION, True)
    routes = [list(first_stretch(count, i)) for i in (1, 2, 3)]
    jumps = [0]*count
    for section, rows in enumerate(routes, 1):
        for tick, (keys, _) in enumerate(rows, 1):
            for i, key in enumerate(keys):
                host.action(KEYS + 8*i + key + 1, True)  # side pedals must stay folded
            s = step(host)
            m = s["mine"]
            require(s["level"] == FIRST_LEVEL and not s["retry"] and not m["practice"] and
                    not m["rotating"] and (m["section"], m["step"]) == (section, tick) and
                    m["order"] == list(range(count)), ("wrong segment", count, section, tick))
            require(not any(m["press"] + m["lean"] + m["source"]), "unexpected pedal")
            for i, air in enumerate(m["air"]):
                if air == 30:
                    jumps[i] += 1
            if section == 2 and not m["due"]:
                expected = [3 if m["beat"]-i in (1, 3) else 0 for i in range(count)]
                require(m["action"] == expected, ("wrong stagger", m))
            ready = sum(1 << i for i in range(count) if section == 3 and tick >= 156+i*54)
            require(s["ready"] == ready, ("station lights", count, tick))
            packet = codec.pack_bytes()
            codec.load(packet)
            require(host.metadata() == s, ("snapshot mismatch", count, section, tick))
    require(s["phase"] == "won" and s["cleared"] == CLEAR and jumps == [4]*count, "wrong finish")
    host.action(144, True)  # Must not set 3-3 after the first tick.
    for code in (85, 87, ROOM, FIRST_ACTION):
        host.action(code, True)
        codec.load(codec.pack_bytes())
        if code == 85:
            require(host.metadata()["level"] == 10, "3-1 should advance to 3-2")
        require(host.metadata()["cleared"] == CLEAR, "3-1 mark lost on level switch")
    host.action(144, True)
    codec.load(codec.pack_bytes())
    require(host.metadata()["cleared"] == CLEAR | 1024, "3-1 and 3-3 marks overlap")

    for section, rows in enumerate(routes, 1):
        for tile in ([0, 2] if section == 2 else [0]):
            for seat in range(count):
                host.action(RESET, True)
                for prior in routes[:section-1]:
                    play(host, prior)
                center = 144+54*(seat+tile)
                altered = list(rows[:center])
                for t in range(center-16, center):
                    keys, note = rows[t]
                    altered[t] = (keys[:seat]+(0,)+keys[seat+1:], note)
                miss = play(host, altered)
                require(miss["retry"] == 96 and miss["mine"]["rock"] == 1 << seat,
                        ("missed jump", count, section, seat, tile))
                codec.load(codec.pack_bytes())
                reset = step(host, 100)
                require(reset["mine"]["section"] == section and not reset["mine"]["step"],
                        "retry lost the checkpoint")
                tap(host, 0)
                require(step(host)["mine"]["step"] == 1, "failed to restart")
    print(f"3-1 {count}P: {count} solo runs, {count*4} missed jumps, "
          f"{sum(map(len,routes))} decoded frames, finish and recovery OK", flush=True)


def network(count):
    with snapshot_room(0, FIRST_LEVEL, players=count) as room:
        idle = (0,)*count
        for i in range(len(first_script(count))):
            s = room.step(86 if not i else 0, idle)
            require(not s["retry"] and s["level"] == FIRST_LEVEL, ("demo collision", i))
        require(s["phase"] == "won" and s["cleared"] == CLEAR, "incomplete demo")
        room.pump(0.5)
        for peer in room.peers:
            require(peer.verified.get(s["seq"]) == s["state_hash"], "unconfirmed end state")
        print(f"3-1 {count}P: {len(room.pids)} hosts, all confirmed step {s['seq']}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--network", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for n in range(2, 7):
                runtime.action(COUNT+n, True)
                early_taps(runtime, n)
                solo(runtime, n)
                manual(runtime, n)
        finally:
            runtime.close()
    if args.network:
        for n in (2, 6):
            network(n)
