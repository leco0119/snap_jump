#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Offline 3-3 regressions. Feed only controller actions to the native host."""

import tempfile
from pathlib import Path

from duo import GenericHostRuntime, PROJECT
from mine_demo import frames, script, centre, interval

LEFT, RIGHT, JUMP = 1, 2, 4
PAUSE, RESET, COUNT, KEYS, ROOM, CANCEL, PRACTICE = 3, 4, 10, 32, 93, 120, 145
LENGTHS = {1: 3, 2: 3, 3: 9}


def require(ok, why):
    if not ok:
        raise AssertionError(why)


def expected_order(count, section):
    """Build the physical lineup independently of the demo and game formulas."""
    cars = list(range(count))
    for _ in range(section - 1):
        cars.insert(0, cars.pop())
    return cars


def expected_impacts(count):
    """Beat, rock, canopy and culprit masks for the three deliberate faults."""
    middle = expected_order(count, 2)
    last = expected_order(count, 3)
    return [(2, 0, 1, 2),
            (2, 1 << middle[0], 0, 1 << middle[1]),
            (count+7, 1 << last[-1], 0, 1 << last[-2])]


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
    first = centre(2, 11, 1)
    for offset in range(-9, 10):
        sample = list(route[:first+9])
        sample[first+offset-1] = (0, 0)
        state = Ride(host, 2).replay(sample)
        require(state["mine"]["beam"] == int(abs(offset) <= 8), ("beam", offset))
    # P1 leads the first stretch. After the rotation, P2 leads the high jump.
    for section in (1, 2):
        route = frames(2, section)
        center = centre(2, 11, section, 1)
        cue = interval(2, 11, section)-9
        rider = section - 1
        for offset in range(-cue, -6):
            sample = list(route[:center])
            for t in range(center-cue, center):
                row = list(route[t-1])
                row[rider] = JUMP if t == center+offset else 0
                sample[t-1] = tuple(row)
            m = Ride(host, 2, section).replay(sample)["mine"]
            require(m["rock"] == (1 << rider if offset > -8 else 0), ("rock", section, offset))
            require(m["late_jump"] == m["rock"] and not m["roof"], ("timing", section, offset))
        early = tuple(JUMP if i == rider else 0 for i in range(2))
        m = Ride(host, 2, section).replay(route[:center-cue-2] + (early,))["mine"]
        require(m["early_jump"] == m["beam"] == 1 << rider, "cut previous beam short")
    for cancel in (False, True):
        r = Ride(host, 2, 2)
        r.replay(route[:center-cue-1])
        m = r.advance((0, JUMP))["mine"]
        require(m["due"] == m["cue"] == cue and m["queued"] == [0, 1], ("buffer", m))
        if cancel:
            host.action(CANCEL+1, True)
        r.advance((0, 0), cue-28)
        m = r.advance((RIGHT, 0), 6)["mine"]
        require(not any(m["queued"]) and m["air"][1] == (0 if cancel else 30)
                and m["source"][1] == (0 if cancel else 1), "lost tap or stale cancellation")
    # The pedal must still charge in time, even with a generous tap window.
    for lead in range(27, 18, -1):
        r = Ride(host, 2, 2)
        r.replay(route[:center-41])
        r.advance((0, JUMP))
        r.advance((0, 0), 39-lead)
        m = r.advance((RIGHT, 0), lead-15+1)["mine"]
        require(m["due"] == 15 and m["source"][1] == (1 if lead>=20 else 0),
                ("delayed pedal", lead, m))
        require(r.advance((RIGHT, 0), 15)["mine"]["rock"] == (2 if lead<20 else 0), "unearned boost")


def check_visual_taps(host):
    """Tap on the first painted cue, including after the second rotation."""
    for index, peak in ((1, 42), (7, 90)):
        ride = Ride(host, 2)
        host.action(PRACTICE, True)
        for section in (1, 2):
            ride.replay([(keys[0],) for keys in frames(2, section)])
        cue = interval(2, 11, 3)-9
        center = centre(2, 11, 3, index)
        ride.replay([(keys[0],) for keys in frames(2, 3)[:center-cue-1]])
        host.action(KEYS + JUMP, True)
        host.action(KEYS, True)
        m = ride.advance(())["mine"]
        require(m["due"] == cue and m["queued"][0] and not m["air"][0], ("tap", center))
        state = ride.advance((), cue)
        require(not state["retry"] and state["players"][0]["y"] == 345-peak, ("early landing", center))
        require(ride.advance((), 8)["mine"]["air"][0], ("landed on stone", center))
        require(not ride.advance((), 7)["mine"]["air"][0], ("late handoff", center))


