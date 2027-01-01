#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""4-1 through the public native Host inputs. No game state injection."""
import os
import tempfile
from pathlib import Path

from duo import GenericHostRuntime, PROJECT

LEFT, RIGHT, JUMP = 1, 2, 4
MANUAL, PRACTICE, SEAT, KEYS = 153, 154, 20, 32
LOAD, SWAP, HAUL, ROOF = range(4)
MARK = 1 << 12
BRAKE = 18  # 0.3 s at the native 60 Hz


def start(host, n, mode, seat=0):
    for code in (10+n, mode, SEAT+seat):
        host.action(code, True)
    state = host.metadata()
    assert state["level"] == 13 and state["active"] == seat
    assert state["factory"]["practice"] == (mode == PRACTICE)
    return state


def advance(host, ticks, *keys):
    for i, mask in enumerate(keys):
        host.action(KEYS + 8*i + mask, True)
    for _ in range(ticks):
        host.step(False, False, False)
    return host.metadata()


def force(host, n):
    """The last foot must leave the ramp before the extra pusher can go."""
    flat, uphill = n//2, n//2+1

    def drive(ticks, workers):
        return advance(host, ticks, *([RIGHT]*workers + [0]*(n-workers)))["factory"]

    s = start(host, n, MANUAL)
    f = drive(35, uphill-1)
    assert f["box"] == s["factory"]["box"] and f["required"] == uphill
    assert f["slip_ticks"] == f["speed_pct"] == 0
    assert f["pushers"].bit_count() == uphill-1
    f = drive(50, uphill)
    assert 300 < f["box"] < 400 and f["pushers"].bit_count() == uphill
    # Lifting a foot breaks the effort on that very tick, before the jump.
    jumping = [RIGHT]*(uphill-1) + [RIGHT | JUMP] + [0]*(n-uphill)
    off = advance(host, 1, *jumping)["factory"]
    assert off["box"] == f["box"] and off["pushers"].bit_count() == uphill-1
    assert drive(BRAKE-1, uphill-1)["box"] == f["box"]
    slipping = drive(40, uphill-1)
    assert slipping["box"] < f["box"] and slipping["speed_pct"] == -20

    start(host, n, MANUAL)
    # Everyone follows far enough for the shared camera to clear the crest.
    boosted = drive(40, n)
    assert boosted["pushers"].bit_count() == n
    assert boosted["speed_pct"] == 100 + min(2, n-uphill)*10
    f = drive(55, uphill)
    for _ in range(150):
        if f["box"] >= 533:
            break
        f = drive(1, uphill)
    assert 533 <= f["box"] < 535 and f["required"] == uphill
    assert drive(BRAKE, flat)["box"] == f["box"]
    assert drive(12, flat)["box"] < f["box"]
    f = drive(8, uphill)
    assert f["box"] >= 535 and f["required"] == flat
    rest = drive(90, flat-1)
    assert rest["box"] == f["box"] and rest["slip_ticks"] == rest["speed_pct"] == 0
    assert drive(24, flat)["box"] > f["box"]

    # The default role must remain necessary on both parts of the route.
    start(host, n, PRACTICE)
    for target, required in ((390, uphill), (660, flat)):
        for _ in range(160):
            f = advance(host, 1, RIGHT)["factory"]
            if f["box"] >= target:
                break
        assert f["box"] >= target and f["pushers"].bit_count() == required
        off = advance(host, BRAKE, 0)["factory"]
        assert off["box"] == f["box"] and off["pushers"].bit_count() == required-1
        off = advance(host, 60)["factory"]
        if required == uphill:
            assert off["box"] < f["box"] and off["speed_pct"] == -20
            resume = advance(host, 1, RIGHT)["factory"]
            assert resume["box"] > off["box"] and not resume["slip_ticks"]
        else:
            assert off["box"] == f["box"] and not off["slip_ticks"]


