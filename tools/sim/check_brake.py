#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""4-3 public Host replay. Inputs come only from the same cues as on screen."""
import os
from pathlib import Path
import tempfile

from check_factory import GenericHostRuntime, PROJECT, LEFT, RIGHT, JUMP, SEAT, KEYS

MANUAL, PRACTICE, MARK = 157, 158, 1 << 14
SPRING = 72
SEND, RECEIVE = 4, 5
SHOULDER, BRIDGE = 2, 5
NEAR, FAR, MIDDLE = 1, 2, 3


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


def middle_walk(s, i):
    """Manually queue one jumper at a time. Leave the left footprint first."""
    f, people = s["factory"], s["players"]
    p, middle = people[i], f["middle"]
    if f["practice"]:
        return f["cue"]
    if p["floor"] == 0:
        return LEFT | (JUMP if p["vy"] < 0 else 0)
    if p["x"] < 195:
        return LEFT
    if middle & (1 << i):
        if middle.bit_count() < 2:
            return LEFT
        if f["flap"] < f["open_ticks"] or any(
                q["x"] < p["x"] for j, q in enumerate(people) if middle & (1 << j)):
            return 0
        return LEFT | JUMP
    if not middle and f["team"] & (1 << i):
        return RIGHT
    if p["x"] > 350:
        return LEFT
    if middle.bit_count() >= 2 or any(
            195 <= q["x"] < p["x"] and not middle & (1 << j) for j, q in enumerate(people)):
        return 0
    return LEFT | (JUMP if p["x"] <= 335 else 0)


def steer(s, i):
    f, p = s["factory"], s["players"][i]
    stage = f["stage"]
    forward = RIGHT if f["direction"] > 0 else LEFT
    if f["timer"]:
        return 0
    if stage < 2 or stage == 8:
        return forward
    if stage == SEND:
        return middle_walk(s, i)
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
        assert not (f["misses"] or f["tension"] or f["rescue"]), (n, seat, t, s)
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


def hazard(host, stage, release, manual, direct=False):
    """At each handoff either miss the takeoff or release during a teammate's jump."""
    guard = int(stage in (2, 5, 6))
    runner = 1-guard
    seat = guard if release else runner
    s = start(host, 2, seat, manual)
    began, stretch = None, []
    for t in range(1700):
        f = s["factory"]
        keys = {i: steer(s, i) for i in (range(2) if manual else [seat])}
        if f["stage"] == stage:
            assert f["team"] == 1 << guard, (seat, stage, s)
            p = s["players"][runner]
            d = p["x"] if f["direction"] > 0 else 480-p["x"]
            if release:
                if began is None and (stage in (SEND, RECEIVE) or d >= 222 and not p["floor"]):
                    began = t
                if began is not None:
                    away = RIGHT if f["direction"] > 0 else LEFT
                    if stage % 2:
                        away = 3-away
                    keys[guard] = away if t-began < 12 else 0
                    if stage in (SEND, RECEIVE):
                        # Delay the jump so the spring expires over the gap.
                        # In the return crossing the runner is on the belt already.
                        keys[runner] = 0
                        if direct:
                            keys[runner] = LEFT
                        elif stage == SEND and t-began >= 60:
                            keys[runner] = LEFT | JUMP
                        if f["tension"]:
                            assert not f["speed"] and not f["rescue"]
                            stretch.append(f["tension"])
            else:
                # Back off the shared footprint to miss the first jump
                # again while the partner holds the receiving brake.
                if stage == RECEIVE:
                    if p["x"] >= 320:
                        began = t
                    keys[runner] = RIGHT if began is None else LEFT
                elif stage == SEND:
                    # Ignore the stop-and-jump cue and walk off the edge.
                    keys[runner] = LEFT
                else:
                    keys[runner] &= ~JUMP
        s = step(host, s, keys)
        if s["phase"] == "retry":
            break
    f = s["factory"]
    assert s["retry"] == 48 and f["stage"] == stage and s["wet"] == 1 << runner, (stage, release, manual, s)
    assert s["players"][runner]["y"] >= f["y"] + 14 and not s["ready"]
    if release:
        assert began is not None
        if direct:
            assert f["tension"] and not f["speed"]
        else:
            assert f["speed"] < 0
            assert stretch == (list(range(SPRING, 0, -1)) if stage in (4, 5) else [])
    if os.getenv("BRAKE_SHOTS") and stage == 2 and not manual:
        path = Path(os.environ["BRAKE_SHOTS"])/f"brake-hit-{int(release)}.png"
        path.write_bytes(host.frame())
    for _ in range(s["retry"]):
        s = step(host, s, {})
    assert s["tick"] == 0 and s["phase"] == "playing" and not s["wet"]
    assert s["level"] == 15 and s["active"] == seat and s["count"] == 2
    assert s["factory"]["stage"] == 0 and s["factory"]["practice"] != manual
    assert not any(s["factory"][k] for k in ("misses", "rescue", "tension", "middle", "flap", "dip"))
    assert all(p["y"] == 472 and not p["keys"] for p in s["players"])


