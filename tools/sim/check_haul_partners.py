#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Manual 4-1. Replace a pusher and follow the actual crews all the way home."""
import tempfile
from pathlib import Path

from check_factory import (GenericHostRuntime, PROJECT, LEFT, RIGHT, JUMP, LOAD, SWAP,
                           HAUL, ROOF, MARK, MANUAL, advance, start)


def relief(host, n, seat):
    # The last worker is initially out of reach. Let the brake expire.
    count = n//2 + 1
    start(host, n, MANUAL)
    keys = [RIGHT]*count + [0]*(n-count)
    top = advance(host, 45, *keys)["factory"]
    assert top["net"] == top["required"] == count and top["speed_pct"] == 100
    keys[seat] = 0
    back = advance(host, 40, *keys)["factory"]
    assert back["net"] == count-1 and back["speed_pct"] == -20 and back["box"] < top["box"]

    # Only the replacement joins. The released worker stays in the row
    # without contributing a unit of force, even while crossing the crest.
    keys[count] = RIGHT
    mask = sum(1 << i for i, k in enumerate(keys) if k)
    joined = None
    for t in range(1, 171):
        s = advance(host, 1, *keys)
        f = s["factory"]
        assert not s["retry"] and not f["practice"]
        assert all(16 <= p["x"]-s["camera"] <= 464 for p in s["players"])
        if joined is None and f["net"] == count:
            joined = t
        if joined:
            assert f["pushers"] == mask and f["net"] == count
            if t > joined and n <= 4:
                assert f["speed_pct"] == 100
    assert joined and joined < 45 and f["required"] == n//2
    if n == 4 and seat == 1:
        print(f"4P replacement joined on step {joined}, box {back['box']} -> {f['box']} after 170 steps")
    if n > 4:
        # The last player is still at spawn. Keep the same grips while
        # the camera is pinned, then resume when this worker follows.
        assert f["speed_pct"] == 0 and f["box"] < f["slot"]
        keys[-1] = RIGHT
    finish = advance(host, 320, *keys)["factory"]
    assert finish["box"] == finish["slot"]


def break_contact(host):
    start(host, 4, MANUAL)
    advance(host, 45, RIGHT, RIGHT, RIGHT, 0)
    advance(host, 40, RIGHT, 0, RIGHT, 0)
    s = advance(host, 70, RIGHT, 0, RIGHT, RIGHT)
    assert s["factory"]["pushers"] == 0b1101
    airborne = advance(host, 1, RIGHT, JUMP, RIGHT, RIGHT)
    assert airborne["players"][1]["vy"] < 0 and airborne["factory"]["pushers"] == 1
    assert airborne["factory"]["box"] == s["factory"]["box"]


def ride_home(host, n, blue):
    # A different returner changes who must operate the pedals.
    s = advance(host, 85, *([0]*n))
    f = s["factory"]
    assert f["phase"] == HAUL and f["right"] == blue and f["left"] == (1 << n)-1-blue
    buttons = [RIGHT if blue & (1 << i) else 0 for i in range(n)]
    s = advance(host, 65, *buttons)
    assert s["factory"]["buttons"].bit_count() == blue.bit_count()
    s = advance(host, 95, *buttons)
    assert s["factory"]["phase"] == ROOF
    for t in range(670):
        keys = [LEFT | (JUMP if t%48 < 30 and p["x"] >= 236 else 0) for p in s["players"]]
        s = advance(host, 1, *keys)
        assert not s["retry"]
        if s["phase"] == "won":
            break
    assert s["phase"] == "won" and s["ready"] == (1 << n)-1 and s["cleared"] & MARK


def choose_role(host, operator):
    # Make the decision on flat ground, with both workers still behind
    # the crate. Either can jump over it and become the lift operator.
    start(host, 2, MANUAL)
    both = advance(host, 340, RIGHT, RIGHT)["factory"]
    assert both["left"] == 3 and both["box"] == both["slot"]
    keys = [0, 0]
    keys[operator] = RIGHT | JUMP
    advance(host, 35, *keys)
    keys[operator] = RIGHT
    for _ in range(100):
        s = advance(host, 1, *keys)
        assert not s["retry"]
        if s["factory"]["phase"] == SWAP:
            break
    assert s["factory"]["phase"] == SWAP
    ride_home(host, 2, 1 << operator)


def exchange(host, n, returning):
    # One too many volunteers on the blue platform. In 2P both jump down.
    stay = n//2-1
    start(host, n, MANUAL)
    advance(host, 340, *([RIGHT]*n))
    s = advance(host, 35, *([0]*stay + [RIGHT | JUMP]*(n-stay)))
    blue = (1 << n)-(1 << stay)
    for t in range(180):
        keys = [0]*stay + [RIGHT | (JUMP if p["x"] < 880 and 6 < t%50 < 30 else 0)
                           for p in s["players"][stay:]]
        s = advance(host, 1, *keys)
        assert not s["retry"]
        if s["factory"]["right"] == blue:
            break
    s = advance(host, 60, *([0]*n))
    f = s["factory"]
    assert f["phase"] == LOAD and f["right"] == blue and blue.bit_count() == f["pads"]+1
    assert s["players"][returning]["floor"] == 5
    for t in range(150):
        keys = [0]*n
        if s["players"][returning]["x"] >= 810:
            keys[returning] = LEFT | (0 if t else JUMP)
        s = advance(host, 1, *keys)
        assert not s["retry"]
        if not t:
            assert s["players"][returning]["vy"] < -125
        if s["factory"]["phase"] == SWAP:
            break
    assert s["factory"]["phase"] == SWAP
    ride_home(host, n, blue ^ (1 << returning))


def main():
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for n in range(3, 7):
                for seat in range(n//2 + 1):
                    relief(host, n, seat)
            break_contact(host)
            print("4-1 all 12 pusher substitutions, camera release and broken contact OK")
            for operator in range(2):
                choose_role(host, operator)
            print("4-1 2P both splits on flat ground cleared")
            for n in (2, 6):
                for returning in range(n//2-1, n):
                    exchange(host, n, returning)
                print(f"4-1 {n}P each volunteer returned, others powered the haul, everyone cleared")
        finally:
            host.close()


if __name__ == "__main__":
    main()
