# SPDX-License-Identifier: Apache-2.0
"""Ring the two return bells using only normal player inputs."""

RIGHT, JUMP = 2, 4


def finale(t):
    t.assert_ok(t.s["meadow"]["stage"] == 1, "wall return did not start")
    rider = t.s["meadow"]["team"].bit_length()-1
    t.assert_ok(0 <= rider < t.n, "missing helper from the wall")
    helpers = sorted((i for i in range(t.n) if i != rider), key=lambda i: -t.actors[i]["x"])
    carrier = helpers[0]
    t.keys(rider, JUMP)
    t.tick(12)
    t.keys(rider, RIGHT | JUMP)
    t.tick(10)
    t.keys(rider, 0)
    t.tick(36)
    t.assert_ok(t.actors[rider]["support"] == carrier, "wall helper missed the shoulder")
    t.go(carrier)
    t.assert_ok(t.s["meadow"]["phase"] == 1 and not t.s["unlocked"], "low bell")
    for helper in helpers[1:]:
        t.go(helper)
    t.until(lambda: t.s["meadow"]["travel"] == 24, "green plate did not lower high bell", 30)
    t.assert_ok(t.s["plate"] == ((1 << t.n)-1) ^ (1 << rider) and not t.s["unlocked"],
                "wrong counterweight or passive high bell")
    t.keys(rider, JUMP)
    t.until(lambda: t.s["unlocked"], "mounted jump did not chime", 24)
    t.keys(rider, 0)
    t.tick(45)
    t.assert_ok(t.s["meadow"]["phase"] == 2, "gate opened before high bell")
    t.finish(helpers + [rider])
