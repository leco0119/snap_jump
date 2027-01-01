#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Run a complete non-practice campaign, then subtract each seat in turn.

Only public Host actions are sent. No level selection between wins except
the web player's manual 3-4 -> 4-1 transfer. Save the *actual* successful
inputs so the omission controls never adapt to a missing partner.
"""
import argparse
import csv
import json
import tempfile
from pathlib import Path

import check_brake
import check_freight
import check_switch
import mail_demo
import mine_demo
from check import PROJECT, RUNS, GenericHostRuntime
from check_factory import HAUL, JUMP, LEFT, LOAD, RIGHT, ROOF, SWAP

PAUSE, RESET, NEXT, FACTORY = 3, 4, 85, 153
LEVELS = (81, 82, 83, 84, 87, 88, 89, 90, 91, 92, 93, 94, 153, 155, 157, 159)


def meadow(n, level):
    path = RUNS / f"1-{level}-{n}p.json"
    if (level, n) == (2, 6):
        path = RUNS.parent / "replay6.json"
    data = json.loads(path.read_text(encoding="utf-8"))
    events = data["events"]
    assert [e["code"] for e in events[:2]] == [80+level, 10+n]
    # Strip the old selection and count actions: the previous finale
    # must bring the group here in the right state on its own.
    rows = [[] for _ in range(data["frames"])]
    for event in events[2:]:
        assert event["type"] == "action" and event.get("pressed", True)
        rows[event["frame"]].append(event["code"])
    return rows


def masks(n, level):
    if level <= 8:
        yield from mail_demo.frames(n, level)
    elif level == 9:
        for keys, _ in mine_demo.first_script(n):
            yield keys
    else:
        for section in range(1, 4):
            if level == 11:
                yield from mine_demo.frames(n, section)
            else:
                for keys, _ in mine_demo.fixed_stretch(n, level, section):
                    yield keys


def warehouse(s, t):
    # Stagger the blue crew's crate jumps to leave a boot-width per rider.
    f, n = s["factory"], s["count"]
    if f["phase"] == SWAP:
        return [0]*n
    if f["phase"] == ROOF:
        return [LEFT | (JUMP if t % 48 < 30 and p["x"] >= 236 else 0) for p in s["players"]]
    if f["phase"] == LOAD and f["box"] < f["slot"]:
        return [RIGHT]*n
    keys = [0]*n
    for rank, p in enumerate(s["players"][n//2:]):
        if f["phase"] == HAUL:
            keys[n//2+rank] = RIGHT
        elif p["x"] < 1038-32*rank:
            jump = p["x"] < 880 and (t-324-rank*16) % 100 < 42
            keys[n//2+rank] = RIGHT | (JUMP if jump else 0)
    return keys


def factory(s, t):
    if s["level"] == 13:
        return warehouse(s, t)
    seats = range(s["count"])
    if s["level"] == 14:
        return [check_switch.keys(s, i, 0) for i in seats]
    if s["level"] == 15:
        return [check_brake.steer(s, i) for i in seats]
    return [check_freight.control(s, i, t) for i in seats]


def exercise_entry(host, s):
    # Turn-taking, pause with a key down, resume and restart cannot
    # award a mark, skip the room or carry a held key into a new run.
    n = s["count"]
    for i in range(n):
        host.action(20+i, True)
        assert host.metadata()["active"] == i
    host.action(NEXT, True)
    host.action(32+8*(n-1)+JUMP, True)
    for _ in range(7):
        host.step(False, False, False)
    host.action(PAUSE, True)
    frozen = host.metadata()
    for _ in range(10):
        host.step(False, False, False)
    after = host.metadata()
    assert after["phase"] == "paused" and frozen["level"] == s["level"]
    assert all(after[k] == frozen[k] for k in ("tick", "players", "state_hash", "cleared"))
    host.action(PAUSE, True)
    assert host.metadata()["phase"] == "playing"
    host.action(RESET, True)
    fresh = host.metadata()
    assert all(fresh[k] == s[k] for k in ("level", "count", "cleared", "state_hash", "tick", "players"))
    assert not fresh["active"] and not fresh["retry"]


def drive(host, n, level):
    s = host.metadata()
    assert (s["level"], s["count"], s["tick"], s["active"]) == (level, n, 0, 0)
    assert s["phase"] == "playing" and s["cleared"] == (1 << (level-1))-1
    assert not any(s.get(k, {}).get("practice") for k in ("mine", "factory"))
    entry_marks = s["cleared"]
    frames = meadow(n, level) if level <= 4 else None
    course = iter(masks(n, level)) if 5 <= level <= 12 else None
    route = []
    # Silence is only a review cue. A stationary guard can be doing
    # essential work, and a sequential replay may artificially wait.
    quiet, longest = [0]*n, [0]*n
    for t in range(4000):
        if frames is not None:
            commands = frames[t]
        else:
            row = next(course) if course is not None else factory(s, t)
            commands = [32+8*i+mask for i, mask in enumerate(row)]
        for code in commands:
            host.action(code, True)
        route.append(commands)
        host.step(False, False, False)
        s = host.metadata()
        assert s["phase"] in ("playing", "won") and not s["retry"], (t, s)
        for i, p in enumerate(s["players"]):
            quiet[i] = 0 if p["keys"] else quiet[i]+1
            longest[i] = max(longest[i], quiet[i])
        if s["phase"] == "won":
            break
        assert s["cleared"] == entry_marks
    assert s["phase"] == "won" and s["ready"] == (1 << n)-1
    assert s["cleared"] == (1 << level)-1
    for _ in range(8):
        host.step(False, False, False)
    assert host.metadata()["cleared"] == s["cleared"]
    host.action(FACTORY if level == 12 else NEXT, True)
    after = host.metadata()
    assert (after["level"], after["cleared"], after["count"]) == (level % 16+1, s["cleared"], n)
    return route, longest, s["state_hash"]


def omit_seats(host, n, level, route):
    for seat in range(n):
        host.action(LEVELS[level-1], True)
        for commands in route:
            for code in commands:
                if not 32+8*seat <= code < 40+8*seat:
                    host.action(code, True)
            host.step(False, False, False)
        s = host.metadata()
        assert s["level"] == level and s["phase"] != "won", ("idle seat cleared", level, n, seat)


def run(host, writer):
    for n in range(2, 7):
        host.action(10+n, True)
        assert host.metadata()["cleared"] == 0
        routes = []
        for level in range(1, 17):
            label = f"{1+(level-1)//4}-{1+(level-1)%4}"
            try:
                route, longest, digest = drive(host, n, level)
            except Exception:
                print(f"FAIL {n}P {label} tick={host.metadata()['tick']}", flush=True)
                raise
            routes.append(route)
            if writer:
                writer.writerow([n, label, len(route), digest, *longest, *([""]*(6-n))])
        print(f"{n}P 16 rooms, steps {[len(r) for r in routes]}, marks=ffff", flush=True)
        for level, route in enumerate(routes, 1):
            # Exercise restarts separately. A reset immediately after NEXT
            # would hide stale inputs or mechanisms carried across rooms.
            host.action(LEVELS[level-1], True)
            exercise_entry(host, host.metadata())
            omit_seats(host, n, level, route)
        host.action(81, True)
    for n in range(2, 7):
        host.action(10+n, True)
        assert host.metadata()["cleared"] == 0xffff
    print("PASS 80 wins, switches, pauses, resets and exits, 320 single-seat omissions, five rosters")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O to enable checks")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--csv", type=Path, help="Write native steps and longest zero-input stretches per seat")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            if args.csv:
                args.csv.parent.mkdir(parents=True, exist_ok=True)
                with args.csv.open("w", encoding="utf-8", newline="") as stream:
                    report = csv.writer(stream)
                    report.writerow(["players", "room", "steps", "hash", *[f"quiet_{i}" for i in range(1, 7)]])
                    run(runtime, report)
            else:
                run(runtime, None)
        finally:
            runtime.close()
