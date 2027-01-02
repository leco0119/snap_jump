#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Rehearse the post office with actual seat inputs, including a partner changing plans."""
import os
import tempfile
from pathlib import Path

import cross_demo
import mail_demo
import reel_demo
from check_factory import GenericHostRuntime, PROJECT, JUMP, RIGHT, LEFT, advance


def play(h, n, room, rows, name="", shots=()):
    h.action(82+room, True)
    h.action(10+n, True)
    history = []
    quiet, idle = [0]*n, [0]*n
    for t, (keys, _) in enumerate(rows, 1):
        assert len(keys) == n
        s = advance(h, 1, *keys)
        history.append(s)
        if t in shots and (folder := os.environ.get("CREW_SHOTS")):
            path = Path(folder)
            path.mkdir(parents=True, exist_ok=True)
            (path / f"{n}p-{name}-{t}.png").write_bytes(h.frame())
        for i, p in enumerate(s["players"]):
            idle[i] = 0 if p["keys"] else idle[i]+1
            quiet[i] = max(quiet[i], idle[i])
        if s["phase"] == "won":
            break
    if name:
        assert s["phase"] == "won", (name, n, t, s["mail"], s["players"])
        # A regression budget for these input recordings, never a game timer.
        assert max(quiet) <= 8 * 60, (name, n, "check for waiting seats", quiet)
        print(f"{n}P {name} won {t}, longest neutral ticks {quiet}", flush=True)
    return history


def cross(h, n):
    if n == 3:
        for choice in range(4):
            trail = play(h, n, 6, mail_demo.script(n, 6, skip=choice), f"skip-{choice}", (220, 447))
            assert trail[-1]["mail"]["skip"] == choice
            visited = {s["mail"]["pos"][0] for s in trail}
            assert (2 not in visited) == bool(choice & 1)
            assert (4 not in visited) == bool(choice & 2)
        return
    for high in (1, 2):
        good = cross_demo.script(n, high)
        alt = cross_demo.script(n, 3-high)
        states = play(h, n, 6, good, f"high-{high}", (55, 107, 209, 271, 324, 342, 411))
        assert states[-1]["mail"]["high"] == high
        assert states[-1]["mail"]["pos"] == [7, 7, 0]
        assert states[-1]["mail"]["seals"] == 37
        # Keep both wings exactly as they were. Only the spring in the
        # middle changes direction. Both wrong receiving formations fail.
        inner = (2, 3) if n == 6 else (1, n-2)
        wrong = [(tuple(b[i] if i in inner else a[i] for i in range(n)), "")
                 for (a, _), (b, _) in zip(good, alt)]
        bad = play(h, n, 6, wrong)
        assert bad[-1]["mail"]["high"] == 3-high
        assert bad[356]["mail"]["pos"] == [3, 4, 0] and bad[-1]["phase"] != "won"
        # A real missed catch leaves the low lane free to finish. No copy
        # of either letter, no mandatory repeat of the other team's relay.
        retry = play(h, n, 6, cross_demo.script(n, high, True), f"retry-{high}")
        lane = high-1
        if n < 6:
            assert retry[412]["mail"]["pos"][lane] == 3+lane
            assert retry[412]["mail"]["pos"][1-lane] == (1 if lane == 0 else 6)
            assert sum(s["mail"]["flight"][lane] == 30 for s in retry) == 2
            continue
        assert retry[354]["mail"]["pos"][lane] == 3+lane
        assert retry[354]["mail"]["pos"][1-lane] == (2 if lane == 0 else 5)
        assert sum(s["mail"]["flight"][lane] == 30 for s in retry) == 2
        assert sum(s["mail"]["flight"][1-lane] == 18 for s in retry) == 5
        # One outside pair starts late. Neither pair should lose its lamp.
        wait = 100
        delayed = []
        for t in range(len(good)+wait):
            a = good[min(t, len(good)-1)][0]
            b = good[max(t-wait, 0)][0] if t>=wait else (0,)*n
            delayed.append(((a[:2]+b[2:]) if t<211 else b, ""))
        trail = play(h, n, 6, delayed, f"late-{high}")
        assert trail[167]["mail"]["seals"] == 1
        # Neither early release nor an empty shoulder gets a lamp.
        for release in (1, 11):
            rows = [(tuple(k if i in (1, 4) else 0 for i, k in enumerate(keys)), "")
                    for keys, _ in good[:60]]
            rows += [((JUMP, 0, 0, 0, 0, JUMP), "")]*release + [((0,)*n, "")]
            s = play(h, n, 6, rows)[-1]
            assert s["mail"]["soft"] == 18 and s["mail"]["seals"] == 0


