# SPDX-License-Identifier: Apache-2.0
"""Share one windmill lift, then catch a drifting teammate on a hat."""

LEFT, RIGHT, JUMP = 1, 2, 4
HILL = 4
SEEK, FLY, LOST, SEALED = range(4)


def _board(t, seats):
    for index, i in enumerate(seats):
        t.approach(i, 268 - 30*index)
        t.stop(i)
        t.assert_ok(t.s["bases"] & (1 << i), "missed the basket")


def _ride(t):
    send = t.n - t.n//2
    t.assert_ok(t.s["meadow"]["stage"] == 1, "windmill checkpoint")
    _board(t, range(send))
    t.tick(20)
    t.assert_ok(not t.s["meadow"]["travel"], "wind with no operator")
    for index, i in enumerate(range(send, t.n)):
        t.approach(i, 143 - 30*index)
        t.stop(i)
    t.until(lambda: t.s["meadow"]["travel"] == 124, "outbound lift")
    for i in range(send):
        t.leap(i, HILL)
        t.go(i)
    t.until(lambda: t.s["meadow"]["phase"] == 2, "brake did not return the lift")
    _board(t, range(send, t.n))
    t.tick(15)
    t.assert_ok(not t.s["meadow"]["travel"], "lift rose against the brake")
    i = send - 1
    t.keys(i, LEFT)
    t.until(lambda: t.actors[i]["x"] <= 362, "release the blue brake")
    t.stop(i)
    t.until(lambda: t.s["meadow"]["phase"] == 3, "return trip")
    t.go(i)