def rollback(host):
    """Verify the speed curve, the brake and physical retreat of the line."""
    for workers, speed in ((4, 100), (5, 110), (6, 120)):
        start(host, 6, MANUAL)
        for _ in range(90):
            s = advance(host, 1, *([RIGHT]*workers + [0]*(6-workers)))
            f = s["factory"]
            assert f["speed_pct"] == speed and f["pushers"].bit_count() == workers, f
        assert f["box"] == 252 + 90*2*speed//100

    for workers in range(4):
        origin = start(host, 6, MANUAL)["factory"]["box"]
        top = advance(host, 95, *([RIGHT]*6))
        keys = [RIGHT]*workers + [0]*(6-workers)
        hold = advance(host, BRAKE, *keys)["factory"]
        assert hold["box"] == top["factory"]["box"] and not hold["speed_pct"]
        assert hold["slip_ticks"] == BRAKE and hold["pushers"].bit_count() == workers
        assert advance(host, 1)["factory"]["speed_pct"] == -2
        speed = -20*(4-workers)
        sliding = advance(host, 39)
        assert sliding["factory"]["speed_pct"] == speed
        later = advance(host, 30)
        assert later["factory"]["box"]-sliding["factory"]["box"] == 30*2*speed//100
        assert later["camera"] < top["camera"]
        for i, p in enumerate(later["players"]):
            assert p["x"] < top["players"][i]["x"] and p["floor"] == 1
            if i:
                assert later["players"][i-1]["x"] - p["x"] == 30
        if workers == 0:
            paused = host.metadata()
            host.action(3, True)
            frozen = advance(host, 60)
            assert frozen["factory"] == paused["factory"] and frozen["players"] == paused["players"]
            host.action(3, True)
            # A partial recovery must slow the box without granting another grace period.
            weak = advance(host, 1, RIGHT, RIGHT, RIGHT)["factory"]
            assert weak["speed_pct"] == -20 and weak["slip_ticks"] == BRAKE
        back = advance(host, 1, RIGHT, RIGHT, RIGHT, RIGHT)["factory"]
        assert back["box"] > later["factory"]["box"] and not back["slip_ticks"]
        assert back["speed_pct"] == 100
        # Roll all the way down. The stop leaves room to push again.
        bottom = advance(host, 220, *([0]*6))
        assert bottom["factory"]["box"] == origin and not bottom["factory"]["slip_ticks"]
        assert bottom["factory"]["speed_pct"] == bottom["camera"] == 0
        assert advance(host, 1, *([RIGHT]*6))["factory"]["box"] > origin

    # Seat 4 jumps on seat 3 while the load starts rolling back.
    start(host, 6, MANUAL)
    advance(host, 95, *([RIGHT]*6))
    advance(host, 10, 0, 0, 0, RIGHT | JUMP, 0, 0)
    advance(host, 19, 0, 0, 0, JUMP)
    s = advance(host, 18, 0, 0, 0, 0)
    gap = s["players"][2]["x"]-s["players"][3]["x"]
    for _ in range(140):
        s = advance(host, 1)
        base, rider = s["players"][2:4]
        assert rider["support"] == 2 and base["y"]-rider["y"] == 51
        assert base["x"]-rider["x"] == gap
    assert s["factory"]["box"] == origin