def check_route(host, count):
    r = Ride(host, count)
    elapsed = 0
    quiet, longest = [0]*count, [0]*count
    required = {}
    for section, length in LENGTHS.items():
        order = expected_order(count, section)
        route = frames(count, section)
        end = centre(count, 11, section, length+count-2) + 24
        require(len(route) == end, ("exit", count, section))
        for t, keys in enumerate(route, 1):
            s = r.advance(keys)
            m = s["mine"]
            win = section == 3 and t == end
            elapsed += 1
            for i, player in enumerate(s["players"]):
                quiet[i] = 0 if player["keys"] else quiet[i]+1
                longest[i] = max(longest[i], quiet[i])
            require((m["section"], m["step"], s["elapsed"]) == (section, t, elapsed), (count, section, t, s))
            if section > 1 and t == 1:
                require(not any(p["keys"] for p in s["players"]) and not any(m["press"] + m["air"]),
                        "input leaked across sections")
            require(s["phase"] == ("won" if win else "playing"), ("early exit", section, t, s))
            require(m["order"] == order and [s["players"][i]["x"] for i in order] ==
                    [330-54*pos for pos in range(count)], ("train order", count, section, t))
            require(m["rotating"] == (section > 1 and t < 72), ("hoist", section, t))
            if m["due"] == 15:
                require(tuple(JUMP if a == 3 else a for a in m["action"]) == keys, ("cue", count, t))
            if m["due"] == 0:
                for i, action in enumerate(m["action"]):
                    if action in (3, 4):
                        require(s["players"][i]["y"] == (255 if action == 4 else 303), ("apex", i, t))
                        require(bool(m["source"][i]) == (action == 4), ("boost", i, t))
                for end_car, helper in [(order[0], order[1]), (order[-1], order[-2])]:
                    if m["action"][end_car] == 4:
                        require(m["source"][end_car] == 1 << helper, ("end assist", section, t))
                        required[helper] = section, t, end_car
                require(sum(a >= 3 for a in m["action"]) <= 1, "simultaneous jumpers")
                require(sum(bool(a) for a in m["action"]) <= 3, "crowded track")
    require(s["ready"] == (1 << count)-1 and s["cleared"] & (1 << 10), "missing arrival")
    gap = 10 + (centre(count, 11, 1)-29) + interval(count, 11, 1)*count
    require(max(longest) <= gap, ("neutral ticks", count, longest))
    print(f"3-3 {count}P longest neutral ticks per seat {longest}")
    # Both high groups need their end-car helpers. All other seats must
    # withhold pressure on at least one canopy, covered by check_reversals.
    expected = {expected_order(count, s)[pos] for s in (2,3) for pos in (1,-2)}
    require(set(required) == expected, ("missing end assist", count, required))
    for i, (section, center, victim) in required.items():
        sample = list(frames(count, section)[:center])
        for j in range(center-29, center-11):
            sample[j] = sample[j][:i] + (0,) + sample[j][i+1:]
        m = Ride(host, count, section).replay(sample)["mine"]
        require(m["rock"] == 1 << victim and not (m["beam"] | m["roof"]),
                ("missing assist", count, section, i, victim))

    # Remove exactly one jump. No car can pass a rock on another rider's input.
    for section, length in LENGTHS.items():
        route = frames(count, section)
        for i in range(count):
            for tile in ([1, 7] if section == 3 else [1]):
                center = centre(count, 11, section, tile+expected_order(count, section).index(i))
                sample = list(route[:center])
                for j in range(center-16, center):
                    sample[j] = route[j][:i] + (0,) + route[j][i+1:]
                state = Ride(host, count, section).replay(sample)
                require(state["mine"]["rock"] == 1 << i, ("skipped jump", section, count, i, tile))


def check_retries(host, count):
    r = Ride(host, count)
    host.action(20+count-1, True)
    elapsed = 0
    for section, (beat, rock, roof, blame) in enumerate(expected_impacts(count), 1):
        center = centre(count, 11, section, beat-1)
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
        route = frames(count, section)
        restarted = r.replay(route[:36])["mine"]
        require(not restarted["rotating"] and restarted["order"] == m["order"] ==
                expected_order(count, section), ("repeat rotation", section))
        state = r.replay(route[36:])
        elapsed += centre(count, 11, section, LENGTHS[section]+count-2) + 24
    require(state["phase"] == "won", "failed to finish after three retries")

    # R restarts from the very first lamp, even during the final stretch.
    r = Ride(host, count, 3)
    r.replay(frames(count, 3)[:187])
    host.action(RESET, True)
    s = r.advance((), 10)
    require(s["mine"]["section"] == 1 and not s["mine"]["step"] and not any(s["mine"]["air"])
            and s["mine"]["order"] == list(range(count)) and not s["mine"]["rotating"],
            "R retained checkpoint or input")

    r = Ride(host, count)
    retries = []
    for keys, _ in script(count):
        s = r.advance(keys)
        if s["retry"] == 96:
            retries.append((s["mine"]["section"], s["mine"]["step"]))
    require(s["phase"] == "won" and retries == [(2, centre(count, 11, 2, 1))], ("demo", count, retries))