def pair(host, route):
    """Only P2's choice of footprint changes. P1 makes exactly the same jump."""
    s = start(host, 2, manual=True)

    def play(left, right, ticks):
        nonlocal s
        for _ in range(ticks):
            s = step(host, s, {0: left, 1: right})
            assert s["phase"] == "playing", s
        return s["factory"]

    for _ in range(600):
        if s["factory"]["stage"] == SEND:
            break
        s = step(host, s, {i: steer(s, i) for i in (0, 1)})
    assert s["factory"]["near_bar"] == 1
    play(0, LEFT | JUMP, 24 if route == "shoulder" else 52)
    f = play(0, 0, 48)
    assert f["middle"] == 2 and not f["flap"] and not f["misses"]
    if route == "solo":
        # The old tactic of keeping yellow held until blue no longer works.
        for _ in range(2):
            f = play(0, LEFT | JUMP, 25)
            assert not f["flap"] and s["players"][1]["x"] == 195
            f = play(0, 0, 35)
            assert f["middle"] == 2 and not f["far_bar"]
        # Simply releasing yellow will unfold the gate, but an empty
        # centre folds it again even with the spring completely fresh.
        f = play(LEFT, 0, 26)
        assert f["flap"] == f["open_ticks"]
        f = play(0, LEFT | JUMP, 25)
        assert f["tension"] and not f["speed"] and not f["flap"]
        assert s["players"][1]["x"] == 195
        f = play(0, 0, 45)
        assert f["rescue"] == MIDDLE and f["middle"] == 2 and not f["far_bar"]
        return
    play(LEFT, 0, 41)
    play(LEFT | JUMP, 0, 32)
    f = play(0, 0, 19)
    a, b = s["players"]
    assert f["middle"] == 3 and f["flap"] == f["open_ticks"]
    assert b["floor"] == BRIDGE
    if route == "shoulder":
        assert a["floor"] == SHOULDER and a["support"] == 1 and not f["dip"], s
    else:
        assert a["floor"] == BRIDGE and a["x"] >= b["x"]+30, s
        assert a["y"]-b["y"] == f["dip"] > 0
    if route == "together":
        f = play(LEFT | JUMP, LEFT | JUMP, 25)
        assert not f["middle"] and not f["flap"] and f["tension"]
        assert min(p["x"] for p in s["players"]) >= 195
        f = play(0, 0, 55)
        assert f["middle"] == 3 and f["rescue"] == MIDDLE and not f["far_bar"]
        return
    if route == "rethink":
        # One jump from the rear cannot clear the step. Converting to a
        # shoulder pass in place still works, but needs a new takeoff.
        f = play(LEFT | JUMP, 0, 60)
        assert f["middle"] == 3 and not f["far_bar"] and s["players"][0]["support"] == 1
        play(0, 0, 5)
    new_guard = 2 if route == "swap" else 1
    f = play(LEFT | JUMP if new_guard == 1 else 0, LEFT | JUMP if new_guard == 2 else 0, 90)
    assert f["stage"] == RECEIVE and f["far_bar"] == new_guard and not f["misses"], s
    assert f["flap"] == f["open_ticks"] and not f["dip"]
    checked = False
    for _ in range(800):
        s = step(host, s, {i: steer(s, i) for i in (0, 1)})
        f = s["factory"]
        assert not f["misses"] and not f["tension"]
        if f["stage"] == 6:
            assert f["team"] == f["held"] == new_guard, s
            checked = True
        if s["phase"] != "playing":
            break
    assert checked and s["phase"] == "won" and s["cleared"] & MARK and s["ready"] == 3, s


