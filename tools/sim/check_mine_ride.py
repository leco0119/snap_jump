#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Offline 3-3 regressions. Feed only controller actions to the native host."""

import tempfile
from pathlib import Path

from duo import GenericHostRuntime, PROJECT
from mine_demo import frames, script

LEFT, RIGHT, JUMP = 1, 2, 4
PAUSE, RESET, COUNT, KEYS, ROOM, CANCEL = 3, 4, 10, 32, 93, 120
LENGTHS = {1: 5, 2: 7, 3: 9}


def require(ok, why):
    if not ok:
        raise AssertionError(why)


class Ride:
    def __init__(self, host, count, section=1):
        self.host = host
        host.action(COUNT + count, True)
        host.action(ROOM, True)
        state = host.metadata()
        require(state["level"] == 11 and state["count"] == count, "failed to enter 3-3")
        require([p["x"] for p in state["players"]] == [330 - 54*i for i in range(count)], "couplers")
        for prior in range(1, section):
            self.replay(frames(count, prior))

    def input(self, masks):
        for i, key in enumerate(masks):
            self.host.action(KEYS + 8*i + key, True)

    def advance(self, masks, ticks=1):
        self.input(masks)
        for _ in range(ticks):
            self.host.step(False, False, False)
        return self.host.metadata()

    def replay(self, route):
        previous = None
        for masks in route:
            if masks != previous:
                self.input(masks)
                previous = masks
            self.host.step(False, False, False)
        return self.host.metadata()


def check_pedals(host):
    r = Ride(host, 2)
    require(r.advance((0, 0), 150)["mine"]["step"] == 0, "departed without input")
    host.action(KEYS + RIGHT, True)
    host.action(CANCEL, True)
    require(not r.advance((0, 0))["mine"]["step"], "cancelled departure")
    host.action(KEYS + RIGHT, True)
    require(r.advance((0, 0))["mine"]["step"] == 1, "lost sub-frame departure tap")
    require(r.advance((3, 0))["mine"]["lean"][0] == 0, "ambiguous direction")
    r.advance((LEFT, 0), 5)
    m = r.advance((3, 0))["mine"]
    require(m["press"][0] == 6 and m["lean"][0] == LEFT, "lost held pedal")
    require(r.advance((RIGHT, 0))["mine"]["press"][0] == 1, "reused opposite charge")
    host.action(CANCEL, True)
    require(not r.advance((0, 0))["mine"]["press"][0], "stale cancelled charge")

    # Reach the threshold on exactly the same tick as the jump, in both seat orders.
    for seat, held in enumerate(((0, RIGHT), (LEFT, 0))):
        for primed, together in ((4, False), (5, False), (6, True)):
            r = Ride(host, 2)
            r.advance(held, primed)
            keys = [k | JUMP if i == seat or together else k for i, k in enumerate(held)]
            m = r.advance(keys)["mine"]
            expected = (1 << (1-seat)) if primed == 5 else 0
            require(m["source"][seat] == expected, ("same-step assist", seat, primed, together))
            require(not m["lean"][seat] and (not together or not any(m["lean"])), "jump priority")

    r = Ride(host, 2)
    r.advance((0, RIGHT), 6)
    r.advance((JUMP, RIGHT), 8)
    host.action(PAUSE, True)
    paused = host.metadata()
    require(paused["phase"] == "paused" and not any(paused["mine"]["press"]), "pause pedal")
    require(r.advance((), 120)["state_hash"] == paused["state_hash"], "pause drift")
    host.action(PAUSE, True)
    apex = r.advance((JUMP, 0), 8)
    require(apex["mine"]["source"][0] == 2 and apex["players"][0]["y"] == 255, "lost arc")
    landed = r.advance((JUMP, 0), 30)
    require(landed["players"][0]["y"] == 345 and not any(landed["mine"]["source"]), "held repeat")
    r.advance((0, 0))
    require(r.advance((JUMP, 0))["mine"]["air"][0] == 30, "fresh jump ignored")


