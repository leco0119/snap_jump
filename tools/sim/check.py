#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise every room through public Host inputs and verify the recorded runs."""
import argparse
import json
import sys
import tempfile
from itertools import combinations
from pathlib import Path

from contact_checks import check_contacts
import wall_route
import relay_route
import balance_route
import mill_route

PROJECT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(PROJECT.parents[1] / "submodule/raylib-lite-engine/host"))
from run_game import GenericHostRuntime, load_replay  # noqa: E402

LEFT, RIGHT, JUMP = 1, 2, 4
AIR, GROUND, SHOULDER, STAIR, HILL, BRIDGE, DECK = range(7)
RUNS = Path(__file__).parent / "replays"


class Run:
    def __init__(self, host, count, level):
        self.host, self.n, self.level = host, count, level
        self.frame, self.events = 0, []
        self.send(80 + level)
        self.send(10 + count)
        self.initial = self.s["state_hash"]
        self.assert_ok(self.s["level"] == level and self.s["count"] == count, "start")

    @property
    def actors(self):
        return self.s["players"]

    def assert_ok(self, passed, msg):
        if not passed:
            info = {k: self.s[k] for k in ("camera", "crossed", "bells", "plate", "far",
                                            "lift", "bridge", "deck", "ready", "upper")}
            raise AssertionError(f"1-{self.level} / {self.n} / {self.frame}: {msg} {info} {self.actors}")

    def send(self, code):
        self.events.append({"frame": self.frame, "type": "action", "code": code})
        self.host.action(code, True)
        self.s = self.host.metadata()

    def keys(self, i, mask):
        if self.s["active"] != i:
            self.send(20 + i)
        self.send(32 + 8 * i + mask)

    def tick(self, frames=1):
        for _ in range(frames):
            previous = self.s
            self.host.step(False, False, False)
            self.s = self.host.metadata()
            self.frame += 1
            if self.level == 3 and previous["meadow"]["stage"] != self.s["meadow"]["stage"]:
                for p, q in zip(previous["players"], self.actors):
                    dx = q["x"] - self.s["camera"] - (p["x"] - previous["camera"])
                    self.assert_ok(abs(dx) <= 4 and abs(q["y"] - p["y"]) <= 10,
                                   "teleported at the dock")
                    self.assert_ok(q["keys"] == p["keys"], "lost held direction at the dock")
            for a in self.actors:
                self.assert_ok(19 <= a["x"] - self.s["camera"] <= 461, "outside camera")
                self.assert_ok(50 <= a["y"] <= 410, "outside world")
            for a, b in combinations(self.actors, 2):
                self.assert_ok(abs(a["x"] - b["x"]) >= 30 or abs(a["y"] - b["y"]) >= 51,
                               "intersecting bodies")
            if self.s["phase"] == "won":
                self.assert_ok(self.s["ready"] == (1 << self.n)-1 and self.s["unlocked"], "early win")

    def until(self, test, message, limit=220):
        for _ in range(limit):
            if test():
                return
            self.tick()
        self.assert_ok(test(), message)

    def stop(self, i):
        self.keys(i, 0)
        self.tick(8)

    def go(self, i, direction=RIGHT):
        stage = self.s["meadow"]["stage"]
        self.keys(i, direction)
        self.tick(5)
        self.until(lambda: self.actors[i]["vx"] == 0 or self.s["phase"] == "won" or
                   self.s["meadow"]["stage"] != stage, f"stuck P{i+1}")
        self.stop(i)

    def approach(self, i, x):
        self.keys(i, RIGHT)
        self.until(lambda: self.actors[i]["x"] >= x, f"P{i+1} could not reach {x}")

    def leap(self, i, floor, direction=RIGHT):
        self.keys(i, direction | JUMP)
        self.tick(13)
        self.keys(i, direction)
        self.until(lambda: self.actors[i]["floor"] == floor, f"P{i+1} missed floor {floor}", 62)

    def finish(self, order):
        stage = self.s["meadow"]["stage"]
        for i in order:
            if self.s["phase"] != "won":
                self.go(i)
            if self.s["meadow"]["stage"] != stage:
                self.assert_ok(self.s["meadow"]["stage"] == stage+1, "skipped checkpoint")
                return
        self.assert_ok(self.s["phase"] == "won", "team could not finish")
        self.tick(60)
        self.assert_ok(self.s["cleared"] & (1 << (self.level-1)), "lost completion bit")

    def restart(self):
        self.send(4)
        self.assert_ok(self.s["state_hash"] == self.initial, "restart leaked state")