def counterpush(host):
    """Cross the load using real inputs, then brace against its front."""
    # Turn early at the lower corner, mid-slope, at the crest, on the
    # landing and on the orange deck. No body may cross a moving wall.
    for approach, jump in ((33, 36), (62, 57), (110, 57), (170, 54), (225, 63)):
        start(host, 6, PRACTICE)
        advance(host, 40)
        advance(host, approach, RIGHT)
        advance(host, 32, RIGHT | JUMP)
        advance(host, jump-32, RIGHT)
        uphill = approach < 170
        for _ in range(66):
            s = advance(host, 1, LEFT)
            p, f = s["players"][0], s["factory"]
            if p["floor"] in (1, 6):
                assert p["x"]-f["box"] >= (34 if uphill else 42), (approach, s)
            else:
                assert not f["opposing"]
        assert f["opposing"] == 1 and f["pushers"] == (30 if uphill else 14)
        assert (f["net"], f["required"]) == ((3, 4) if uphill else (2, 3))
        assert f["speed_pct"] == (-20 if uphill else 0)
        if not uphill:
            assert p["floor"] == (1 if approach == 170 else 6)
            assert p["x"]-f["box"] == 42
            assert advance(host, 45)["factory"]["box"] == f["box"]
        if approach == 62:
            if os.environ.get("FACTORY_CAPTURE"):
                (Path(os.environ["FACTORY_CAPTURE"]) / "slope.png").write_bytes(host.frame())
            off = advance(host, 1, LEFT | JUMP)["factory"]
            assert not off["opposing"] and off["speed_pct"] == 100
            advance(host, 31, LEFT | JUMP)
            back = advance(host, 31, LEFT)
            assert back["players"][0]["x"] < back["factory"]["box"]-30
            continue
        # Let go. The same box now pushes the idle player along.
        free = advance(host, 1, 0)["factory"]
        assert not free["opposing"] and free["box"] > f["box"]
        for _ in range(25):
            s = advance(host, 1)
            assert s["players"][0]["x"]-s["factory"]["box"] >= (34 if uphill else 42)
        if approach == 225:
            advance(host, 20)
            locked = advance(host, 30, LEFT)["factory"]
            assert locked["box"] == locked["slot"] and not locked["opposing"]

    # Five against one still clears the crest. The opposing worker is
    # carried by the advancing face despite holding Left the whole time.
    start(host, 6, MANUAL)
    advance(host, 72, *([RIGHT]*6))
    advance(host, 32, RIGHT | JUMP, *([0]*5))
    advance(host, 26, RIGHT)
    advance(host, 2, *([RIGHT]*6))
    s = advance(host, 30, LEFT)
    for _ in range(70):
        before = s["factory"]["box"]
        s = advance(host, 1)
        f = s["factory"]
        assert f["pushers"] == 62 and f["opposing"] == 1 and f["net"] == 4
        assert f["box"] == before+2 and s["players"][0]["x"] >= f["box"]+34
    assert f["required"] == 3 and s["players"][0]["x"] == f["box"]+42

    # Two human seats can actually drive backwards. Equal effort cancels
    # on the landing, and the rear player can push the idle front player.
    start(host, 2, MANUAL)
    advance(host, 170, RIGHT, RIGHT)
    advance(host, 32, RIGHT | JUMP, 0)
    crossed = advance(host, 25, RIGHT, 0)["factory"]
    reverse = advance(host, 45, LEFT, 0)["factory"]
    assert reverse["box"] < crossed["box"] and reverse["net"] == -1
    assert reverse["speed_pct"] == -100 and not reverse["slip_ticks"]
    tied = advance(host, 30, LEFT, RIGHT)["factory"]
    assert tied["net"] == tied["speed_pct"] == 0 and tied["box"] == reverse["box"]
    release = advance(host, 30, 0, RIGHT)
    assert release["factory"]["box"] == tied["box"]+60
    assert release["players"][0]["x"] == release["factory"]["box"]+42
    bottom = advance(host, 260, LEFT, 0)
    assert bottom["factory"]["box"] == 252 and not bottom["factory"]["speed_pct"]
    assert bottom["players"][1]["x"] == 252-42


def practice(host, n, seat, early=False):
    s = start(host, n, PRACTICE, seat)
    origin = s["factory"]["box"]
    s = advance(host, 120)
    assert s["factory"]["box"] == origin and not s["camera"], "bots started without the player"
    stages = set()
    min_y, max_x = 480, 0
    slipped = False
    for t in range(1650):
        f, p = s["factory"], s["players"][seat]
        stages.add(f["phase"])
        if f["phase"] == LOAD:
            if early:
                # The loader jumps into the shaft. A helper must take their old place.
                keys = RIGHT | (JUMP if 282 <= t <= 320 else 0)
            elif f["box"] < f["slot"]:
                if n == 6 and not slipped and f["box"] >= 420:
                    assert f["pushers"] & (1 << seat)
                    assert f["speed_pct"] == 100 + max(0, seat-3)*10
                    host.action(KEYS + seat*8, True)
                    coast = advance(host, 120)["factory"]
                    assert coast["speed_pct"] == -20 and coast["pushers"].bit_count() == 3
                    assert coast["box"] < f["box"] and not coast["pushers"] & (1 << seat)
                    slipped = True
                keys = RIGHT
            elif seat < n//2 or p["x"] >= 1036:
                keys = 0
            else:
                keys = RIGHT | (JUMP if p["x"] < f["slot"] and t % 38 < 32 else 0)
            min_y = min(min_y, f["camera_y"])
        elif f["phase"] == SWAP:
            keys = 0
            assert f["camera_y"] >= 470
        elif f["phase"] == HAUL:
            keys = RIGHT if early or seat >= n//2 else 0
        else:
            keys = LEFT | (JUMP if t % 48 < 30 else 0)
        host.action(KEYS + seat*8 + keys, True)
        s = advance(host, 1)
        max_x = max(max_x, s["camera"])
        assert not s["retry"], (n, seat, t, s)
        assert s["active"] == seat and s["cleared"] & MARK == 0
        for i, q in enumerate(s["players"]):
            assert 16 <= q["x"]-s["camera"] <= 464, (n, seat, t, s)
            assert 54 <= q["y"]-s["factory"]["camera_y"] <= 400, (n, seat, t, s)
            for other in s["players"][:i]:
                assert abs(q["x"]-other["x"]) >= 30 or abs(q["y"]-other["y"]) >= 51, (n, seat, t, s)
        if s["phase"] == "won":
            break
    assert s["phase"] == "won" and s["ready"] == (1 << n)-1, (n, seat, s)
    assert early or n != 6 or slipped
    assert stages == {LOAD, SWAP, HAUL, ROOF}
    assert min_y < 400 and max_x == 704 and s["camera"] < 100 and s["factory"]["camera_y"] == 0
    return s["state_hash"]