def check_windows(host):
    route = frames(2, 1)
    for offset in range(-9, 10):
        sample = list(route[:153])
        sample[144 + offset - 1] = (0, 0)
        state = Ride(host, 2).replay(sample)
        require(state["mine"]["beam"] == int(abs(offset) <= 8), ("beam", offset))
    for center in (198, 306):  # first low canopy and first high rock
        for offset in range(-31, -6):
            sample = list(route[:center])
            for t in range(center-31, center):
                sample[t-1] = (JUMP if t == center+offset else 0, route[t-1][1])
            state = Ride(host, 2).replay(sample)
            require(state["mine"]["rock"] == int(not -30 <= offset <= -8), ("rock", center, offset))
            require(not state["mine"]["roof"], ("unexpected boost", offset))
    for cancel in (False, True):
        r = Ride(host, 2)
        r.replay(route[:275])
        # Jump on the first cue, before P2 has even begun to lean.
        m = r.advance((JUMP, 0))["mine"]
        require(not any(m["air"]) and m["due"] == 30, "premature launch")
        if cancel:
            host.action(CANCEL, True)
        m = r.advance((0, RIGHT), 8)["mine"]
        require(m["air"][0] == (0 if cancel else 30) and m["source"][0] == (0 if cancel else 2),
                "lost early tap, stale cancellation, or sampled the pedal too early")


def check_route(host, count):
    r = Ride(host, count)
    elapsed = 0
    for section, length in LENGTHS.items():
        route = frames(count, section)
        end = 144 + (length+count-2)*54 + 24
        require(len(route) == end, ("exit", count, section))
        for t, keys in enumerate(route, 1):
            s = r.advance(keys)
            m = s["mine"]
            win = section == 3 and t == end
            elapsed += 1
            require((m["section"], m["step"], s["elapsed"]) == (section, t, elapsed), (count, section, t, s))
            if section > 1 and t == 1:
                require(not any(p["keys"] for p in s["players"]) and not any(m["press"] + m["air"]),
                        "input leaked across sections")
            require(s["phase"] == ("won" if win else "playing"), ("early exit", section, t, s))
            if m["due"] == 15:
                require(tuple(JUMP if a == 3 else a for a in m["action"]) == keys, ("cue", count, t))
            if m["due"] == 0:
                for i, action in enumerate(m["action"]):
                    if action in (3, 4):
                        require(s["players"][i]["y"] == (255 if action == 4 else 303), ("apex", i, t))
                        require(bool(m["source"][i]) == (action == 4), ("boost", i, t))
                if section == 2 and count == 6 and t in (414, 468):
                    want = [2,0,0,0,40,0] if t == 414 else [0,5,0,0,0,16]
                    require(m["source"] == want, ("handoff", t, m))
    require(s["ready"] == (1 << count)-1 and s["cleared"] & (1 << 10), "missing arrival")

    # Remove exactly one jump. No car can pass a rock on another rider's input.
    for section, length in LENGTHS.items():
        route = frames(count, section)
        for i in range(count):
            for tile in range(1, length, 2):
                center = 144 + 54*(tile+i)
                sample = list(route[:center])
                for j in range(center-16, center):
                    sample[j] = route[j][:i] + (0,) + route[j][i+1:]
                state = Ride(host, count, section).replay(sample)
                require(state["mine"]["rock"] == 1 << i, ("skipped jump", section, count, i, tile))