def stream(t):
    for i in range(t.n):
        t.approach(i, 171)
        t.leap(i, GROUND)
        t.assert_ok(t.s["crossed"] == (2 << i)-1 and not t.s["bells"], "first crossing")
        t.approach(i, 455-30*i)
        t.stop(i)
    for i in range(t.n):
        t.approach(i, 480)
        t.keys(i, RIGHT | JUMP)
        t.tick(13)
        t.keys(i, RIGHT)
        t.until(lambda: t.s["bells"] & (1<<i), "missing wind bell", 55)
        t.assert_ok(t.s["bells"] == (2 << i)-1, "personal bell")
        if t.actors[i]["floor"] == SHOULDER:
            t.stop(i)
            for other in range(i):
                t.go(other)
        t.go(i)
    t.finish(range(t.n))


def wall(t):
    t.go(0)
    t.assert_ok(t.s["bases"] == 1, "wall base")
    for i in range(1, t.n):
        t.go(i)
        t.leap(i, SHOULDER)
        t.assert_ok(t.actors[i]["support"] == 0, "missed base")
        t.leap(i, HILL)
        t.go(i)
        if i < t.n - 1:
            t.assert_ok(not t.s["lift"] and t.s["plate"].bit_count() == i, "premature latch")
    t.until(lambda: t.s["unlocked"], "stair")
    for i in range(1, t.n):
        t.go(i)
    t.assert_ok(t.s["phase"] == "playing" and not t.s["plate"] and t.s["unlocked"], "lost stair")
    t.leap(0, STAIR)
    t.leap(0, HILL)
    t.finish([0]+list(range(1, t.n))+[0])


def park_at_plate(t, i):
    # Leave braking distance before the first plank. Even six players
    # have enough space here for three guards and the next runner.
    t.approach(i, 199)
    t.stop(i)
    t.assert_ok(202 <= t.actors[i]["x"] <= 210 and t.actors[i]["floor"] == GROUND,
                "did not stop on the plate")


def relay(t, rig=None):
    need = t.n//2
    away = t.n-need
    for i in range(away):
        park_at_plate(t, i)
        for j in range(i+1, i+need+1):
            t.go(j)
        t.until(lambda: t.s["bridge"] == 21, "bridge never opened")
        t.assert_ok(t.s["plate"].bit_count() > need, "replacement missing")
        if i+1==away and rig:
            t.keys(i, RIGHT)
            if rig==2:
                for j in range(away,t.n):
                    t.keys(j, RIGHT)
                t.tick(9)
            elif need==1:
                t.keys(away, LEFT)
                t.tick(12)
            for j in range(away,t.n):
                t.keys(j, 0)
        t.go(i)
        t.assert_ok(t.s["far"].bit_count() == i+1, "wrong far group")
        if i+1 < away:
            t.assert_ok(not t.s["lift"], "early lock")
    t.until(lambda: t.s["unlocked"], "relay did not hand off")
    t.assert_ok(not rig or t.s["meadow"]["rig"]==rig, "wrong cable")
    # Right-side guards remain on the plate. Jump over them rather than
    # displacing them or pulling the bridge out from under the next runner.
    for i in range(away, t.n):
        t.go(i)
        if i+1 < t.n:
            t.assert_ok(t.s["far"].bit_count() >= away, "guards left early")
            t.keys(i, RIGHT | JUMP)
            t.tick(14)
            t.go(i)
        t.assert_ok(t.actors[i]["x"] >= 336, "failed to cross")
    t.finish((list(range(away,t.n-1))+list(range(away))+[t.n-1])*2)