def rescue(host, n, mode, stage=SEND, practice=False):
    """Lose one load, check the counted rescue and continue through the exit."""
    guard = (n+1)//2-1 if stage == SEND else 1
    runner = guard+1 if stage == SEND else 0
    s = start(host, n, seat=guard, manual=not practice)
    began = None
    unrolled = False
    for t in range(1800):
        f = s["factory"]
        keys = {i: steer(s, i) for i in ([guard] if practice else range(n))}
        if f["stage"] == stage and began is None:
            # The last runner has cleared the gate but still needs to
            # walk to blue. The teammate on the footprint lifts off.
            if mode not in ("far", "both") or (s["players"][runner]["x"] <= 124
                    and f["middle"] == 1 << guard and f["far_bar"].bit_count() == n//2-1):
                began = t
        if began is not None:
            dt = t-began
            if mode in ("far", "both"):
                keys[guard] = JUMP
                # Delay the runner so both feet land together on frame 49.
                if mode == "both" and dt < 23:
                    keys[runner] = 0
            elif mode == "stack":
                keys = {guard: RIGHT | JUMP, runner: 0}
            else:
                away = LEFT if stage == SEND else RIGHT
                keys[guard] = away if dt < 12 else 3-away
                if not practice:
                    keys[runner] = 0
            if f["tension"]:
                assert f["misses"] == 1 and not f["speed"] and not f["rescue"]
                assert f["near_bar"].bit_count() < (n+1)//2
                assert f["far_bar"].bit_count() < n//2
                if not unrolled:
                    assert f["tension"] == SPRING
                    if mode == "near":
                        host.action(3, True)
                        frozen = host.metadata()
                        for _ in range(8):
                            host.step(False, False, False)
                        assert host.metadata()["state_hash"] == frozen["state_hash"]
                        host.action(3, True)
                        s = host.metadata()
                    unrolled = True
                    if os.getenv("BRAKE_SHOTS"):
                        path = Path(os.environ["BRAKE_SHOTS"])/f"spring-{n}-{mode}.png"
                        path.write_bytes(host.frame())
            if f["rescue"]:
                break
        s = step(host, s, keys)
        assert s["phase"] == "playing", (n, mode, stage, t, s)
    expected = FAR if mode in ("both", "far") or stage == RECEIVE else NEAR
    assert unrolled and f["rescue"] == expected and not f["tension"] and not f["speed"], (mode, s)
    assert f["stage"] == (RECEIVE if expected == FAR else SEND) and f["misses"] == 1
    if expected == FAR:
        assert f["flap"] == f["open_ticks"], "blue rescue must latch on the same tick"
    if mode == "both":
        assert f["middle"] and f["far_bar"], s
    if mode == "stack":
        assert s["players"][guard]["floor"] == SHOULDER and f["near_bar"] == 3
    if mode == "tap":
        # Repeatedly lift off with the runner still short of the far
        # plate. Every gap unwinds immediately, even after one tick on.
        for _ in range(3):
            for tick in range(70):
                s = step(host, s, {guard: 0 if tick else JUMP, runner: 0})
                f = s["factory"]
                assert not f["tension"] and f["misses"] == f["rescue"] == 1
                if f["near_bar"]:
                    assert tick and not f["speed"]
                    break
                assert f["speed"] < 0
            else:
                raise AssertionError(s)
        return
    for _ in range(1200):
        s = step(host, s, {i: steer(s, i) for i in ([guard] if practice else range(n))})
        f = s["factory"]
        assert f["misses"] == 1 and f["rescue"] == expected and not f["tension"]
        if s["phase"] != "playing":
            break
    assert s["phase"] == "won", (n, mode, stage, s)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for route in ("shoulder", "swap", "solo", "together", "rethink"):
                pair(host, route)
            print("4-3 both swaps, opposite next guards, solo and simultaneous blocks, late restack OK")
            for stage in range(2, 8):
                for release in (True, False):
                    hazard(host, stage, release, manual=release and stage in (4, 5))
                    if stage <= 3:
                        hazard(host, stage, release, manual=True)
            hazard(host, 4, True, manual=True, direct=True)
            print("4-3 missed jumps, brake releases, spring expiry and real gear hits OK")
            for mode in ("near", "far", "both", "tap"):
                rescue(host, 2, mode)
            rescue(host, 3, "stack")
            for n in (4, 5, 6):
                rescue(host, n, "far")
            rescue(host, 2, "near", practice=True)
            rescue(host, 2, "return", stage=5, practice=True)
            print("4-3 near, far, simultaneous, tower, no refresh and practice saves OK")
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
