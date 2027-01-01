# SPDX-License-Identifier: Apache-2.0
"""Drive the teal bell with public keys, including one controller at a time."""

LEFT, RIGHT, JUMP = 1, 2, 4
RETURN, BOARD, STERN, BOW, DOCK = range(5)
STROKE = 84
SHOULDER, BRIDGE = 2, 5
BRANCH = 20


def _move(t, direction):
    # The outside player makes room for the next one.
    order = sorted(range(t.n), key=lambda i: t.actors[i]["x"], reverse=direction == RIGHT)
    for i in order:
        t.go(i, direction)


def _pick_up(t):
    m = t.s["meadow"]
    t.assert_ok(m["stage"] == 2 and m["hook"] == 2 and m["phase"] == RETURN,
                "teal bell skipped the return")
    t.until(lambda: t.s["meadow"]["phase"] == BOARD, "no return to pier", 45)
    t.assert_ok(t.s["bases"] == m["team"], "skiff left a rider behind")
    _move(t, RIGHT)
    t.until(lambda: t.s["meadow"]["phase"] == STERN, "wings did not open", 55)
    t.assert_ok(t.s["bases"] == (1 << t.n)-1, "departed without everyone")


def _dock(t):
    t.until(lambda: t.s["phase"] == "won", "bow failed to dock")
    m = t.s["meadow"]
    t.assert_ok((m["phase"], m["travel"], m["timer"]) == (DOCK, 2*STROKE, 16),
                "skiff did not latch level")


def _at_branch(t):
    return t.s["meadow"]["fork"] and t.s["meadow"]["travel"] == STROKE


def _miss(t, seat, mid, note):
    t.keys(seat, RIGHT | JUMP)
    t.tick(60)
    t.stop(seat)
    player = t.actors[seat]
    t.assert_ok(_at_branch(t) and not t.s["retry"] and player["floor"] == BRIDGE
                and player["x"] <= mid-BRANCH, note)


def _send(t, carrier, rider, mid):
    # Jump behind the carrier. Moving forward on the way down makes this
    # a shoulder transfer even when another operator already tips the bow.
    t.go(rider)
    t.keys(rider, JUMP)
    t.tick(31)
    t.keys(rider, RIGHT | JUMP)
    t.until(lambda: t.actors[rider]["floor"] == SHOULDER, "could not board hat", 18)
    t.stop(rider)
    t.assert_ok(t.actors[rider]["support"] == carrier, "lost carrier on tilt")
    # Walk off the branch before moving to the next open place. Landing
    # directly on a waiting player would create a second tower on the bow.
    t.keys(rider, RIGHT | JUMP)
    t.until(lambda: t.actors[rider]["x"] >= mid+BRANCH, "could not jump from hat", 55)
    t.keys(rider, 0)
    t.until(lambda: t.actors[rider]["floor"] == BRIDGE, "missed bow", 52)
    t.assert_ok(not t.s["charge"], "crossing the branch gave a free landing impulse")
    t.go(rider)
    t.assert_ok(_at_branch(t) and t.s["far"] & (1 << rider), "branch went down early")


def _assist(t, helper, rest):
    t.keys(helper, JUMP)
    t.tick(10)
    t.keys(helper, 0)
    # Float the other passengers off the bow so the helper's impact,
    # not their combined static weight, gives the stern its extra lift.
    if rest:
        t.tick(15)
        for seat in rest:
            t.keys(seat, JUMP)
        t.tick(8)
        for seat in rest:
            t.keys(seat, 0)
    t.until(lambda: t.s["charge"] > 0, "landing did not lift stern", 60)
    t.tick(5)
    t.assert_ok(t.s["charge"] and t.actors[helper]["floor"] == BRIDGE
                and t.s["far"] == (1 << helper),
                "missed the impulse window")


def _run_up(t, base, mid):
    t.keys(base, LEFT)
    t.until(lambda: t.actors[base]["x"] <= mid-50, "no run-up on the stern")
    t.stop(base)
    t.tick(45)
    t.assert_ok(not t.s["charge"] and _at_branch(t), "load did not settle")


def _mistimed_jumps(t, base, helper, mid):
    # Reuse the same footprints as the winning jump. Changing just the
    # timing must distinguish the impulse from simple static support.
    _miss(t, base, mid, "static pressure alone cleared the assist route")
    _run_up(t, base, mid)
    t.keys(helper, JUMP)
    _miss(t, base, mid, "jumping together triggered the assist")
    t.stop(helper)
    _run_up(t, base, mid)
    _assist(t, helper, [])
    t.tick(32)
    t.assert_ok(not t.s["charge"], "landing impulse persisted")
    _miss(t, base, mid, "late jump retained the impulse")
    _run_up(t, base, mid)