def mount(t, rider=1, carrier=0):
    t.go(rider)
    t.keys(rider, JUMP)
    t.tick(12)
    t.keys(rider, JUMP | RIGHT)
    t.tick(10)
    t.keys(rider, 0)
    t.tick(40)
    t.assert_ok(t.actors[rider]["support"] == carrier, "missed the carrier")


def raise_lower_bridge(t):
    need = t.n//2
    # Stop over the yellow marker and land on the carrier without relying
    # on a wall to catch either player.
    t.approach(0, 174)
    t.stop(0)
    for i in range(1, need+1):
        mount(t, i)
        t.leap(i, DECK, 0)
        if i < need:
            t.go(i, LEFT)
        else:
            t.stop(i)
        t.assert_ok(t.s["plate"].bit_count() == i, "missing upper guard")
    t.until(lambda: t.s["bridge"] == 21, "lower crossing")


def mill(t):
    need = t.n//2
    raise_lower_bridge(t)
    low = [0]+list(range(need+1,t.n))
    high = list(range(need,0,-1))
    for i in low:
        t.go(i)
    t.until(lambda: t.s["unlocked"], "windmill did not start")
    t.assert_ok(t.s["camera"] == 0 and t.s["far"].bit_count() == len(low), "left someone")
    for i in high:
        t.go(i)
    t.assert_ok(t.s["upper"].bit_count() == need, "missed upper crossing")
    t.finish((low + high)*2)


def expect_team_reset(t, victim):
    cleared = t.s["cleared"]
    t.until(lambda: t.s["phase"] == "retry", "no water death", 50)
    t.assert_ok(t.s["wet"] & (1<<victim) and t.s["retry"] > 0, "wrong victim")
    t.keys(victim, RIGHT | JUMP)
    t.until(lambda: t.s["phase"] == "playing", "never restarted", 60)
    t.assert_ok(t.s["cleared"] == cleared and t.s["state_hash"] == t.initial, "not a clean team restart")
    t.tick(6)
    t.assert_ok(not any(p["keys"] for p in t.actors), "old input survived retry")


def open_pair(t):
    if t.level == 3:
        park_at_plate(t, 0)
        t.go(1)
    else:
        raise_lower_bridge(t)
    t.assert_ok(t.s["bridge"] == 21, "expected lower bridge")


def check_open_banks(host):
    for level in (3, 4):
        # With two or three players the first runner in 1-3 raises the
        # bridge on their own. That walk-off is covered by negative_cases.
        for n in range(4 if level == 3 else 2, 7):
            t = Run(host, n, level)
            t.keys(0, RIGHT)
            while t.actors[0]["x"] <= 210 and t.frame < 75:
                t.tick()
                t.assert_ok(not t.s["bridge"], "unexpected bridge")
            t.assert_ok(t.actors[0]["x"] > 210 and t.actors[0]["floor"] == AIR,
                        "solo runner stopped at the left bank")
            expect_team_reset(t, 0)
        # Cross, stop before the far switch, then take away the bridge.
        t = Run(host, 2, level)
        open_pair(t)
        t.approach(0, 336)
        t.stop(0)
        t.keys(1, JUMP)
        t.tick()
        t.assert_ok(not t.s["bridge"] and not t.s["lift"] and t.actors[0]["floor"] == HILL,
                    "could not isolate the right bank")
        t.keys(0, LEFT)
        t.until(lambda: t.actors[0]["x"] < 336, "runner stopped at the right bank", 12)
        expect_team_reset(t, 0)
    print("Open banks OK: solo run into water, reverse from the far bank, team reset in 1-3 and 1-4")


