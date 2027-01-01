#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""4-4 real keyboard masks. Exercise both crews and the return trip."""
import os
import tempfile
from pathlib import Path
from check_factory import GenericHostRuntime, PROJECT, LEFT, RIGHT, JUMP, SEAT, KEYS, advance

MANUAL, PRACTICE = 159, 160
MARK = 1 << 15


def control(s, i, t):
    f, p = s["factory"], s["players"][i]
    stage = f["stage"]
    x = p["x"]
    guard = bool(f["team"] & (1 << i))
    if stage == 0:
        return RIGHT
    if stage == 1:
        return RIGHT if x < 416 else 0
    if stage in (2, 3):
        if guard:
            return LEFT | (JUMP if 380 <= x <= 454 else 0)
        if f["travel"] == 226:
            return RIGHT
        return LEFT if stage == 2 and x > 462 else 0
    if stage == 4:
        if guard:
            return 0
        if p["floor"] == 2 or not p["floor"]:
            return LEFT if p["x"] > 595 else 0
        return RIGHT
    if stage == 5:
        if not guard:
            return RIGHT
        if f["done"] & (1 << i) or x >= 462:
            return 0
        return RIGHT | (JUMP if 268 <= x < 380 else 0)
    return RIGHT | (JUMP if ((642 <= x < 678 or 778 <= x < 813) and t % 48 < 32) else 0)


