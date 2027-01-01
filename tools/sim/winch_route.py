# SPDX-License-Identifier: Apache-2.0
"""Gold bell from the actual midstream landing, using only seat keys."""
from relay_route import crew, LEFT, RIGHT, JUMP

LAND, REWIND, BOARD, HOOK, SLIDE, CATCH, HOME, EXIT = range(8)


def _phase(t):
    return t.s["meadow"]["phase"]


def _travel(t):
    return t.s["meadow"]["travel"]


def _wind(t, goal):
    operators, _ = crew(t)
    span = 168 // len(operators)
    while _travel(t) != goal:
        start = _travel(t)
        left = start > goal
        segment = (start - int(left)) // span
        stop = max(segment * span, goal) if left else min((segment+1) * span, goal)
        i = operators[segment]
        t.keys(i, LEFT if left else RIGHT)
        t.tick(abs(stop-start))
        t.keys(i, 0)
        t.assert_ok(_travel(t) == stop, "wrong winch segment")


def _load(t, mistakes=False):
    operators, riders = crew(t)
    t.until(lambda: _travel(t) == 168, "outbound boat")
    if mistakes:
        # A fall before reaching the crank must not change bell or crew.
        saved = t.s["meadow"]
        last = min(operators, key=lambda i: t.actors[i]["x"])
        t.keys(last, LEFT)
        t.until(lambda: t.s["retry"], "missed the water")
        t.until(lambda: not t.s["retry"], "never returned to gold route")
        t.assert_ok(all(t.s["meadow"][key] == saved[key] for key in ("team", "hook", "rig", "stage"))
                    and _phase(t) == LAND and _travel(t) == 84, "lost choice on splash")
        t.until(lambda: _travel(t) == 168, "outbound retry")
    for i in sorted(operators, key=lambda i: -t.actors[i]["x"]):
        t.go(i)
    t.assert_ok(_phase(t) == REWIND, "missing operator")
    if mistakes:
        t.keys(riders[0], RIGHT | JUMP)
        t.tick(55)
        t.keys(riders[0], 0)
        t.assert_ok(_travel(t) == 168 and _phase(t) == REWIND, "passenger moved rope")
        if len(operators) > 1:
            t.keys(operators[0], LEFT)
            t.tick(10)
            t.keys(operators[0], 0)
            t.assert_ok(_travel(t) == 168, "wrong end moved line")
    _wind(t, 0)
    t.assert_ok(_phase(t) == BOARD, "empty boat did not dock")
    for i in riders:
        t.go(i)
        t.assert_ok(t.actors[i]["x"] == 112, "walked over the gunwale")
        t.keys(i, RIGHT | JUMP)
        t.until(lambda: t.s["bases"] & (1 << i), "missed ferry")
        t.stop(i)
    t.assert_ok(_phase(t) == HOOK, "passengers not seated")


def _cross(t, mistakes=False):
    operators, riders = crew(t)
    if mistakes:
        _wind(t, 54)
        t.keys(operators[0], RIGHT)
        t.keys(riders[0], JUMP)
        t.tick(55)
        t.keys(riders[0], 0)
        t.keys(operators[0], 0)
        t.assert_ok(_travel(t) == 54 and _phase(t) == HOOK and not t.s["plate"],
                    "full speed bypassed jump mark")
    _wind(t, 36)
    for i in riders:
        t.keys(i, JUMP)
        t.until(lambda: t.s["plate"] & (1 << i), "missed ring")
        if i != riders[-1]:
            t.stop(i)
            t.assert_ok(_phase(t) == HOOK, "gate opened without everyone")
    t.until(lambda: _phase(t) == CATCH, "rail stalled")
    t.tick(32)
    t.assert_ok(t.s["plate"].bit_count() == len(riders) and not t.s["bases"],
                "held jump released a ring")
    t.keys(riders[-1], 0)
    if mistakes:
        _wind(t, 168)
        t.keys(riders[0], JUMP)
        t.tick(12)
        t.assert_ok(t.actors[riders[0]]["y"] > 262, "release never started")
        t.keys(riders[0], 0)
        t.tick(48)
        t.assert_ok(_phase(t) == CATCH and t.actors[riders[0]]["y"] == 262
                    and not t.s["bases"] and not t.s["retry"], "safety line lost a rider")
    _wind(t, 132)
    for i in reversed(riders):
        t.keys(i, JUMP)
        t.until(lambda: t.s["bases"] & (1 << i), "missed catch")
        t.stop(i)
    t.assert_ok(_phase(t) == HOME and not t.s["plate"], "riders still hanging")
    _wind(t, 168)
    t.assert_ok(_phase(t) == EXIT and t.s["phase"] != "won", "skipped disembarking")
    t.finish(riders)


def finale(t):
    _load(t)
    _cross(t)


def failures(t):
    _load(t, True)
    _cross(t, True)