def check_reversals(host, count, section):
    """Flip exactly one of the route's pedals, leaving every jump on time."""
    route = frames(count, section)
    impacts = []
    length = LENGTHS[section]
    for beat in range(1, count+length):
        center = centre(count, 11, section, beat-1)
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
    # At a canopy either neighbour can over-boost. At a rock, the
    # redundant middle helpers can cover a reversal, but the ends cannot.
    expected = {1: 2*(count-1), 2: 2, 3: 2*count}
    require(len(impacts) == expected[section] and not doubles, impacts)
    print(f"{count}P section {section}: {len(impacts)} consequential reversals, no double impacts")


def check_practice(host):
    """A single controller drives one hat. Other carts still need its help."""
    for count in range(2, 7):
        host.action(COUNT + count, True)
        for seat in range(count):
            host.action(PRACTICE, True)
            host.action(20+seat, True)
            state = host.metadata()
            require(state["mine"]["practice"] and state["active"] == seat, "practice seat")
            host.action(KEYS+8*seat+RIGHT, True)
            host.action(KEYS+8*seat, True)
            for section in LENGTHS:
                old = None
                for masks in frames(count, section):
                    if masks[seat] != old:
                        old = masks[seat]
                        host.action(KEYS+8*seat+old, True)
                    host.step(False, False, False)
                state = host.metadata()
                require(state["mine"]["section"] == section and not state["retry"] and
                        state["active"] == seat, ("practice handoff", count, seat, section, state))
            require(state["phase"] == "won" and not state["cleared"], "practice mark")
        host.action(RESET, True)
        host.action(KEYS+RIGHT, True)
        host.action(KEYS, True)
        for _ in range(centre(count, 11, 1)-8):
            host.step(False, False, False)
        state = host.metadata()
        require(state["mine"]["practice"] and state["mine"]["beam"] == 1, "autoplayed P1")
        for _ in range(96):
            host.step(False, False, False)
        require(not host.metadata()["mine"]["step"], "auto restart")
        host.action(ROOM, True)
        require(not host.metadata()["mine"]["practice"], "practice leaked into manual play")


def check_slow_practice(host):
    speed = 152
    r = Ride(host, 2)
    host.action(PRACTICE, True)
    host.action(speed, True)
    m = r.advance((LEFT,), 120)["mine"]
    require(m["slow"] and m["step"] == 90 and m["next"] == [3, LEFT], "slow preview")
    first_cue = centre(2, 11, 1) + 9
    require(r.advance((LEFT,), 147)["mine"]["step"] == first_cue, "slow approach")
    # 201 is a multiple of three, so the next frame is a skipped frame.
    require(r.advance((JUMP,))["mine"]["step"] == first_cue, "skipped frame")
    require(r.advance((0,))["mine"]["queued"][0], "slow play swallowed tap")
    host.action(speed, True)
    center = centre(2, 11, 1, 1)
    m = r.advance((0,), center-first_cue-1)["mine"]
    require(not m["slow"] and m["step"] == center and m["air"][0] and not m["rock"], "resume")
    host.action(speed, True)
    host.action(ROOM, True)
    host.action(speed, True)
    m = r.advance((LEFT, 0), 120)["mine"]
    require(not m["slow"] and not m["practice"] and m["step"] == 120, "manual speed")


def check_mine(host):
    check_practice(host)
    check_slow_practice(host)
    check_pedals(host)
    check_windows(host)
    check_visual_taps(host)
    for count in range(2, 7):
        check_route(host, count)
        check_retries(host, count)
    for count in (2, 6):
        for section in LENGTHS:
            check_reversals(host, count, section)
    # A last-second correction cannot change a launched car or the source of its miss.
    center = centre(6, 11, 2, 1)
    launch = frames(6, 2, wrong=True)[:center-15] + frames(6, 2)[center-15:center]
    m = Ride(host, 6, 2).replay(launch)["mine"]
    require((m["rock"], m["roof"], m["blame"]) == (32, 0, 1), "rewritten launch")
    # P3 can cover P4 if the tail (P5) presses outwards.
    route = list(frames(6, 2))
    center = centre(6, 11, 2, 5)
    for t in range(center-28, center+15):
        route[t-1] = route[t-1][:4] + (LEFT,) + route[t-1][5:]
    r = Ride(host, 6, 2)
    require(r.replay(route[:center])["mine"]["source"][3] == 4, "missing backup")
    r.replay(route[center:])
    require(r.replay(frames(6, 3))["phase"] == "won", "alternate solution")
    print("3-3 OK: 2-6 seats, 20 solo runs, 80 omitted jumps, rotation, cues, pause, assists and retry")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            check_mine(runtime)
        finally:
            runtime.close()