def play(host, n, active, manual=False, reaction=None, swap=False, wait_last=False):
    for code in (10+n, MANUAL if manual else PRACTICE, SEAT+active):
        host.action(code, True)
    s = host.metadata()
    assert s["level"] == 16 and s["active"] == active
    assert s["factory"]["practice"] != manual
    marks = s["cleared"]
    seen = set()
    directions = []
    jump_at = -100
    pickup_at = None
    last_alone = False
    for t in range(1900):
        f = s["factory"]
        if f["stage"] in (3, 4):
            assert f["waiting"] == f["team"] and f["waiting"].bit_count() == n//2, f
            if n == 2 and manual:
                assert f["waiting"] == (1 if swap else 2)
        elif f["stage"] == 5:
            if pickup_at is None:
                pickup_at = t
            assert not f["waiting"] & ~f["team"]
            if f["travel"]:
                assert not f["waiting"]
            if wait_last and t-pickup_at == 95:
                # Riders 4 and 5 are already aboard. Only number 6 should
                # remain on the fascia, even though all three had the brake.
                assert f["waiting"] == 32 and f["done"] == 24
                assert f["held"] == 7 and not f["travel"]
                last_alone = True
                if os.getenv("FREIGHT_CAPTURE"):
                    (Path(os.environ["FREIGHT_CAPTURE"])/"last-alone.png").write_bytes(host.frame())
        elif f["stage"] < 2 or f["stage"] == 6:
            assert not f["waiting"]
        # Neither the first arrival nor the empty car reaching the bottom
        # should end the chapter. The full group must reach the flag.
        if f["stage"] < 6:
            assert s["phase"] == "playing" and not s["ready"] and s["cleared"] == marks
        key = (f["stage"], f["travel"] // 90)
        if f["stage"] == 6:
            key = (6, s["players"][0]["x"]//120)
        if (key not in seen and os.environ.get("FREIGHT_CAPTURE") and n == 6 and
                active == 0 and not manual and reaction is None):
            path = Path(os.environ["FREIGHT_CAPTURE"])
            (path / f"stage{key[0]}-{key[1]}.png").write_bytes(host.frame())
        seen.add(key)
        for i in (range(n) if manual else [active]):
            mask = control(s, i, t)
            if swap and i == 1 and f["stage"] == 1 and f["travel"] < 105:
                # Jump over the other rider before the sorting floor.
                # The first passenger now operates the lower brake.
                mask = RIGHT | JUMP
            if wait_last and i == n-1 and f["stage"] == 5 and t-pickup_at < 100:
                mask = 0
            if reaction is not None and f["stage"] >= 2:
                directions.append(f["cue"] & (LEFT | RIGHT))
                mask = directions[-1-reaction] if len(directions) > reaction else 0
                if f["cue"] & JUMP and s["players"][i]["floor"] and t > jump_at+20:
                    jump_at = t+reaction
                if jump_at <= t < jump_at+3:
                    mask |= JUMP
            host.action(KEYS + i*8 + mask, True)
        host.step(False, False, False)
        s = host.metadata()
        if s["phase"] == "retry":
            raise AssertionError((n, active, t, s["wet"], s["factory"],
                                  [(p["x"],p["y"],p["keys"],p["floor"]) for p in s["players"]]))
        # Both stations and the lip of the exposed pit stay in view.
        if s["factory"]["stage"] in (2, 3, 4, 5):
            v = s["factory"]["camera_y"]
            assert 0 <= 464-v < 742-v < 480, (n, active, t, v)
        for i, p in enumerate(s["players"]):
            assert 18 <= p["x"]-s["camera"] <= 462, (n, active, t, p)
            assert 54 <= p["y"]-s["factory"]["camera_y"] <= 400, (n, active, t, p)
            for q in s["players"][:i]:
                assert abs(p["x"]-q["x"]) >= 30 or abs(p["y"]-q["y"]) >= 51, (n, active, t, p, q)
        if s["phase"] == "won":
            break
    assert s["phase"] == "won", (n, active, manual, s)
    assert s["ready"] == (1 << n)-1 and s["cleared"] == (marks | MARK if manual else marks)
    assert {stage for stage, _ in seen} == set(range(7))
    assert not wait_last or last_alone
    after = advance(host, 90)
    assert after["phase"] == "won" and after["cleared"] == s["cleared"]
    return t


def safety(host, seat, event, delay, n=6):
    for code in (10+n, PRACTICE, SEAT+seat):
        host.action(code, True)
    s = host.metadata()
    fired = underweight = False
    wait = 0
    held_at = None
    for t in range(2550):
        f = s["factory"]
        key = control(s, seat, t)
        if not fired and f["stage"] == event:
            if event in (0, 2) or (event == 1 and f["travel"] >= 42) or (
                event in (3, 4, 5) and 94 <= f["travel"] < 160
            ):
                fired = True
                wait = delay
                held_at = f["travel"]
                host.action(3, True)
                freeze = host.metadata()
                for _ in range(10):
                    host.step(False, False, False)
                assert host.metadata()["factory"] == freeze["factory"]
                host.action(3, True)
        if wait:
            key = {0: 0, 1: RIGHT | JUMP, 2: 0, 3: JUMP, 4: JUMP, 5: JUMP}[event]
            wait -= 1
            if not wait:
                if not event:
                    assert f["x"] == 252, "helpers started without the player"
                if event == 2:
                    assert f["stage"] == 2, "a missing seat got a free ride"
                if event == 4:
                    assert f["travel"] > held_at, "empty car moved without power"
        host.action(KEYS + seat*8 + key, True)
        host.step(False, False, False)
        s = host.metadata()
        assert s["phase"] != "retry", (seat, event, t, s)
        current = s["factory"]
        if fired and event in (3, 5) and current["stage"] == event:
            assert not current["flags"] & 1, "a passenger opened the floor"
            if not current["done"] & (1 << seat) and not underweight:
                assert current["held"].bit_count() == (n//2 if event == 3 else n-n//2)
                assert not current["waiting"] & (1 << seat)
                underweight = True
                if n == 6 and os.getenv("FREIGHT_CAPTURE"):
                    (Path(os.environ["FREIGHT_CAPTURE"])/f"light-{event}.png").write_bytes(host.frame())
        if s["phase"] == "won":
            break
    if event in (3, 5):
        assert underweight, "the test passenger never left the car"
    if not (fired and s["phase"] == "won"):
        print("bad", seat, event, s["factory"], [(p["x"], p["y"], p["floor"], p["keys"]) for p in s["players"]])
        return False
    return True


def counterpush(host):
    """Jump over the counterweight, push it back, then hold a draw."""
    for code in (12, MANUAL, SEAT):
        host.action(code, True)
    advance(host, 85, RIGHT, RIGHT)
    advance(host, 32, RIGHT | JUMP, 0)
    start = advance(host, 25, RIGHT, 0)
    s = advance(host, 45, LEFT, 0)
    f = s["factory"]
    assert f["x"] < start["factory"]["x"] and f["speed"] == -1, s
    assert f["done"] == 1 and s["players"][0]["x"] > f["x"]
    draw = advance(host, 30, LEFT, RIGHT)["factory"]
    assert draw["held"] == 2 and draw["done"] == 1 and draw["speed"] == 0, draw
    assert advance(host, 10, LEFT, RIGHT)["factory"]["x"] == draw["x"]
    assert advance(host, 10, 0, RIGHT)["factory"]["x"] > draw["x"]


def mishap(host, seat, stage, travel, bad_key, victims, fold=False, manual=False, n=6):
    """No injection. Walk off a lift, miss a jump or drop other players."""
    for code in (10+n, MANUAL if manual else PRACTICE, SEAT+seat):
        host.action(code, True)
    start = s = host.metadata()
    fired = folded = False
    shots = os.getenv("FREIGHT_CAPTURE") if n == 6 else None
    for t in range(1750):
        f = s["factory"]
        fired |= f["stage"] == stage and f["travel"] >= travel
        if f["flags"] & 1 and not folded:
            folded = True
            assert not (f["held"] & (1 << seat))
            assert f["waiting"] == (f["team"] if stage == 3 else 0)
            if shots:
                (Path(shots) / f"fold-{stage}.png").write_bytes(host.frame())
        for i in (range(n) if manual else [seat]):
            key = bad_key if fired and i == seat else control(s, i, t)
            host.action(KEYS + i*8 + key, True)
        s = advance(host, 1)
        if s["phase"] != "playing":
            break
    assert fired and s["phase"] == "retry", (seat, stage, fired, s)
    assert s["wet"] & victims and folded == fold, (s["wet"], victims, folded)
    if fold:
        assert not (s["wet"] & (1 << seat)), "operator should have dropped a rider"
    if shots:
        (Path(shots) / f"death-{stage}.png").write_bytes(host.frame())
    assert s["retry"] == 48 and s["cleared"] == start["cleared"]
    assert advance(host, 47)["retry"] == 1
    reset = advance(host, 1)
    for field in ("level", "active", "count", "cleared", "phase", "factory", "ready", "wet"):
        assert reset[field] == start[field], (field, reset[field], start[field])
    for old, new in zip(start["players"], reset["players"]):
        assert (old["x"], old["y"], 0) == (new["x"], new["y"], new["keys"])


def main():
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            counterpush(host)
            mishap(host, 5, 1, 2, LEFT, 32)
            mishap(host, 5, 2, 0, LEFT, 32, manual=True)
            mishap(host, 0, 3, 112, RIGHT, 1)
            mishap(host, 3, 3, 100, JUMP, 7, fold=True)
            mishap(host, 2, 5, 100, JUMP, 56, fold=True)
            mishap(host, 5, 5, 0, RIGHT, 32)
            mishap(host, 5, 6, 0, LEFT, 32)
            print("Open edges, red gears, both clutch failures and team restarts OK")
            replays = [(0, 0, 100), (0, 1, 184), (5, 1, 184), (5, 2, 120), (0, 2, 120),
                       (0, 3, 50), (2, 4, 24), (4, 5, 52)]
            assert all([safety(host, *entry) for entry in replays])
            print("2P swapped jobs", play(host, 2, 1, manual=True, swap=True))
            print("6P last operator waits below", play(host, 6, 0, manual=True, wait_last=True))
            for n in range(2, 7):
                if n < 6:
                    assert safety(host, 0, 3, 50, n) and safety(host, n-1, 5, 52, n)
                    first = (1 << (n-n//2))-1
                    last = ((1 << n)-1) ^ first
                    mishap(host, n-1, 3, 100, JUMP, first, fold=True, n=n)
                    mishap(host, 0, 5, 100, JUMP, last, fold=True, n=n)
                seats = [play(host, n, i) for i in range(n)]
                for i in range(n):
                    play(host, n, i, reaction=12)
                print(n, seats, play(host, n, 0, manual=True))
            print("All seats passed with a three-tick jump and 200 ms input delay")
        finally:
            host.close()


if __name__ == "__main__":
    main()