def roof(t):
    _ride(t)
    for i in range(t.n - t.n//2, t.n):
        t.keys(i, RIGHT | JUMP)
        t.tick(13)
        t.keys(i, RIGHT)
        t.until(lambda: t.s["meadow"]["stage"] == 2 or t.s["ready"] & (1 << i), "return landing")
        if t.s["meadow"]["stage"] == 2:
            # The local scene clears held masks. Let the network endpoint
            # see the release as well before this seat runs right again.
            t.keys(i, 0)
            break
        t.go(i)
    t.assert_ok(t.s["meadow"]["stage"] == 2 and t.s["meadow"]["phase"] == SEEK,
                "basket did not reach the wind")


def _stack(t, rider, base, direction=RIGHT):
    t.keys(rider, JUMP)
    t.tick(12)
    t.keys(rider, direction)
    t.tick(10)
    t.stop(rider)
    t.until(lambda: t.actors[rider]["support"] == base, "no launch shoulder")


def _take(t, rider):
    t.keys(rider, JUMP)
    t.until(lambda: t.s["meadow"]["phase"] == FLY, "letter unreachable", 25)
    t.keys(rider, 0)
    t.assert_ok(t.s["meadow"]["carrier"] == rider+1 and not t.s["unlocked"], "premature stamp")


def _catch(t, catcher):
    target = t.s["meadow"]["target"]
    sign = 1 if target > t.actors[catcher]["x"] else -1
    t.keys(catcher, RIGHT if sign == 1 else LEFT)
    t.until(lambda: (target - t.actors[catcher]["x"])*sign <= 5 or
            t.s["meadow"]["phase"] == SEALED, "missed the drift")
    t.stop(catcher)
    t.until(lambda: t.s["meadow"]["phase"] == SEALED, "missed the catch", 92)
    t.assert_ok(t.s["unlocked"] and not t.s["meadow"]["carrier"], "seal missing")


def finale(t):
    roof(t)
    _stack(t, 1, 0)
    _take(t, 1)
    t.tick(26)  # Release the jumping seat, then follow the visible landing cue.
    _catch(t, 0)
    t.assert_ok(t.actors[1]["support"] == 0, "wrong catcher")
    for i in [5, 3, 0, 2, 4]:
        if i < t.n and t.s["phase"] != "won":
            t.go(i)
    t.assert_ok(t.s["phase"] == "won" and t.s["cleared"] & 8, "mill mark")


def check_wind(host, run, mill):
    """Use the normal bridge and lift each time. No checkpoint injection."""
    def start(count):
        party = run(host, count, 4)
        mill(party)
        roof(party)
        return party

    # A solo jump misses. Launch off a shoulder but leave that player
    # behind. The team stays put and can retry in the opposite gust.
    t = start(2)
    t.keys(0, JUMP)
    t.tick(55)
    t.keys(0, 0)
    t.assert_ok(t.s["meadow"]["phase"] == SEEK, "solo jump caught the letter")
    _stack(t, 1, 0)
    _take(t, 1)
    t.until(lambda: t.s["meadow"]["phase"] == LOST, "no uncovered landing")
    t.assert_ok(not t.s["unlocked"] and t.s["meadow"]["stage"] == 2, "miss reset roof")
    t.go(1, LEFT)
    t.until(lambda: t.s["meadow"]["phase"] == SEEK, "letter did not return")
    _stack(t, 1, 0, LEFT)
    t.until(lambda: 130 <= t.s["meadow"]["timer"] < 180, "left gust", 245)
    _take(t, 1)
    target = t.s["meadow"]["target"]
    t.keys(1, RIGHT)
    t.tick(36)
    t.keys(1, 0)
    t.assert_ok(t.s["meadow"]["target"] > target+8, "steering did not shift the cue")
    _catch(t, 0)
    t.keys(1, JUMP)
    t.tick(16)
    t.keys(1, 0)
    t.tick(72)
    t.assert_ok(t.s["meadow"]["phase"] == SEALED and t.s["unlocked"], "stamp reopened")
    t.go(0)
    t.assert_ok(t.s["phase"] == "won", "failed after recovery")

    # Launch immediately before a turn. The catcher is already reacting
    # to the sleeve and should not have to reverse between jump and pickup.
    for turn in (117, 237):
        t = start(2)
        _stack(t, 1, 0)
        t.until(lambda: t.s["meadow"]["timer"] == turn, "gust boundary", 245)
        wind = t.s["meadow"]["wind"]
        _take(t, 1)
        t.assert_ok(t.s["meadow"]["wind"] == wind, "gust switched after takeoff")
        _catch(t, 0)

    # An immediate vertical jump used to brush the airborne rider and
    # bypass the gust entirely. Two stationary taps must never seal it.
    t = start(2)
    _stack(t, 1, 0)
    _take(t, 1)
    t.keys(0, JUMP)
    t.tick(34)
    t.keys(0, 0)
    t.until(lambda: t.s["meadow"]["phase"] == LOST, "midair touch bypassed drift")
    t.assert_ok(not t.s["unlocked"] and t.actors[1]["x"] > 320, "wind stopped on contact")

    # Meet the same rider near the projected landing instead. The hat
    # touches in midair, then both land solidly before the stamp appears.
    t = start(2)
    _stack(t, 1, 0)
    _take(t, 1)
    t.tick(16)
    t.keys(0, RIGHT)
    t.tick(34)
    t.keys(0, JUMP)
    t.tick(9)
    base, rider = t.actors
    t.assert_ok(base["y"]-rider["y"] == 51 and base["floor"] == 0 and
                rider["floor"] == 0 and not t.s["unlocked"], "unstable catch")
    t.keys(0, 0)
    t.until(lambda: t.s["phase"] == "won", "jumping catch failed", 48)
    t.assert_ok(t.actors[0]["floor"] == HILL and t.actors[1]["support"] == 0,
                "jumping catch never settled")

    # The original base stays still. A neighbour runs in late from the side.
    t = start(3)
    _stack(t, 1, 0)
    t.until(lambda: t.s["meadow"]["timer"] == 130, "late catch gust")
    _take(t, 1)
    t.tick(40)
    _catch(t, 2)
    t.assert_ok(t.actors[1]["support"] == 2 and t.actors[0]["x"] == 240, "wrong rescuer")
    t.go(0)
    t.go(2)
    t.assert_ok(t.s["phase"] == "won", "rescuer could not take the letter home")

    # Build a three-hat tower outside the capture zone, carry it under the
    # envelope and watch one complete wind cycle before jumping.
    t = start(3)

    def walk(i, direction, ticks):
        t.keys(i, direction)
        t.tick(ticks)
        t.stop(i)

    _stack(t, 1, 0)
    walk(1, RIGHT, 6)
    walk(0, LEFT, 31)
    t.go(2)
    _stack(t, 2, 0)
    _stack(t, 2, 1)
    walk(0, RIGHT, 25)
    t.tick(250)
    t.assert_ok(t.s["meadow"]["phase"] == SEEK and not t.s["unlocked"] and
                t.actors[2]["support"] == 1 and t.actors[1]["support"] == 0,
                "parked tower intercepted the letter")
    _take(t, 2)
    t.tick(18)
    _catch(t, 0)
    t.assert_ok(t.actors[2]["support"] == 1 and t.s["phase"] == "won", "tower rescue")
    print("Mill OK: solo, parked tower and early jump denied, steering, late relief, jump and tower catches")