def box_top(host, n, duration):
    """Crossing the crate centre by a few pixels must not recall a helper."""
    start(host, n, PRACTICE)
    s = advance(host, 358, RIGHT)
    assert s['factory']['box'] == s['factory']['slot']
    advance(host, duration, RIGHT | JUMP)
    s = advance(host, 540-358-duration, 0)
    assert not s['retry'] and s['tick'] == 540, (n, duration, s)
    assert s['players'][0]['floor'] == 3 and s['players'][0]['y'] == 612, (n, duration, s)
    assert s['factory']['right'].bit_count() == n-n//2, (n, duration, s)
    # Step back to the orange car and allow the crew to finish the exchange.
    for t in range(300):
        s = advance(host, 1, LEFT if s['players'][0]['x'] >= 828 else 0)
        assert not s['retry'], (n, duration, s)
        if s['factory']['phase'] == ROOF:
            break
    assert s['factory']['phase'] == ROOF, (n, duration, s)


def ramp(host):
    """Inspect the actual native frame and cross the inclined lid on foot."""
    def contact(s, offsets):
        raw, width, _ = host.snapshot_rgb565()
        pixels = memoryview(raw).cast("H")
        for dx in offsets:
            x = s["factory"]["box"] + dx
            y = 830 - min(228, max(0, x-280))*164//228
            idx = (y-s["factory"]["camera_y"])*width + x-s["camera"]
            # The dark base follows the bright belt across its width.
            assert pixels[idx-2*width] == 0x1147 and pixels[idx] == 0xff75, (x, y)

    s = start(host, 3, MANUAL)
    contact(s, (-15, 0, 15))
    for _ in range(180):
        s = advance(host, 1, RIGHT, RIGHT, 0)
        x = s["factory"]["box"]
        if x in (300, 350, 410):
            contact(s, (0, 9, 18, 27))
        if x == 410:
            break
    assert x == 410
    # Land low on the lid. Two other workers keep pushing across the crest.
    advance(host, 17, RIGHT | JUMP, 0, 0)
    advance(host, 14, JUMP, 0, 0)
    lower = advance(host, 18, 0, 0, 0)["players"][0]
    assert lower["floor"] == 3
    # The third player starts further back and first catches the sliding box.
    for _ in range(180):
        s = advance(host, 1, 0, RIGHT, RIGHT)
        p = s["players"][0]
        assert p["floor"] == 3 and p["support"] == -1
        if s["factory"]["box"] >= 540:
            break
    assert s["factory"]["box"] >= 540 and p["y"] == 666-54
    contact(s, (-15, 0, 15))

    # A full forward jump meets the tilted surface at the apex. The
    # horizontal part of the physics step must not tunnel through the lid.
    s = start(host, 2, MANUAL)
    for _ in range(180):
        s = advance(host, 1, RIGHT, RIGHT)
        if s["factory"]["box"] == 410:
            break
    upper = advance(host, 31, RIGHT | JUMP, 0)["players"][0]
    assert upper["floor"] == 3 and upper["y"] < lower["y"]-15
    assert advance(host, 30, RIGHT, 0)["players"][0]["x"] > 460