def ladder_crossing(host):
    # Reproduce the four-player shortcut using ordinary inputs only. P1
    # anchors the tower. P4 and P3 jump from P2's hat onto the far switch.
    t = Run(host, 4, 3)

    def move(i, mask, frames):
        t.keys(i, mask)
        for _ in range(frames):
            t.tick()
            t.assert_ok(not t.s["retry"], "tower collapsed")
            loaded = max(t.s["plate"].bit_count(), t.s["far"].bit_count()) >= 2
            t.assert_ok(bool(t.s["bridge"]) == loaded, "plate and bridge out of sync")

    def walk(i, frames):
        move(i, RIGHT, frames)
        move(i, 0, 7)

    def hop(i, frames):
        move(i, JUMP, 12)
        move(i, JUMP | RIGHT, frames)
        move(i, 0, 49-frames)

    walk(0, 31)
    walk(1, 7)
    hop(1, 38)
    walk(1, 3)
    walk(1, 1)
    walk(2, 17)
    walk(3, 19)
    hop(3, 10)
    hop(3, 28)
    hop(3, 10)
    t.assert_ok(t.actors[3]["support"] == 1 and t.s["plate"] == 11, "third tier lost weight")
    move(3, RIGHT | JUMP, 62)
    move(3, 0, 8)
    hop(2, 33)
    hop(2, 10)
    move(2, RIGHT | JUMP, 45)
    move(2, 0, 25)
    walk(2, 1)
    t.assert_ok([p["x"] for p in t.actors] == [208, 223, 369, 423] and
                t.actors[1]["support"] == 0 and t.s["plate"] == 3 and t.s["far"] == 12,
                "wrong ladder positions")
    t.assert_ok(t.s["bridge"] and not t.s["unlocked"], "bridge should open before exit")
    return t


