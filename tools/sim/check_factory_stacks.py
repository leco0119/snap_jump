#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Replay a rider reaching an independent switch on someone else's hat."""
import tempfile
from pathlib import Path

import check_factory as crate
import check_freight as lift
import check_switch as race
from check_factory import GenericHostRuntime, PROJECT, LEFT, RIGHT, JUMP, SEAT, KEYS, advance


def step(host, s, keys):
    if s["factory"]["practice"]:
        i = s["active"]
        host.action(KEYS + i*8 + keys[i], True)
        result = advance(host, 1)
    else:
        result = advance(host, 1, *keys)
    assert result["tick"] == s["tick"] + 1 and not result["retry"], result
    assert result["cleared"] == s["cleared"]
    return result


def release(host, s, rider, other):
    """Manual riders step down. In practice change seats and let a bot do it."""
    assert s["players"][rider]["support"] >= 0
    f = s["factory"]
    # The car has just docked in the practice replay. The tower still
    # counts as cargo until its base reaches the row of separate pedals.
    on_car = s["level"] == 13 and f["practice"]
    assert f["stacked"] == (0 if on_car else 1 << rider), (rider, f)
    if s["factory"]["practice"]:
        assert s["active"] == rider
        host.action(SEAT + other, True)
        s = host.metadata()
        assert s["active"] == other
    return s


def blue_car(host):
    # 4-1 accepts a tower on the car, then needs three separate pedals.
    s = crate.start(host, 5, crate.MANUAL)
    for t in range(1000):
        f = s["factory"]
        if f["phase"] == crate.ROOF:
            break
        keys = [0]*5
        if f["phase"] == crate.LOAD:
            if f["box"] < f["slot"]:
                keys = [RIGHT]*5
            else:
                for i in range(2, 5):
                    x = s["players"][i]["x"]
                    if x < 1030:
                        keys[i] = RIGHT | (JUMP if x < 880 and t % 50 < 30 else 0)
        if f["phase"] == crate.HAUL:
            if t == 750:
                assert f["buttons"].bit_count() == 2 and not f["haul"]
                release(host, s, 4, 0)
            for i in range(2, 5):
                p = s["players"][i]
                down = p["support"] >= 0 or (p["y"] < 666 and p["vx"] < 0)
                keys[i] = LEFT if t >= 750 and down else RIGHT
        s = step(host, s, keys)
    assert 750 < t < 999 and s["factory"]["phase"] == crate.ROOF

    for n in (4, 5, 6):
        s = crate.start(host, n, crate.PRACTICE, n-1)
        for t in range(750):
            f, p = s["factory"], s["players"][-1]
            if f["phase"] == crate.HAUL:
                break
            keys = [0]*n
            if f["phase"] == crate.LOAD:
                jump = f["box"] == f["slot"] and p["x"] < 875 and t % 38 < 32
                keys[-1] = RIGHT | (JUMP if jump else 0)
            s = step(host, s, keys)
        assert s["factory"]["phase"] == crate.HAUL
        s = release(host, s, n-1, 0)
        for _ in range(240):
            s = step(host, s, [0]*n)
            if s["factory"]["phase"] == crate.ROOF:
                break
        assert s["factory"]["phase"] == crate.ROOF