def _transfer(t, boost, mistakes=False):
    order = sorted(range(t.n), key=lambda i: -t.actors[i]["x"])
    base, helper = order[0], order[-1]
    t.go(base)
    mid = t.s["meadow"]["mid"]
    if mistakes:
        _hold(t, RIGHT)
        t.tick(120)
        _hold(t, 0)
        t.assert_ok(_at_branch(t) and not t.s["far"], "walking bypassed branch")
        _miss(t, base, mid, "first crossing without a shoulder")
    for rider in order[1:]:
        _send(t, base, rider, mid)
    t.tick(45)
    if mistakes:
        _miss(t, base, mid, "jump against the branch cleared it")
        if t.n == 2:
            t.go(base, LEFT)
            t.tick(40)
            _miss(t, base, mid, "symmetric load cleared the branch")
    if boost and t.actors[helper]["x"] > mid+70:
        t.keys(helper, LEFT)
        t.until(lambda: t.actors[helper]["x"] <= mid+70, "assist position")
        t.stop(helper)
    _run_up(t, base, mid)
    if mistakes and t.n == 2:
        _mistimed_jumps(t, base, helper, mid)
    if boost:
        _assist(t, helper, order[1:-1])
    t.keys(base, RIGHT | JUMP)
    t.tick()
    t.assert_ok(t.s["meadow"]["boost"] == (1 << base if boost else 0),
                "wrong takeoff type")
    t.until(lambda: t.actors[base]["x"] >= mid+BRANCH, "last rider stranded", 65)
    t.stop(base)
    t.until(lambda: t.s["meadow"]["travel"] > STROKE, "branch never released", 75)


def finale(t, boost=False):
    _pick_up(t)
    _move(t, LEFT)
    t.until(lambda: t.s["meadow"]["phase"] == BOW, "bow failed to climb")
    _transfer(t, boost)
    _move(t, RIGHT)
    _dock(t)


def _hold(t, keys):
    for i in range(t.n):
        t.keys(i, keys)


def _tower(t):
    # One hat stays 23 px to the right of its carrier. At this spot their
    # average x would miss the target, but their shared footprint tips it.
    _hold(t, 0)
    a, b = sorted(range(t.n), key=lambda i: t.actors[i]["x"])
    t.keys(b, JUMP)
    t.tick(11)
    t.keys(b, LEFT | JUMP)
    t.tick(3)
    t.stop(b)
    t.until(lambda: t.actors[b]["floor"] == 2, "failed to stack on tilted deck")
    t.keys(a, LEFT)
    t.until(lambda: t.actors[a]["x"] <= 127, "could not move tower")
    t.stop(a)
    t.assert_ok(sum(p["x"] for p in t.actors) > 2*129, "tower test missed boundary")
    t.until(lambda: t.s["meadow"]["phase"] == BOW, "upper hat changed the footprint")
    t.go(b, RIGHT)
    t.until(lambda: t.actors[b]["floor"] == 5, "could not walk off tower")


def failures(t):
    _pick_up(t)
    _hold(t, RIGHT)
    t.tick(200)
    t.assert_ok(t.s["meadow"]["travel"] == 0, "right alone bypassed the log")
    for phase, stop in ((STERN, 0), (BOW, STROKE+1)):
        drive, wrong = (LEFT, RIGHT) if phase == STERN else (RIGHT, LEFT)
        _hold(t, drive)
        t.until(lambda: t.s["meadow"]["travel"] >= stop+15, "could not start rolling")
        _hold(t, wrong)
        t.tick(170)
        m = t.s["meadow"]
        t.assert_ok(m["phase"] == phase and m["travel"] == stop and not t.s["ready"],
                    "early transfer did not slip to the last catch")
        if t.n == 2 and phase == STERN:
            _tower(t)
        else:
            _hold(t, drive)
            t.until(lambda: t.s["meadow"]["phase"] == phase+1, "no local recovery")
        _hold(t, 0)
        if phase == STERN:
            t.tick(200)
            t.assert_ok(t.s["meadow"]["travel"] == STROKE, "centre catch timed out")
            _transfer(t, boost=t.n == 2, mistakes=True)
    _dock(t)
