# SPDX-License-Identifier: Apache-2.0
"""Keep the same bridge crew and skiff through the drive and bell decisions."""

LEFT, RIGHT, JUMP = 1, 2, 4
GOLD, TEAL = 1, 2


def crew(t):
    team = t.s["meadow"]["team"]
    return ([i for i in range(t.n) if team & 1 << i],
            [i for i in range(t.n) if not team & 1 << i])


def jump(t, i):
    t.keys(i, JUMP)
    t.tick(9)
    t.keys(i, 0)
    t.tick(46)


def board(t):
    riders, workers = crew(t)
    m = t.s["meadow"]
    t.assert_ok(m["stage"] == 1 and len(riders) == t.n//2, "lost guards")
    # People keep their actual order from the bridge. Let the last
    # guard hop over the workers moving back from the bow.
    for w in workers:
        t.keys(w, LEFT)
    t.tick(65)
    last = riders[-1]
    t.keys(last, JUMP)
    t.tick(10)
    t.keys(last, RIGHT | JUMP)
    t.until(lambda: t.actors[last]["x"] >= 186-30*(len(riders)-1), "board")
    t.keys(last, 0)
    t.tick(40)
    for w in workers:
        t.keys(w, 0)
    t.tick(10)
    t.assert_ok(t.s["bases"] == m["team"] and not t.s["meadow"]["travel"], "bad boarding")


def midstream(t):
    board(t)
    riders, workers = crew(t)
    m = t.s["meadow"]
    pump, idle = (workers, riders) if m["rig"] == GOLD else (riders, workers)
    jump(t, idle[0])
    t.assert_ok(t.s["meadow"]["phase"] == 0, "unpowered end moved ferry")
    jump(t, pump[0])
    t.until(lambda: t.s["meadow"]["phase"] == 2, "first stroke", 65)
    jump(t, workers[0])
    t.assert_ok(t.s["meadow"]["travel"] == 84 and not t.s["meadow"]["hook"],
                "shore operated a bell")

def ferry(t, hook):
    midstream(t)
    riders, workers = crew(t)
    m = t.s["meadow"]
    if hook == GOLD:
        i = riders[-1]
        if t.actors[i]["x"] > 230:
            t.keys(i, LEFT)
            t.until(lambda: t.actors[i]["x"] <= 224, "reach left bell")
            t.stop(i)
    else:
        i = riders[0]
    jump(t, i)
    now = t.s["meadow"]
    t.assert_ok(now["stage"] == 2 and now["team"] == m["team"] and
                now["rig"] == m["rig"] and now["hook"] == hook, "lost bell or crew")


def route(hook):
    if hook == GOLD:
        import winch_route
        return winch_route
    import balance_route
    return balance_route


def finale(t, hook=None):
    if hook is None:
        hook = TEAL if t.n == 2 else GOLD
    ferry(t, hook)
    route(hook).finale(t)


def failed_return(t, hook):
    ferry(t, hook)
    route(hook).failures(t)


def check_choice(t):
    midstream(t)
    riders, _ = crew(t)
    t.tick(280)
    t.assert_ok(not t.s["meadow"]["hook"], "preview selected a route by itself")
    if len(riders) == 1:
        i = riders[0]
        t.keys(i, LEFT)
        t.until(lambda: t.actors[i]["x"] <= 248, "reach neutral zone")
        t.stop(i)
        jump(t, i)
        t.assert_ok(not t.s["meadow"]["hook"], "jump between bells picked a side")
        t.go(i)
    else:
        left, right = riders[-1], riders[0]
        if t.actors[left]["x"] > 230:
            t.keys(left, LEFT)
            t.until(lambda: t.actors[left]["x"] <= 224, "reach gold bell")
            t.stop(left)
        t.keys(left, JUMP)
        t.keys(right, JUMP)
        t.tick(22)
        t.assert_ok(t.s["meadow"]["timer"] and not t.s["meadow"]["hook"], "no tie")
        t.keys(left, 0)
        t.keys(right, 0)
        t.tick(45)
    t.assert_ok(t.s["meadow"]["phase"] == 2 and not t.s["meadow"]["timer"], "bells locked")
    jump(t, riders[0])
    t.assert_ok(t.s["meadow"]["stage"] == 2 and t.s["meadow"]["hook"] == TEAL, "cannot reselect")
