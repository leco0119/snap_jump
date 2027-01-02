#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Play the native 480 px UI with two Host pointers. Use --output DIR to save screenshots."""
import argparse
import tempfile
from pathlib import Path

from check import GenericHostRuntime, PROJECT

GAME, PAUSE, LEVELS, TEAM, SEATS, LAYOUT, CONFIRM, WIN = range(8)
TITLE, FIRST_PICK = 10, 11
MENU, CYCLE, RIGHT = (330, 430), (149, 430), (418, 430)
JUMP, OTHER_JUMP = (52, 50), (428, 50)
BACK, SOUND, RESUME, RESTART = (55, 53), (422, 53), (328, 403), (122, 403)
CHOOSE, SWITCH, OPTIONS, START = (240, 300), (104, 300), (376, 300), (240, 402)
MANUAL, PRACTICE = (137, 276), (343, 276)


class Screen:
    def __init__(self, host, output):
        self.host, self.output = host, output
        self.contacts = {}
        if output:
            output.mkdir(parents=True, exist_ok=True)
        host.action(169, True)
        host.action(163, True)
        self.check(TITLE)
        idle = self.shot("title")
        self.tap((316, 310), TITLE)
        assert not self.step(74)["tick"]
        orange = self.shot("orange-rider")
        self.step(29)
        impact = self.shot("bell")
        self.step(202)
        assert self.host.frame() == idle, "title did not return to its opening pose"
        self.tap((164, 310), TITLE)
        assert not self.step(74)["tick"]
        blue = self.shot("blue-rider")
        assert len({idle, orange, impact, blue}) == 4, "tap did not change the rider or bell"
        self.down((240, 415))
        assert self.shot("title-pressed") != blue
        self.up()
        self.check(FIRST_PICK)
        self.tap((84, 136), TEAM)
        self.tap(BACK, FIRST_PICK)
        self.tap(BACK, TITLE)
        self.tap((240, 415), FIRST_PICK)
        self.tap((84, 136), TEAM)
        self.tap(START, GAME)
        print("PASS title loop, both shoulder jumps, bell, press, level picker, team size, back and start")

    def check(self, page=None):
        s = self.host.metadata()
        assert "ui" in s, s
        if page is not None:
            assert s["ui"]["page"] == page, (page, s)
        return s

    def shot(self, name):
        image = self.host.frame()  # Exercise the renderer even without a capture folder.
        assert image.startswith(b"\x89PNG"), name
        if self.output:
            (self.output / (name + ".png")).write_bytes(image)
        return image

    def step(self, ticks):
        for _ in range(ticks):
            self.host.step(False, False, False)
        return self.check()

    def down(self, point, track=0):
        self.contacts[track] = point
        self.host.pointer(track, *point, True)

    def up(self, track=0):
        self.host.pointer(track, *self.contacts.pop(track), False)

    def tap(self, point, page, track=73):
        assert track not in self.contacts
        self.down(point, track)
        self.up(track)
        return self.check(page)

    def character(self, seat):
        s = self.check(GAME)
        p = s["players"][seat]
        return p["x"] - s["camera"], p["y"] - s.get("factory", {}).get("camera_y", 0) - 25

    def start(self, level, count=6, practice=True):
        self.tap(MENU, PAUSE)
        self.tap(CHOOSE, LEVELS)
        if level == 2:
            self.shot("levels")
        index = level - 1
        self.tap((84 + index % 4 * 104, 136 + index // 4 * 86), TEAM)
        self.tap((76 + (count - 2) * 82, 169), TEAM)
        if level >= 9:
            self.tap(PRACTICE if practice else MANUAL, TEAM)
        if level in (1, 11, 15):
            self.shot(f"team-{level}-{count}")
        s = self.tap(START, GAME)
        assert (s["level"], s["count"], s["active"], s["tick"]) == (level, count, 0, 0), s
        if level >= 9:
            assert s["mine" if level <= 12 else "factory"]["practice"] == practice, s


def inspect_rooms(p):
    for level in range(1, 17):
        p.start(level)
        label = f"{1+(level-1)//4}-{1+(level-1)%4}"
        p.shot(label)
        s = p.tap(MENU, PAUSE)
        assert s["phase"] == "paused"
        for tier in range(3):
            s = p.tap((104+136*tier, 120), PAUSE)
            assert s["ui"]["tier"] == tier
            p.shot(f"{label}-hint-{tier}")
        p.tap((104, 120), PAUSE)
        if level == 9:
            p.tap(OPTIONS, LAYOUT)
            slow = p.tap((240, 320), LAYOUT)
            assert slow["mine"]["slow"]
            p.shot("mine-slow")
            normal = p.tap((240, 320), LAYOUT)
            assert not normal["mine"]["slow"]
            p.tap(START, PAUSE)
        resumed = p.tap(RESUME, GAME)
        assert resumed["phase"] == "playing" and resumed["count"] == 6
    print("PASS touch selection, six seats, all 16 rooms, three hint tiers, mine speed")


def controls(p):
    for count in range(2, 6):
        p.start(15, count, practice=False)
    p.start(1)
    p.down(RIGHT)
    assert p.check(GAME)["players"][0]["keys"] == 2
    frozen = p.tap(MENU, PAUSE)
    muted = p.tap(SOUND, PAUSE)
    assert muted["ui"]["muted"] != frozen["ui"]["muted"]
    p.shot("pause-silent")
    restored = p.tap(SOUND, PAUSE)
    assert restored["ui"]["muted"] == frozen["ui"]["muted"]
    p.tap(OPTIONS, LAYOUT)
    assert p.check(LAYOUT)["ui"]["layout"] == "corners"
    p.shot("layout-corners")
    p.tap(START, PAUSE)
    after = p.step(45)
    assert all(after[k] == frozen[k] for k in ("tick", "players", "state_hash", "cleared"))
    p.tap(RESUME, GAME)
    p.down(RIGHT)  # Same pointer is still down. Repeated samples must not restart movement.
    idle = p.step(8)
    assert idle["players"][0]["keys"] == 0 and idle["players"][0]["x"] == frozen["players"][0]["x"]
    p.up()
    p.shot("game-corners")
    p.down((240, 418))
    assert not p.step(2)["players"][0]["keys"]
    p.up()
    p.tap(MENU, PAUSE)
    p.tap(SWITCH, SEATS)
    p.shot("six-hats")
    sixth = p.tap((376, 313), GAME)
    assert sixth["active"] == 5
    first = p.tap(CYCLE, GAME)
    assert first["active"] == 0
    p.down(MENU)
    p.down((200, 100))
    p.up()
    p.check(GAME)
    p.down(RIGHT)
    p.step(3)
    p.down((52, 235), 71)  # Lower edge of the expanded left jump area.
    airborne = p.step(13)
    assert airborne["players"][0]["keys"] == 6 and not airborne["players"][0]["floor"]
    p.shot("run-jump")
    p.up(71)
    landed = p.step(47)
    assert landed["crossed"] & 1 and landed["players"][0]["keys"] == 2, landed
    p.up()
    p.tap(MENU, PAUSE)
    p.tap(RESTART, CONFIRM)
    p.shot("confirm")
    p.tap(BACK, PAUSE)
    p.tap(CHOOSE, LEVELS)
    p.tap((396, 394), TEAM)
    p.tap(BACK, LEVELS)
    unchanged = p.tap(BACK, PAUSE)
    assert unchanged["tick"] == landed["tick"] and unchanged["crossed"] == 1
    p.tap(RESTART, CONFIRM)
    fresh = p.tap(RESTART, GAME)
    assert fresh["tick"] == 0 and not fresh["crossed"]
    p.down(RIGHT)
    for _ in range(100):
        if p.step(1)["retry"]:
            break
    else:
        raise AssertionError("Expected to fall into the creek")
    p.shot("retry")
    p.up()
    assert not p.step(60)["retry"]
    print("PASS two to six players, pause freeze, sound, layout, hats, run-jump, restart, retry")


def post_office(p):
    """Finish 2-1 with one pair of hands, retaining both nets through every handover."""
    p.start(5)
    # Lost focus with a fully charged net must cancel it, not send a letter.
    p.down(JUMP)
    charged = p.step(16)
    assert charged["mail"]["net"][0] == charged["mail"]["net_ticks"]
    p.down(OTHER_JUMP, 71)
    p.up()
    handoff = p.step(4)
    assert handoff["mail"]["armed"] == 1 and not handoff["mail"]["release"]
    p.shot("jump-handoff")
    p.host.action(164, True)
    p.up(71)
    cancelled = p.step(1)
    assert not cancelled["mail"]["armed"] and not cancelled["mail"]["release"]
    assert not any(cancelled["mail"]["flight"]) and cancelled["mail"]["pos"] == [1, 3, 5]
    for letter in range(3):
        sender, receiver = 2*letter, 2*letter+1
        p.tap(p.character(sender), GAME)
        expected = 0
        for current, target in ((sender, receiver), (receiver, sender)):
            s = p.check(GAME)
            assert s["active"] == current
            p.down(OTHER_JUMP if current == receiver else JUMP)
            p.step(s["mail"]["net_ticks"] + 2)
            p.tap(CYCLE if current == sender else p.character(target), GAME)
            p.up()
            expected |= 1 << current
            s = p.step(24)
            assert s["active"] == target and s["ui"]["kept"] == expected, s
            assert s["mail"]["armed"] == expected and not any(s["mail"]["flight"]), s
            assert s["mail"]["pos"][letter] == sender+1
        if not letter:
            p.shot("nets-kept")
        for owner, destination in ((sender, receiver+1), (receiver, 7)):
            p.tap(p.character(owner), GAME)
            p.down(JUMP)
            held = p.step(2)
            assert not (held["ui"]["kept"] & (1 << owner))
            p.up()
            sent = p.step(1)
            assert sent["mail"]["flight"][letter], sent
            received = p.step(sent["mail"]["flight_ticks"])
            assert received["mail"]["pos"][letter] == destination, received
    p.step(20)
    won = p.check(WIN)
    assert won["phase"] == "won" and won["cleared"] & 16 and won["ready"] == 63
    p.shot("won")
    p.tap((105, 424), LEVELS)
    p.tap(BACK, WIN)
    next_room = p.tap((340, 424), GAME)
    assert (next_room["level"], next_room["count"], next_room["cleared"]) == (6, 6, won["cleared"])
    print("PASS six-player 2-1 by touch, held nets, all three deliveries, win, next room")


def main():
    if not __debug__:
        raise RuntimeError("Run without -O to enable pocket checks")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, help="Optional directory for 480 x 480 native PNG captures")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            p = Screen(host, args.output)
            inspect_rooms(p)
            controls(p)
            post_office(p)
        finally:
            host.close()


if __name__ == "__main__":
    main()