def launch(host, n, practice, mirror=False):
    # 4-2. On the way out the upper crew pins the camera against the
    # piston. On the way back they wait safely between the two gaps.
    rider = n-2 if mirror else 1
    start = 8 if mirror else 28
    forward, back = (LEFT, RIGHT) if mirror else (RIGHT, LEFT)
    s = race.start_switch(host, n, rider, not practice)
    if mirror:
        for _ in range(590):
            if s["factory"]["direction"] < 0:
                break
            s = step(host, s, [race.keys(s, i, 0) for i in range(n)])
        assert s["factory"]["direction"] < 0
    for t in range(400):
        f = s["factory"]
        if f["stage"] != race.WAIT:
            break
        keys = [race.keys(s, i, 0) for i in range(n)]
        along = [1052-p["x"] if mirror else p["x"] for p in s["players"]]
        if mirror:
            for i in range(n//2):
                if along[i] >= 515:
                    keys[i] = 0
        if start <= t < 228:
            keys[rider] = forward | (JUMP if t < start+31 else 0)
        if t == 228:
            assert f["held"].bit_count() == f["team"].bit_count() - 1 and not s["charge"]
            s = release(host, s, rider, n-1 if mirror else 0)
        if t >= 228:
            keys[rider] = back if along[rider] > 132 else 0
            if not mirror and not practice:
                if t <= 268:
                    # Forty ticks of walking off alone cannot free the hat.
                    assert s["players"][rider]["support"] >= 0 and not s["charge"]
                if t >= 268:
                    for i in range(n//2, n):
                        keys[i] = LEFT if along[i] > 480 else 0
        camera = s["camera"]
        s = step(host, s, keys)
        assert abs(s["camera"]-camera) <= 4
        for p in s["players"]:
            assert 19 <= p["x"]-s["camera"] <= 461
    assert 268 < t < 399 and f["stage"] == race.RACE and not f["misses"]


def dock(host, upper, practice):
    # Leave a rider on the blue or yellow switch after routing the box.
    rider = 4 if upper else 1
    s = race.start_switch(host, 6, rider, not practice)
    start = None
    for t in range(820):
        f = s["factory"]
        if f["stage"] == race.SWAP:
            break
        keys = [race.keys(s, i, 0) for i in range(6)]
        if f["stage"] == race.DOCK:
            if start is None:
                start = t
            elapsed = t-start
            x = s["players"][rider]["x"]
            if elapsed < 46:
                target = s["players"][rider-1]["x"] - 15
                keys[rider] = (RIGHT if x < target else 0) | (JUMP if elapsed < 12 else 0)
            elif elapsed < 150:
                keys[rider] = 0
            else:
                if elapsed == 150:
                    assert not s["charge"] and (f["held"] | f["done"]).bit_count() == 5
                    s = release(host, s, rider, 0)
                target = 950 if upper else 814
                if s["players"][rider]["support"] >= 0:
                    keys[rider] = LEFT if x >= target else RIGHT
                else:
                    keys[rider] = RIGHT if x < target-5 else LEFT if x > target+6 else 0
        s = step(host, s, keys)
    assert start and t-start > 150 and f["stage"] == race.SWAP and not f["misses"], (s, upper, practice)


def clutch(host, n, upper, practice):
    # 4-4. Press the floor first, then jump onto another operator's hat.
    rider = 1 if upper else n-2
    for code in (10+n, lift.PRACTICE if practice else lift.MANUAL, SEAT+rider):
        host.action(code, True)
    s, start = host.metadata(), None
    stage = 3 if upper else 2
    offset = (24 if practice or n <= 4 else 32) if upper else 0
    for t in range(1050):
        f = s["factory"]
        if f["stage"] > stage:
            break
        keys = [lift.control(s, i, t) for i in range(n)]
        ready = f["travel"] == 226 if upper else f["held"] & (1 << rider)
        if start is None and f["stage"] == stage and ready:
            start = t
        if start is not None:
            age = t-start
            keys[rider] = (RIGHT if upper else LEFT) | (JUMP if offset <= age < offset+8 else 0)
            if upper:
                for i in range(n-n//2):
                    if i != rider:
                        keys[i] = RIGHT
            if age >= 200:
                if age == 200:
                    assert f["travel"] == (226 if upper else 0) and not f["flags"]
                    s = release(host, s, rider, n-1 if upper else 0)
                x = s["players"][rider]["x"]
                keys[rider] = (LEFT if x > 590 else 0) if upper else (RIGHT if x < 285 else 0)
        s = step(host, s, keys)
    assert start and t-start > 200 and f["stage"] == stage+1
    assert f["held"].bit_count() == (n-n//2 if upper else n//2)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        runtime = GenericHostRuntime(PROJECT, Path(temp))
        try:
            blue_car(runtime)
            print("4-1 car accepts a stack, manual and three practice handoffs light separate pedals")
            for helpers in (False, True):
                launch(runtime, 3, helpers, mirror=True)
                for count in (4, 5, 6):
                    launch(runtime, count, helpers)
                    launch(runtime, count, helpers, mirror=True)
                for high in (False, True):
                    dock(runtime, high, helpers)
                    for count in range(3 if high else 4, 7):
                        clutch(runtime, count, high, helpers)
                print("4-2 launch camera, both docks and 4-4 both clutches passed",
                      "after a seat change" if helpers else "with manual controls")
        finally:
            runtime.close()