def check_retries(host, count):
    r = Ride(host, count)
    host.action(20+count-1, True)
    elapsed = 0
    # Impact step, rock victims, canopy victims and the source of the error.
    cases = [(198, 0, 1, 2), (414, 1, 4 if count > 2 else 0, 2),
             (144 + (6+count)*54, 1 << (count-1), 0, 1 << (count-2))]
    for section, (center, rock, roof, blame) in enumerate(cases, 1):
        failed = frames(count, section, wrong=True)
        require(len(failed) == center+30, ("impact time", section))
        state = r.replay(failed[:center])
        impact_tick = state["tick"]
        for delay in range(96):
            m = state["mine"]
            require((m["section"], m["step"], state["retry"]) == (section, center, 96-delay),
                    ("impact freeze", section, delay, m))
            hits = (m["beam"], m["rock"], m["roof"], m["blame"])
            require(hits == (0, rock, roof, blame), ("wrong pedal", count, section, hits))
            # Try to hold down jump and a direction throughout the freeze.
            state = r.advance(failed[center+delay] if delay < 30 else (JUMP | RIGHT,)*count)
        require(state["tick"] == impact_tick and state["elapsed"] == elapsed and state["active"] == count-1,
                ("wrong restart clocks or seat", section, state))
        state = r.advance((), 12)
        m = state["mine"]
        require(m["section"] == section and not m["step"] and state["phase"] == "playing",
                ("wrong checkpoint", section, state))
        require(not any(p["keys"] for p in state["players"]) and not any(m["air"] + m["press"]),
                "stale keys after retry")
        state = r.replay(frames(count, section))
        elapsed += 144 + (LENGTHS[section]+count-2)*54 + 24
    require(state["phase"] == "won", "failed to finish after three retries")

    # R restarts from the very first lamp, even during the final stretch.
    r = Ride(host, count, 3)
    r.replay(frames(count, 3)[:187])
    host.action(RESET, True)
    s = r.advance((), 10)
    require(s["mine"]["section"] == 1 and not s["mine"]["step"] and not any(s["mine"]["air"]),
            "R retained checkpoint or input")

    r = Ride(host, count)
    retries = []
    for keys, _ in script(count):
        s = r.advance(keys)
        if s["retry"] == 96:
            retries.append((s["mine"]["section"], s["mine"]["step"]))
    require(s["phase"] == "won" and retries == [(2, 414)], ("demo", count, retries))


def check_reversals(host, count, section):
    """Flip exactly one of the route's pedals, leaving every jump on time."""
    route = frames(count, section)
    impacts = []
    length = LENGTHS[section]
    for beat in range(1, count+length):
        center = 144 + (beat-1)*54
        for i, key in enumerate(route[center-16]):
            if key not in (LEFT, RIGHT):
                continue
            sample = list(route[:center])
            for j in range(center-29, center):
                row = route[j]
                sample[j] = row[:i] + (LEFT + RIGHT - key,) + row[i+1:]
            m = Ride(host, count, section).replay(sample)["mine"]
            require(not m["beam"] and m["step"] == center, ("duck direction", beat, i))
            if m["rock"] or m["roof"]:
                impacts.append((beat, i+1, m["rock"], m["roof"]))
    doubles = [row for row in impacts if row[2] and row[3]]
    if count == 2:
        require(len(impacts) == length-1 and not doubles, impacts)
    else:
        expected = {1: [(4,2,1,4)], 2: [(6,2,1,4), (7,5,32,8)],
                    3: [(4,2,1,4), (8,2,1,4), (9,5,32,8)]}
        require(len(impacts) == (11,12,21)[section-1] and doubles == expected[section], impacts)
    print(f"{count}P section {section}: {len(impacts)}/{count*((length+1)//2)} reversed pedals "
          f"caused collisions, {len(doubles)} double impacts")


def check_mine(host):
    check_pedals(host)
    check_windows(host)
    for count in range(2, 7):
        check_route(host, count)
        check_retries(host, count)
    for count in (2, 6):
        for section in LENGTHS:
            check_reversals(host, count, section)
    # A last-second correction cannot change a launched car or the source of its miss.
    launch = frames(6, 2, wrong=True)[:399] + frames(6, 2)[399:414]
    m = Ride(host, 6, 2).replay(launch)["mine"]
    require((m["rock"], m["roof"], m["blame"]) == (1, 4, 2), "rewritten launch")
    # One helper can cover a teammate pressing outwards on the other side.
    route = list(frames(6, 2))
    for t in range(386, 429):
        route[t-1] = route[t-1][:-1] + (LEFT,)
    r = Ride(host, 6, 2)
    require(r.replay(route[:414])["mine"]["source"][4] == 8, "missing backup")
    r.replay(route[414:])
    require(r.replay(frames(6, 3))["phase"] == "won", "alternate solution")
    print("3-3 OK: 2-6 seats, 180 omitted jumps, beam and jump windows, simultaneous pedals,"
          " pause, handoffs, double impact, alternate assist, checkpoints and retry")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            check_mine(runtime)
        finally:
            runtime.close()
