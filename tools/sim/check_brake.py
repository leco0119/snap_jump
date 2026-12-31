#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""4-3 public Host replay. Inputs come only from the same cues as on screen."""
import os
from pathlib import Path
import tempfile

from check_factory import GenericHostRuntime, PROJECT, LEFT, RIGHT, JUMP, SEAT, KEYS

MANUAL, PRACTICE, MARK = 157, 158, 1 << 14


def start(host, n, seat=0, manual=False):
    for code in (10+n, MANUAL if manual else PRACTICE, SEAT+seat):
        host.action(code, True)
    s = host.metadata()
    assert s["level"] == 15 and s["count"] == n and s["active"] == seat
    assert s["factory"]["practice"] != manual
    return s


def step(host, s, keys):
    for i, k in keys.items():
        if s["players"][i]["keys"] != k:
            host.action(KEYS+i*8+k, True)
    host.step(False, False, False)
    return host.metadata()


def steer(s, i):
    f, p = s["factory"], s["players"][i]
    stage = f["stage"]
    forward = RIGHT if f["direction"] > 0 else LEFT
    if f["timer"]:
        return 0
    if stage < 2 or stage == 8:
        return forward
    if f["team"] & (1 << i):
        return forward if stage % 2 else 3-forward
    position = p["x"] if forward == RIGHT else 480-p["x"]
    if f["speed"] and position < 190:
        return 0
    if p["floor"] == 0:
        return forward | (JUMP if p["vy"] < 0 else 0)
    if p["keys"] & JUMP:
        return forward
    if 145 <= position < 205 or (stage >= 4 and 219 <= position < 300):
        return forward | JUMP
    return forward


def run(host, n, seat=0, manual=False, delay=0, reaction=0):
    s = start(host, n, seat, manual)
    cleared = s["cleared"]
    stages = set()
    snapshots = set()
    tap, last_tap = None, -100
    for t in range(3000):
        f = s["factory"]
        stage = f["stage"]
        stages.add(stage)
        if os.getenv("BRAKE_SHOTS") and n == 6 and seat == 0 and not manual:
            key = (stage, int(f["timer"] > 0))
            if key not in snapshots:
                path = Path(os.environ["BRAKE_SHOTS"])/f"brake-{stage}-{key[1]}.png"
                path.write_bytes(host.frame())
                snapshots.add(key)
        if t == 35:
            host.action(3, True)
            frozen = host.metadata()
            for _ in range(12):
                host.step(False, False, False)
            s = host.metadata()
            assert s["phase"] == "paused" and s["state_hash"] == frozen["state_hash"]
            host.action(3, True)
            s = host.metadata()
        keys = {i: steer(s, i) for i in (range(n) if manual else [seat])}
        if reaction:
            # Keep walking even while reacting to the cue. Jump for the
            # same three ticks as a 50 ms keyboard tap at 60 Hz.
            if f["cue"] & JUMP and s["players"][seat]["floor"] and tap is None and t-last_tap >= 18:
                tap = t+reaction
            if t == tap:
                last_tap, tap = t, None
            keys[seat] &= ~JUMP
            if t-last_tap < 3:
                keys[seat] |= JUMP
        if t < delay:
            keys[seat] = 0
        s = step(host, s, keys)
        assert s["phase"] != "retry", (n, seat, t, s)
        for i, p in enumerate(s["players"]):
            assert 20 <= p["x"] <= 460 and 54 <= p["y"]-s["factory"]["camera_y"] <= 400
            for q in s["players"][:i]:
                assert abs(p["x"]-q["x"]) >= 30 or abs(p["y"]-q["y"]) >= 51, (t, n, seat, s)
        if s["phase"] == "won":
            break
    assert stages == set(range(9)) and s["phase"] == "won", (t, n, seat, s)
    assert s["ready"] == (1 << n)-1
    assert s["cleared"] == (cleared | MARK if manual else cleared)
    return s["state_hash"]


def hazard(host, stage, release, manual):
    """At each handoff either miss the takeoff or release during a teammate's jump."""
    guard = int(stage in (2, 5, 6))
    runner = 1-guard
    seat = guard if release else runner
    s = start(host, 2, seat, manual)
    began = None
    for t in range(1700):
        f = s["factory"]
        keys = {i: steer(s, i) for i in (range(2) if manual else [seat])}
        if f["stage"] == stage:
            assert f["team"] == 1 << guard, (seat, stage, s)
            p = s["players"][runner]
            d = p["x"] if f["direction"] > 0 else 480-p["x"]
            if release:
                if began is None and d >= 222 and not p["floor"]:
                    began = t
                if began is not None:
                    away = RIGHT if f["direction"] > 0 else LEFT
                    if stage % 2:
                        away = 3-away
                    keys[guard] = away if t-began < 12 else 0
            else:
                keys[runner] &= ~JUMP
        s = step(host, s, keys)
        if s["phase"] == "retry":
            break
    f = s["factory"]
    assert s["retry"] == 48 and f["stage"] == stage and s["wet"] == 1 << runner, (stage, release, manual, s)
    assert s["players"][runner]["y"] >= f["y"] + 14 and not s["ready"]
    if release:
        assert began is not None and f["speed"] < 0
    if os.getenv("BRAKE_SHOTS") and stage == 2 and not manual:
        path = Path(os.environ["BRAKE_SHOTS"])/f"brake-hit-{int(release)}.png"
        path.write_bytes(host.frame())
    for _ in range(s["retry"]):
        s = step(host, s, {})
    assert s["tick"] == 0 and s["phase"] == "playing" and not s["wet"]
    assert s["level"] == 15 and s["active"] == seat and s["count"] == 2
    assert s["factory"]["stage"] == 0 and s["factory"]["practice"] != manual
    assert all(p["y"] == 472 and not p["keys"] for p in s["players"])


def main():
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for stage in range(2, 8):
                for release in (True, False):
                    hazard(host, stage, release, manual=False)
                    if stage <= 3:
                        hazard(host, stage, release, manual=True)
            print("4-3 missed jumps and brake releases, both directions, full resets OK")
            for n in range(2, 7):
                for seat in range(n):
                    run(host, n, seat, delay=70)
                run(host, n, manual=True)
                print(f"4-3 {n}P all seats and manual OK")
            for seat in range(6):
                run(host, 6, seat, reaction=13)
            print("4-3 6P delayed takeoff after prompt, 50 ms taps OK")
        finally:
            host.close()


if __name__ == "__main__":
    main()
