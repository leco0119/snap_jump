#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Black-box body tests for 1-2. Call check_contacts(host) to reuse a Host runtime."""

import random
import sys
import tempfile
from itertools import combinations
from pathlib import Path

PROJECT = next(p for p in Path(__file__).resolve().parents if (p / "game.sim.json").is_file())
PAUSE, COUNT, KEYS, STRIDE, ROOM = 3, 10, 32, 8, 82
LEFT, RIGHT, JUMP = 1, 2, 4
WIDTH, HEIGHT, GROUND = 30, 51, 1


class Contacts:
    def __init__(self, host, count):
        self.host = host
        host.action(ROOM, True)
        host.action(COUNT + count, True)
        self.state = host.metadata()
        self.p = self.state["players"]
        self.check(self.state["count"] == count and len(self.p) == count, "wrong team size")
        self.check(self.xs() == [20 + WIDTH * i for i in reversed(range(count))], "spawn")

    def check(self, ok, what):
        if not ok:
            s = self.state
            raise AssertionError(f'{what}: level {s["level"]}, tick {s["tick"]}, {self.p}')

    def xs(self):
        return [player["x"] for player in self.p]

    def keys(self, seat, mask):
        self.host.action(KEYS + STRIDE * seat + mask, True)

    def advance(self, ticks):
        for _ in range(ticks):
            self.host.step(False, False, False)
            self.state = self.host.metadata()
            self.p = self.state["players"]
            for i, j in combinations(range(len(self.p)), 2):
                a, b = self.p[i], self.p[j]
                self.check(abs(a["x"] - b["x"]) >= WIDTH or abs(a["y"] - b["y"]) >= HEIGHT,
                           f"body overlap P{i+1}/P{j+1}")

    def move(self, seat, keys, ticks):
        self.keys(seat, keys)
        self.advance(ticks)
        self.keys(seat, 0)
        self.advance(8)

    def hop(self, seat, right_ticks):
        # First clear the adjacent head, then move across it.
        self.keys(seat, JUMP)
        self.advance(12)
        self.keys(seat, JUMP | RIGHT)
        self.advance(right_ticks)
        self.keys(seat, 0)
        self.advance(56 - right_ticks)

    def on(self, rider, base):
        top, bottom = self.p[rider], self.p[base]
        self.check(top["support"] == base and bottom["y"] - top["y"] == HEIGHT
                   and abs(top["x"] - bottom["x"]) < WIDTH, f"P{rider+1} missed P{base+1}")


def check_contacts(host):
    # Keep room on both sides so a wall cannot disguise pushing.
    t = Contacts(host, 2)
    t.move(0, RIGHT, 20)
    stationary = t.xs()[0]
    t.move(1, RIGHT, 40)
    t.check(t.xs() == [stationary, stationary - WIDTH], "pushed right")
    t.move(0, LEFT, 30)
    t.check(t.xs() == [stationary, stationary - WIDTH], "pushed left")
    t.hop(1, 25)
    t.check(t.xs()[1] > stationary and t.p[1]["floor"] == GROUND, "failed to overtake by jumping")

    t = Contacts(host, 2)
    t.hop(1, 10)
    t.on(1, 0)
    for direction, sign in ((RIGHT, 1), (LEFT, -1)):
        before = t.xs()
        t.move(0, direction, 18)
        t.on(1, 0)
        dx = [now - old for now, old in zip(t.xs(), before)]
        t.check(sign * dx[0] > WIDTH and abs(dx[0] - dx[1]) <= 1, "passenger slipped")
    t.hop(1, 18)
    t.check(t.p[1]["floor"] == GROUND and t.p[1]["support"] == -1, "failed dismount")

    # Let go while still moving on the hat. Idle means no relative motion,
    # even during an immediate reversal or while the carrier brakes.
    t = Contacts(host, 2)
    t.hop(1, 10)
    t.keys(1, RIGHT)
    t.advance(3)
    t.keys(1, 0)
    offset = t.p[1]["x"] - t.p[0]["x"]
    for direction, ticks in ((RIGHT, 26), (LEFT, 23), (0, 12)):
        t.keys(0, direction)
        for _ in range(ticks):
            t.advance(1)
            t.on(1, 0)
            t.check(abs(t.p[1]["x"] - t.p[0]["x"] - offset) <= 1 and not t.p[1]["vx"],
                    "idle rider drifted")

    # A rider straddling two hats should stay on the one that brought them
    # there, even if the stationary neighbour has a lower player number.
    t = Contacts(host, 3)
    t.move(0, RIGHT, 11)
    t.hop(2, 14)
    t.on(2, 1)
    t.move(1, RIGHT, 22)
    t.check(t.p[0]["x"] - t.p[2]["x"] < WIDTH, "did not reach the adjacent hat")
    t.on(2, 1)
    t.move(1, LEFT, 12)
    t.on(2, 1)

    # Two adjacent pairs make a third tier possible without an impossible 102 px leap.
    t = Contacts(host, 4)
    for seat in range(4):
        t.keys(seat, RIGHT)
    t.advance(66)
    for seat in range(4):
        t.keys(seat, 0)
    t.advance(8)
    t.check(t.xs() == [206, 176, 146, 116], "wall queue")
    t.hop(1, 10)
    t.on(1, 0)
    t.hop(3, 10)
    t.on(3, 2)
    t.hop(3, 18)
    t.on(3, 1)
    t.on(1, 0)
    t.host.action(PAUSE, True)
    t.advance(1)
    frozen = t.state["state_hash"]
    t.advance(20)
    t.check(t.state["phase"] == "paused" and t.state["state_hash"] == frozen, "pause drift")
    t.host.action(PAUSE, True)
    t.move(0, LEFT, 6)
    t.on(3, 1)
    t.on(1, 0)
    t.check(t.xs()[3] < 195, "tower did not follow base")

    for count in range(2, 7):
        t = Contacts(host, count)
        rng = random.Random(48200 + count)
        seats = list(range(count))
        for _ in range(120):
            rng.shuffle(seats)
            for seat in seats:
                t.keys(seat, rng.choice((0, LEFT, RIGHT)) | rng.choice((0, 0, JUMP)))
            t.advance(rng.randrange(3, 14))
    print("Contacts OK: blocking, overtaking, carrying, turn, stop, two hats, dismount, tower, pause, 2-6 player stress")


if __name__ == "__main__":
    sys.path.insert(0, str(PROJECT.parents[1] / "submodule/raylib-lite-engine/host"))
    from run_game import GenericHostRuntime

    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            check_contacts(runtime)
        finally:
            runtime.close()