def check_relay_plates(host):
    t = ladder_crossing(host)
    t.until(lambda: t.s["unlocked"], "joint hold did not open exit", 12)
    t.go(1)
    t.keys(1, RIGHT | JUMP)
    t.tick(14)
    t.go(1)
    t.go(0)
    t.finish([1, 3, 2, 0]*2)

    t = ladder_crossing(host)
    t.keys(0, LEFT)
    t.tick(4)
    t.assert_ok(t.s["plate"] == 3 and not t.s["charge"], "moving left tower kept charging")
    t.stop(0)
    t.until(lambda: t.s["unlocked"], "stationary tower did not restore joint hold", 15)
    t.approach(1, 264)
    t.stop(1)
    t.until(lambda: t.actors[1]["floor"] == BRIDGE, "no support for returning runner")
    t.keys(2, JUMP)
    t.tick()
    t.assert_ok(t.s["far"] == 8 and not t.s["bridge"] and t.s["falling"] == 2,
                "partly filled boards must not combine their weights")
    expect_team_reset(t, 1)

    # Both plates are live even after the gate opens.
    t = Run(host, 2, 3)
    open_pair(t)
    t.go(0)
    t.until(lambda: t.s["unlocked"], "missing exit latch")
    t.keys(0, JUMP)
    t.tick()
    t.assert_ok(not t.s["far"] and t.s["plate"] == 2 and t.s["bridge"], "left plate stopped working")
    for n in range(2, 7):
        t = Run(host, n, 3)
        jumped = set()
        for i in range(n):
            t.keys(i, RIGHT)
        for _ in range(195):
            for i, p in enumerate(t.actors):
                if i not in jumped and p["x"] >= 203:
                    t.keys(i, RIGHT | JUMP)
                    jumped.add(i)
                elif p["keys"] & JUMP:
                    t.keys(i, RIGHT)
            t.tick()
        for i in range(n):
            t.stop(i)
        t.tick(18)
        t.assert_ok(len(jumped) == n and min(p["x"] for p in t.actors) >= 336 and
                    not t.s["unlocked"] and not t.s["charge"], "jump rush bypassed handoff")
        for i in reversed(range(n - n//2, n)):
            t.keys(i, LEFT)
            t.until(lambda: t.actors[i]["x"] <= 125 + 32*(n-1-i), "could not return to left plate")
            t.stop(i)
        t.until(lambda: t.s["unlocked"], "failed to recover after jump rush")
    print("Relay OK: stationary joint hold, both supports, 2–6 player jump rush blocked and recovered")

    t = Run(host, 2, 4)
    raise_lower_bridge(t)
    t.go(0)
    t.until(lambda: t.s["unlocked"], "mill did not start")
    t.go(0)
    t.assert_ok(not t.s["deck"], "lower guard did not leave")
    t.approach(1, 203)
    t.leap(1, DECK)
    t.stop(1)
    t.assert_ok(t.actors[1]["x"] >= 336 and not t.s["upper"], "unpowered upper landing counted")
    t.keys(0, LEFT)
    t.until(lambda: t.s["upper"] == t.s["crew"], "re-powering landing did not rescue upper team")
    t.stop(0)
    t.finish([0, 1]*2)


def check_riding(host):
    t = Run(host, 2, 1)
    for i in range(2):
        t.approach(i, 171)
        t.leap(i, GROUND)
        if i == 0:
            t.approach(i, 398)
            t.stop(i)
    mount(t)
    for direction, ticks in ((RIGHT, 28), (LEFT, 32), (0, 9)):
        t.keys(0, direction)
        for _ in range(ticks):
            t.tick()
            t.assert_ok(t.actors[1]["support"] == 0, "lost rider on grass slope")

    for n, runner in ((2, 1), (2, 0), (4, 0)):
        t = Run(host, n, 3)
        t.approach(0, 166)
        t.stop(0)
        mount(t)
        t.assert_ok(t.s["plate"] == 3 and t.s["bridge"], "passenger weight missing")
        if n == 4:
            t.keys(1, JUMP)
            t.tick()
            t.assert_ok(t.s["plate"] == 1 and not t.s["bridge"], "jump did not unload the plate")
            t.keys(1, 0)
            t.until(lambda: t.actors[1]["support"] == 0, "rider failed to land")
            t.assert_ok(t.s["plate"] == 3 and t.s["bridge"], "landing did not reload the plate")
        t.assert_ok(t.s["bridge"], "missing bridge under the stack")
        if runner == 1:
            t.go(1)
            t.assert_ok(t.s["far"] == 2 and t.s["plate"] == 1, "rider failed to cross independently")
            continue
        t.keys(0, RIGHT)
        t.until(lambda: t.s["falling"], "passenger blocked carrier at edge", 24)
        t.assert_ok(t.actors[1]["support"] == 0 and not t.s["plate"] and not t.s["bridge"] and
                    t.s["falling"] == 1, "carrier failed to take passenger to the edge")
        expect_team_reset(t, 0)
    print("Piggyback OK: slopes, plate pressure, rider crosses alone, carrier walks off with rider")


def check_weights(host):
    t = Run(host, 4, 2)
    t.go(0)
    for i in (1, 2):
        t.go(i)
        t.leap(i, SHOULDER)
        t.assert_ok(t.s["bases"] == 1, "rider triggered the floor marker")
        t.leap(i, HILL)
        t.go(i)
    mount(t, 2, 1)
    t.assert_ok(t.s["plate"] == 6 and not t.s["lift"], "wrong long plate weight")

    # A stacked pair alone holds the bridge for a third player.
    t = Run(host, 4, 3)
    park_at_plate(t, 0)
    t.approach(1, 141)
    t.stop(1)
    mount(t, 2, 1)
    t.approach(0, 260)
    t.stop(0)
    t.assert_ok(t.s["plate"] == 6 and t.actors[0]["floor"] == BRIDGE, "stack did not hold bridge")
    t.keys(2, JUMP)
    t.tick()
    t.assert_ok(t.s["plate"] == 2 and t.s["falling"] == 1, "rider jumped but bridge stayed up")
    expect_team_reset(t, 0)

    # Jump across the empty span and stack on the far side. The left plate
    # is empty, so the rider alone supplies the last unit of pressure.
    t = Run(host, 4, 3)
    for i in (0, 1):
        t.approach(i, 196)
        t.leap(i, HILL)
        if not i:
            t.go(i)
    mount(t)
    t.assert_ok(not t.s["plate"] and t.s["far"] == 3 and t.s["bridge"] and not t.s["charge"]
                and not t.s["unlocked"], "right stack must only open the bridge")
    t.keys(1, JUMP)
    t.tick()
    t.assert_ok(t.s["far"] == 1 and not t.s["bridge"], "right plate kept airborne rider")

    t = ladder_crossing(host)
    t.until(lambda: t.s["unlocked"], "missing exit latch")
    t.go(2)
    t.keys(3, JUMP)
    t.tick(12)
    t.keys(3, JUMP | LEFT)
    t.tick(13)
    t.stop(3)
    t.until(lambda: t.actors[3]["support"] == 2, "failed to build far tower")
    t.assert_ok(t.s["plate"] == 3 and t.s["far"] == 12 and t.s["bridge"], "two stacks miscounted")
    t.keys(1, JUMP)
    t.tick()
    t.assert_ok(t.s["plate"] == 1 and t.s["bridge"], "far tower did not keep the span up")
    t.keys(3, JUMP)
    t.tick()
    t.assert_ok(t.s["far"] == 4 and not t.s["bridge"], "two airborne passengers still counted")
    t.keys(1, 0)
    t.keys(3, 0)
    t.tick(52)
    t.assert_ok(t.s["plate"] == 3 and t.s["far"] == 12 and t.s["bridge"], "weight not restored")

    t = Run(host, 4, 4)
    raise_lower_bridge(t)
    mount(t, 1, 2)
    t.assert_ok(t.s["plate"] == 6 and t.s["bridge"], "stack on high plate missing")
    t.go(0)
    t.go(3)
    t.until(lambda: t.s["unlocked"], "mill did not recognize riders")
    t.assert_ok(t.s["crew"] == 6, "upper team missing rider")
    t.approach(2, 390)
    t.assert_ok(t.actors[1]["support"] == 2 and t.s["upper"] == 6, "carried arrival missing")
    t.finish([2, 0, 3, 1]*2)
    print("Weight OK: long board, passenger jump and team reset, upper tower crosses and finishes")


def negative_cases(host):
    # 1-1: the same approach that clears the stream alone must fail
    # if a passenger stays on the launcher's hat.
    t = Run(host, 2, 1)
    mount(t)
    t.approach(0, 171)
    t.keys(0, RIGHT | JUMP)
    t.tick(13)
    t.assert_ok(t.actors[1]["support"] == 0 and not t.s["crossed"], "carried across stream")
    t.keys(0, RIGHT)
    expect_team_reset(t, 0)

    # 1-2: keep the original base underneath on the return trip.
    # Crossing the low bell with the wrong rider cannot ring it.
    for n in range(3, 7):
        t = Run(host, n, 2)
        wall(t)
        t.assert_ok(t.s["meadow"]["team"] == 1, "lost first helper")
        mount(t, 2, 0)
        t.go(1)
        t.go(0)
        t.assert_ok(t.actors[2]["support"] == 0 and t.actors[2]["x"] > 200 and
                    not t.s["meadow"]["phase"] and not t.s["unlocked"], "wrong rider rang bell")
    print("Opening rooms OK: blocked stream jump and four wrong-rider bell crossings")

    t = Run(host, 2, 1)
    t.keys(0, RIGHT)
    t.until(lambda: t.s["wet"], "fall not detected")
    expect_team_reset(t, 0)
    t.approach(0, 171)
    t.leap(0, GROUND)
    t.approach(0, 459)
    t.tick(45)
    t.assert_ok(t.s["camera"] == 0 and t.actors[0]["x"] == 460, "tail did not stop camera")
    t.stop(0)
    t.approach(1, 171)
    t.leap(1, GROUND)
    t.stop(1)
    t.keys(0, RIGHT)
    t.until(lambda: t.s["wet"], "second fall not detected")
    expect_team_reset(t, 0)
    t = Run(host, 2, 2)
    t.go(0)
    t.leap(0, GROUND)
    t.stop(0)
    t.assert_ok(not t.s["plate"], "solo wall bypass")
    t.go(1)
    t.leap(1, SHOULDER)
    t.leap(1, HILL)
    t.stop(1)
    t.until(lambda: t.s["charge"] > 0, "first press")
    t.keys(1, JUMP)
    t.tick(7)
    t.assert_ok(not t.s["charge"] and not t.s["lift"], "interrupted hold latched")
    t.stop(1)
    t.until(lambda: t.s["unlocked"], "hold did not recover")
    for level in (3, 4):
        t = Run(host, 2, level)
        open_pair(t)
        t.approach(0, 260)
        t.stop(0)
        t.keys(1, JUMP)
        t.tick()
        t.assert_ok(not t.s["plate"] and not t.s["bridge"] and t.s["falling"] == 1,
                    "lower bridge did not break in the same tick")
        expect_team_reset(t, 0)
        open_pair(t)
        t.go(0)
        t.until(lambda: t.s["unlocked"], "handoff not registered")
        t.approach(1, 260)
        t.stop(1)
        span = "deck" if level == 4 else "bridge"
        t.assert_ok(t.s[span] == 21 and t.s["far"] == 1 and not t.s["plate"], "wrong source")
        t.keys(0, RIGHT)
        t.until(lambda: not t.s["far"], "right plate never cleared")
        t.assert_ok(not t.s[span] and t.s["falling"] == 2 and t.actors[1]["floor"] == AIR,
                    "bridge still supporting passenger")
        expect_team_reset(t, 1)
    # Exactly enough guards. Hold right all the way from mid-plate without
    # releasing at the bank. Test every pressure threshold.
    for n in range(2, 7):
        t = Run(host, n, 3)
        t.approach(0, 174)
        t.stop(0)
        for i in range(1, n//2):
            t.go(i)
        guards = (1 << (n//2)) - 1
        t.assert_ok(t.s["plate"] == guards and t.s["bridge"], "wrong starting pressure")
        t.keys(0, RIGHT)
        for _ in range(20):
            t.tick()
            if t.actors[0]["x"] > 210:
                break
            t.assert_ok(t.s["plate"] == guards and t.s["bridge"], "plate ends before the bank")
        t.assert_ok(t.actors[0]["x"] > 210 and t.actors[0]["floor"] == AIR and
                    t.s["plate"] == guards-1 and not t.s["bridge"] and t.s["falling"] == 1,
                    "runner blocked or still standing after breaking their own bridge")
        expect_team_reset(t, 0)
    # 3/2 -> 2/2 must remain safe. 2/2 -> 1/2 must immediately drop the runner.
    t = Run(host, 4, 3)
    park_at_plate(t, 0)
    for i in (1, 2):
        t.go(i)
    t.assert_ok(t.s["plate"].bit_count() == 3 and t.s["bridge"], "extra guard blocked the bridge")
    t.approach(0, 264)
    t.stop(0)
    t.assert_ok(t.s["plate"].bit_count() == 2 and t.s["bridge"], "exact pressure not enough")
    t.keys(2, LEFT)
    t.until(lambda: t.s["plate"].bit_count() == 1, "guard failed to leave")
    t.assert_ok(not t.s["bridge"] and t.s["falling"] == 1, "one missing check did not break bridge")
    expect_team_reset(t, 0)
    # A guard leaving an empty bridge must be able to return without a death.
    park_at_plate(t, 0)
    t.go(1)
    t.keys(1, LEFT)
    t.tick(28)
    t.stop(1)
    t.assert_ok(not t.s["bridge"] and not t.s["wet"], "empty bridge should close safely")
    t.go(1)
    t.assert_ok(t.s["bridge"] == 21, "stepping back did not restore support")
    # With no replacement, the guard can intentionally step off to the right.
    t.go(2)
    t.approach(0, 264)
    t.stop(0)
    t.keys(1, RIGHT)
    t.until(lambda: not t.s["bridge"], "guard was trapped at the rail")
    t.assert_ok(t.s["falling"] == 3, "both runner and guard should fall")
    expect_team_reset(t, 0)
    print("Team reset OK: both streams, both lower bridges, relay handoff and high bridge")
    print("Live plate OK: 2-6P continuous walk-off, 3/2 to 2/2 to 1/2, double fall, restore empty bridge")


def check_or_write(t, record):
    path = RUNS / f"1-{t.level}-{t.n}p.json"
    if t.level == 2 and t.n == 6:
        path = RUNS.parent / "replay6.json"
    if record:
        data = json.dumps({"frames":t.frame, "events":t.events, "state_hash":t.s["state_hash"]},
                          ensure_ascii=False, separators=(",", ":"))
        path.write_bytes((data.replace('},{','},\n{')+'\n').encode("utf-8"))
    saved = json.loads(path.read_text(encoding="utf-8"))
    if saved["frames"] != t.frame or saved["events"] != t.events or saved["state_hash"] != t.s["state_hash"]:
        raise AssertionError(f"Replay changed {path}")
    events = load_replay(path)
    t.assert_ok(len(events) == len(t.events), "bad event count")
    # Replay the saved commands without the solver. Then withhold one seat's
    # inputs at a time, leaving every other seat's actions unchanged.
    for omit in range(t.n-1, -2, -1):
        cursor = 0
        for frame in range(saved["frames"]):
            while cursor < len(events) and events[cursor]["frame"] == frame:
                event = events[cursor]
                code = int(event["code"])
                if not (32 <= code < 80 and (code-32)//8 == omit):
                    t.host.action(code, event["pressed"])
                cursor += 1
            t.host.step(False, False, False)
        snapshot = t.host.metadata()
        if omit == -1:
            t.assert_ok(snapshot["phase"] == "won" and snapshot["state_hash"] == saved["state_hash"],
                        "replay differed from interactive solver")
        else:
            t.assert_ok(snapshot["phase"] != "won", f"P{omit+1} did not participate")
    print(f"1-{t.level}  {t.n}P  {t.frame:4d} ticks  {t.s['state_hash']}  OK", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--record", action="store_true", help="save all 20 input replays")
    args = parser.parse_args()
    if args.record:
        RUNS.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for count in range(2,7):
                for level, solve in enumerate((stream, wall, relay, mill), 1):
                    t = Run(host, count, level)
                    solve(t)
                    if level>1:
                        t.assert_ok(t.s["phase"]=="playing" and t.s["meadow"]["stage"]==1,
                                    "first puzzle ended the level")
                        (wall_route, relay_route, mill_route)[level-2].finale(t)
                        t.assert_ok(t.s["phase"]=="won", "missing finale")
                        if level==4:
                            t.tick(60)
                    check_or_write(t, args.record)
                    t.send(85)
                    t.assert_ok(t.s["level"] == level+1 and t.s["count"] == count, "next")
                    t.send(80+level)
                    t.restart()
                t.assert_ok(t.s["cleared"] == 15, "incomplete chapter")
            print("20 saved replays matched; 80 single-seat omissions prevented completion")
            negative_cases(host)
            check_open_banks(host)
            check_relay_plates(host)
            for count in range(2,7):
                for rig in (relay_route.GOLD, relay_route.TEAL):
                    for hook in (relay_route.GOLD, relay_route.TEAL):
                        t = Run(host, count, 3)
                        relay(t, rig)
                        relay_route.finale(t, hook)
                for hook in (relay_route.GOLD, relay_route.TEAL):
                    t = Run(host, count, 3)
                    relay(t)
                    relay_route.failed_return(t, hook)
                t = Run(host, count, 3)
                relay(t)
                relay_route.ferry(t, relay_route.TEAL)
                balance_route.finale(t, boost=True)
                t = Run(host, count, 3)
                relay(t)
                relay_route.check_choice(t)
            print("River OK: 20 cable/bell routes, 5 stomp assists, 10 recovery runs, neutral and conflicting choices")
            check_riding(host)
            mill_route.check_wind(host, Run, mill)
            check_weights(host)
            check_contacts(host)
        finally:
            host.close()


if __name__ == "__main__":
    main()