def hazard(host, mode, seat):
    """Lose either car, observe the impact, and check a full team reset."""
    start(host, 2, mode, seat)
    if mode == MANUAL:
        advance(host, 340, RIGHT, RIGHT)
        advance(host, 35, 0, RIGHT | JUMP)
        advance(host, 46, 0, RIGHT)
        s = advance(host, 135, 0, 0)
    else:
        for t in range(700):
            s = host.metadata()
            f = s["factory"]
            if f["phase"] == HAUL:
                break
            key = 0
            if f["box"] < f["slot"]:
                key = RIGHT
            elif seat and f["phase"] == LOAD and s["players"][seat]["x"] < 1024:
                key = RIGHT | (JUMP if s["players"][seat]["x"] < f["slot"] and t % 38 < 32 else 0)
            host.action(KEYS + seat*8 + key, True)
            host.step(False, False, False)
    assert s["factory"]["phase"] == HAUL and not s["retry"], s
    capture = os.environ.get("FACTORY_CAPTURE")
    if capture:
        (Path(capture) / "shaft.png").write_bytes(host.frame())
    host.action(KEYS + seat*8 + (LEFT if seat else RIGHT), True)
    falling = False
    for _ in range(95):
        s = advance(host, 1)
        p = s["players"][seat]
        if s["retry"]:
            break
        if p["y"] > 830:
            assert p["floor"] == 0 and p["vy"] > 0
            falling = True
    assert falling and s["phase"] == "retry" and s["wet"] == 1 << seat, s
    assert 866 <= p["y"] < 876 and not s["cleared"] & MARK
    if capture:
        (Path(capture) / f"lava-{seat}.png").write_bytes(host.frame())
    host.action(KEYS + seat*8 + RIGHT + JUMP, True)
    frozen = advance(host, s["retry"]-1)
    assert frozen["retry"] == 1 and frozen["players"] == s["players"]
    fresh = advance(host, 1)
    assert fresh["level"] == 13 and fresh["active"] == seat and fresh["count"] == 2
    assert fresh["phase"] == "playing" and fresh["tick"] == fresh["wet"] == fresh["retry"] == 0
    assert fresh["factory"]["practice"] == (mode == PRACTICE)
    assert fresh["factory"]["phase"] == LOAD and fresh["factory"]["box"] == 252
    assert not any(p["keys"] for p in fresh["players"])
    assert advance(host, 25)["factory"]["box"] == 252


def overload(host, n, seat=None):
    """Put one extra worker in the shaft and spring back without resetting."""
    start(host, n, MANUAL)
    waiting = n//2-1
    advance(host, 340, *([RIGHT]*n))
    advance(host, 35, *([0]*waiting + [RIGHT | JUMP]*(n-waiting)))
    if n == 2:
        # Exact simultaneous drop from the audit, t=510.
        s = advance(host, 135, RIGHT, RIGHT)
    else:
        s = host.metadata()
        for t in range(180):
            keys = [0]*waiting + [RIGHT | (JUMP if p["x"] < 880 and 6 < t%50 < 30 else 0)
                                  for p in s["players"][waiting:]]
            s = advance(host, 1, *keys)
            assert not s["retry"]
            if s["factory"]["right"].bit_count() == n-waiting:
                break
    f = s["factory"]
    assert f["phase"] == LOAD and f["right"].bit_count() == f["pads"]+1, s
    if seat is None:
        seat = min(range(waiting, n), key=lambda i: s["players"][i]["x"])
    if os.getenv("FACTORY_CAPTURE") and n == 2:
        (Path(os.environ["FACTORY_CAPTURE"]) / "overload.png").write_bytes(host.frame())
    for t in range(150):
        keys = [0]*n
        if s["players"][seat]["x"] >= 810:
            keys[seat] = LEFT | (JUMP if not t else 0)
        s = advance(host, 1, *keys)
        assert not s["retry"] and s["tick"] > 340, s
        if not t:
            assert s["players"][seat]["vy"] < -125
        if s["factory"]["phase"] == SWAP:
            break
    f = s["factory"]
    assert f["phase"] == SWAP and f["left"] & (1 << seat), s
    assert f["right"].bit_count() == f["pads"]