def preselect(h, rows, states, gear):
    """Compare an early knot with the same catch on the next empty pass."""
    # Move only the first operator's jump from tick 709 to tick 490.
    early = list(rows[:708])
    for i in range(10):
        keys, _ = early[489+i]
        early[489+i] = ((JUMP, *keys[1:]), "preselect")
    target = states[717]["mail"]["box"]["clock"]
    wait = [((0,)*6, "wait for the empty hook")]*114
    probe = play(h, 6, 8, early+wait)
    assert probe[649]["mail"]["reel"]["gear"] == gear
    # Match the phase through neutral inputs only. No state rewrites.
    delay = next(i for i, s in enumerate(probe[708:], 1) if s["mail"]["box"]["clock"] == target)
    run = play(h, 6, 8, early+wait[:delay]+list(rows[718:]))
    assert run[-1]["phase"] == "won" and not run[-1]["mail"]["box"]["drops"]
    idle = longest = 0
    for s in run:
        idle = 0 if s["players"][0]["keys"] else idle+1
        longest = max(longest, idle)
    print(f"6P gear-{gear} preselected, first operator neutral {longest} ticks")


def reel(h, n):
    for gear in (1, 2):
        rows = reel_demo.script(n, gear)
        states = play(h, n, 8, rows, f"gear-{gear}", (551, 715, 763, 800, 911, 1130))
        shots = []
        for s in states:
            b = s["mail"].get("box")
            if not b:
                continue
            assert not b["drops"]
            if b["swing"] and b["leg"] == len(shots):
                shots.append(b["landing"])
                assert b["gear"] == gear and b["swing"] == (1 if gear==1 else -1)
        assert len(shots) == (n+1)//2, shots
        print("landing x", shots)
        if n != 6:
            continue
        preselect(h, rows, states, gear)
        # Only silence the crew that has just handed over. Both other
        # crews still get every one of their successful inputs.
        for leg, seats in ((1, (4, 5)), (2, (2, 3))):
            begin = next(i for i, s in enumerate(states)
                         if s["mail"].get("box", {}).get("leg") == leg)
            end = next(i for i, s in enumerate(states[begin:], begin)
                       if s["mail"]["box"]["swing"])
            reel = states[begin]["mail"]["reel"]
            assert (reel["top"], reel["base"]) == seats and not reel["gear"]
            silent = list(rows[:begin+1])
            silent.extend((tuple(0 if i in seats else k for i, k in enumerate(keys)), "")
                          for keys, _ in rows[begin+1:end+1])
            stalled = play(h, n, 8, silent)[begin:]
            assert all(s["mail"]["box"]["leg"] == leg and not s["mail"]["box"]["gear"]
                       and s["mail"]["box"]["mode"] != 5 for s in stalled), (gear, leg)
        # Same carrier, same rider. Move only the rope base to the other
        # detent, or let the next stack keep occupying the long landing.
        for case in ("wrong bumper", "occupied", "no knot"):
            changed = []
            for t, (keys, _) in enumerate(rows[:865], 1):
                k = list(keys)
                if case == "wrong bumper" and 474 <= t < 480:
                    k[1] = LEFT if gear == 1 else RIGHT
                if case == "occupied" and 766 <= t < 796:
                    k[3] = 0
                if case == "no knot" and 709 <= t < 721:
                    k[0] = 0
                changed.append((k, ""))
            result = play(h, n, 8, changed)[-1]["mail"]["box"]
            # The short-route carrier can brake on a longer cable too, as
            # long as the actual landing is on the right hat.
            passed = case in ("occupied", "wrong bumper") and gear == 1
            if case == "wrong bumper" and gear == 2:
                assert not result["leg"] and not result["drops"] and result["mode"] == 5, result
                continue  # A red trajectory keeps the rider safely on the hook.
            assert result["leg"] == int(passed) and result["drops"] == int(not passed), (case, result)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        host = GenericHostRuntime(PROJECT, Path(temp))
        try:
            for size in range(3, 7):
                cross(host, size)
                reel(host, size)
        finally:
            host.close()
