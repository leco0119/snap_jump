#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Compare the original 1-2 solo replay with a simultaneous team on the native Host."""

import os
import tempfile
from pathlib import Path

from check import AIR, GROUND, HILL, JUMP, PROJECT, RIGHT, SHOULDER, STAIR, GenericHostRuntime
from check_campaign import meadow, omit_seats

WALL = 2
LIP, BODY, FLAG = 206, 30, 470
GATE, LOWERED = 282, 24


def bells(players, m, rider, tick):
    """The former base rides. Move the whole line onto the green board."""
    keys = [0]*len(players)
    if tick < 58:
        if tick < 12:
            keys[rider] = JUMP
        elif tick < 22:
            keys[rider] = RIGHT | JUMP
    elif m["phase"] < 2:
        for i, p in enumerate(players):
            if i == rider:
                if m["travel"] == LOWERED and p["x"] >= 240:
                    keys[i] = JUMP
            elif p["x"] < GATE and (p["vx"] or tick == 58):
                keys[i] = RIGHT
    else:
        keys = [RIGHT]*len(players)
    return keys


def climb(state, base, tick):
    """The next climber leaves when the previous one clears the wall."""
    players = state["players"]
    occupied = any(q["support"] == base or (q["floor"] == AIR and q["x"] <= LIP)
                   for q in players)
    keys = [0]*len(players)
    for i, p in enumerate(players):
        if state["unlocked"]:
            # Leave a body-width for everyone behind. The base can already
            # climb the new stair while the rest run past the flag.
            rank = len(players)-1 if i == base else i-(i > base)
            if p["x"] < FLAG + BODY*(len(players)-1-rank):
                keys[i] = RIGHT
            if i == base and p["floor"] in (GROUND, STAIR):
                keys[i] |= JUMP
        elif i == base:
            if p["x"] < LIP:
                keys[i] = RIGHT
        elif base == 1 and tick < 44:
            # Seat 1 jumps in place. Let seat 2 pass before the queue moves.
            keys[i] = JUMP if i == 0 and tick == 0 else 0
        elif p["floor"] == SHOULDER:
            assert p["support"] == base
            keys[i] = RIGHT | JUMP
        elif p["floor"] == GROUND:
            if players[base]["x"] == LIP and p["x"] >= LIP - BODY:
                if not occupied:
                    keys[i] = RIGHT | JUMP
            elif not any(0 < q["x"]-p["x"] <= BODY and q["floor"] == GROUND for q in players):
                keys[i] = RIGHT
        elif p["floor"] == AIR or (p["floor"] == HILL and p["vx"]):
            keys[i] = RIGHT
    return keys


def run(host, n, base=None):
    host.action(10+n, True)
    host.action(80+WALL, True)
    s = host.metadata()
    rows = meadow(n, WALL) if base is None else None
    path, longest, idle = [], [0]*n, [0]*n
    photos = os.environ.get("GRASS_SHOTS") if n == 6 and base == 0 else None
    stage = 0
    mounted = set()
    overlap = flag_run = carried = False
    for t in range(len(rows) if rows is not None else 1200):
        if rows is not None:
            commands = rows[t]
        else:
            if stage:
                keys = bells(s["players"], s["meadow"], base, t-stage)
            else:
                keys = climb(s, base, t)
            commands = [32+8*i+k for i, k in enumerate(keys)]
        for code in commands:
            host.action(code, True)
        path.append(commands)
        host.step(False, False, False)
        s = host.metadata()
        players, m = s["players"], s["meadow"]
        for i, p in enumerate(players):
            idle[i] = 0 if p["keys"] else idle[i]+1
            longest[i] = max(longest[i], idle[i])
        if not stage and m["stage"]:
            stage = t+1
        if rows is None:
            previous = overlap, flag_run, carried
            if stage:
                assert m["team"] == 1 << base
                if m["phase"] == 1 and players[base]["support"] >= 0:
                    carried = True
            else:
                mounted.update(i for i, p in enumerate(players) if p["support"] == base)
                if not s["lift"] and sum(p["floor"] == AIR and p["y"] < 320 for p in players) >= 2:
                    overlap = True
                if s["unlocked"] and players[base]["floor"] == AIR and players[base]["y"] < 285:
                    flag_run |= any(p["floor"] == HILL and p["vx"] > 0 for p in players)
            if photos and previous != (overlap, flag_run, carried):
                folder = Path(photos)
                folder.mkdir(parents=True, exist_ok=True)
                name = "bells" if carried else "flag" if flag_run else "shoulder"
                (folder / f"6p-{name}.png").write_bytes(host.frame())
        if s["phase"] == "won":
            break
    assert s["phase"] == "won" and s["ready"] == (1 << n)-1, (n, base, players)
    if rows is None:
        assert mounted == set(range(n)) - {base}
        assert (n == 2 or overlap) and flag_run and carried and m["phase"] == 2
    return longest, path


def check(host):
    omissions = 0
    for n in range(2, 7):
        old, solo = run(host, n)
        for base in (0, 1):
            quiet, team = run(host, n, base)
            print(f"1-2 {n}P wall base {base+1}: {len(solo)} -> {len(team)} steps, "
                  f"longest zero input per seat {old} -> {quiet}", flush=True)
            assert len(team) < len(solo) and max(quiet) < max(old)
            omit_seats(host, n, WALL, team)
            omissions += n
    print(f"PASS both bases with 2-6 players, {omissions} single-seat omissions blocked")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O so the replay assertions are enabled")
    with tempfile.TemporaryDirectory() as temp:
        runtime = GenericHostRuntime(PROJECT, Path(temp))
        try:
            check(runtime)
        finally:
            runtime.close()