def practice_return(host, n):
    """Leave room to dismount a tower before using the return spring."""
    start(host, n, PRACTICE)
    advance(host, 358, RIGHT)
    advance(host, 35, RIGHT | JUMP)
    s = advance(host, 147, RIGHT)
    assert s["tick"] == 540 and s["factory"]["right"].bit_count() > s["factory"]["pads"]
    used = False
    for _ in range(400):
        p = s["players"][0]
        if used:
            key = LEFT if p["x"] >= 810 and s["factory"]["phase"] == LOAD else 0
        elif p["x"] <= 973 and p["floor"] == 5:
            key, used = LEFT | JUMP, True
        else:
            key = LEFT if p["x"] > 973 else 0
        s = advance(host, 1, key)
        assert not s["retry"], s
        if s["factory"]["phase"] == ROOF:
            break
    assert used and s["factory"]["phase"] == ROOF and s["factory"]["left"] & 1, s


def spring_limit(host):
    """A second tap cannot borrow the same overload, even in the same tick."""
    for together in (False, True):
        start(host, 2, MANUAL)
        advance(host, 340, RIGHT, RIGHT)
        advance(host, 35, RIGHT | JUMP, RIGHT | JUMP)
        advance(host, 135, RIGHT, RIGHT)
        s = advance(host, 1, LEFT | JUMP, LEFT | JUMP if together else 0)
        if not together:
            s = advance(host, 1, LEFT, LEFT | JUMP)
        a, b = s["players"]
        assert a["vy"] < -125 and b["vy"] == -120, s


def manual(host):
    s = start(host, 2, MANUAL)
    assert advance(host, 60, RIGHT, 0)["factory"]["box"] == s["factory"]["box"]
    f = advance(host, 340, RIGHT, RIGHT)["factory"]
    assert f["box"] == f["slot"] and f["left"] == 3 and not f["right"] and not f["drop"]
    advance(host, 35, 0, RIGHT | JUMP)
    advance(host, 46, 0, RIGHT)
    s = advance(host, 135, 0, 0)
    assert s["factory"]["phase"] == HAUL and [p["y"] for p in s["players"]] == [830, 666]
    s = advance(host, 70, 0, RIGHT)
    f, rider = s["factory"], s["players"][0]
    assert f["buttons"] == 1 and 0 < f["haul"] < f["rise"]
    assert rider["x"] > 828 and rider["y"] == f["car_y"] < 830
    host.action(3, True)
    paused = host.metadata()
    # The Host still counts frames while the native game is paused.
    after = advance(host, 25)
    assert after["phase"] == "paused" and after["frames"] == paused["frames"] + 25
    assert all(after[k] == paused[k] for k in ("tick", "state_hash", "players", "camera", "factory"))
    host.action(3, True)
    off = advance(host, 32, 0, LEFT)["factory"]
    assert not off["buttons"] and off["haul"] < f["haul"]
    assert advance(host, 90, 0, 0)["factory"]["haul"] == 0
    assert advance(host, 160, 0, RIGHT)["factory"]["phase"] == ROOF
    for _ in range(10):
        advance(host, 32, LEFT | JUMP, LEFT | JUMP)
        s = advance(host, 29, LEFT, LEFT)
        if s["phase"] == "won":
            break
    assert s["phase"] == "won" and s["cleared"] & MARK
    host.action(85, True)
    nxt = host.metadata()
    assert nxt["level"] == 14 and nxt["count"] == 2 and not nxt["factory"]["practice"]
    assert nxt["cleared"] & MARK


def main():
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            ramp(host)
            print("Crate: native belt contact, forward jump and riding over the crest OK")
            rollback(host)
            print("Slope: all 7 force tiers, grace, braking, pause and stack rollback OK")
            counterpush(host)
            print("Both faces: corner landings, opposition, jump, shove, reverse and stops OK")
            for n in range(2, 7):
                for duration in (22, 23):
                    box_top(host, n, duration)
                force(host, n)
                first = practice(host, n, 0)
                for i in range(1, n):
                    practice(host, n, i)
                practice(host, n, 0, early=True)
                assert first == practice(host, n, 0)
                print(f"4-1 {n}P force, all seats, box-top recovery, role swap, camera, contacts and repeat OK")
            for mode in (PRACTICE, MANUAL):
                for seat in range(2):
                    hazard(host, mode, seat)
            print("Lava: fall from either side, team restart, mode and selection retained OK")
            for n in range(2, 7):
                overload(host, n)
                practice_return(host, n)
            overload(host, 2, seat=0)
            spring_limit(host)
            print("Blue car: overload return for 2-6P, both seats, single boost OK")
            manual(host)
            print("Manual: two pushers, pedal release, diagonal ride, pause and clear OK")
        finally:
            host.close()


if __name__ == "__main__":
    main()
