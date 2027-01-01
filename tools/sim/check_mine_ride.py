#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Offline 3-3 regressions. Feed only controller actions to the native host."""

import tempfile
from pathlib import Path

from duo import GenericHostRuntime, PROJECT
from mine_demo import frames, script

LEFT, RIGHT, JUMP = 1, 2, 4
PAUSE, RESET, COUNT, KEYS, ROOM, CANCEL, PRACTICE = 3, 4, 10, 32, 93, 120, 145
LENGTHS = {1: 5, 2: 7, 3: 9}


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
            (6, 1 << middle[0], 1 << middle[2] if count > 2 else 0, 1 << middle[1]),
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
    for offset in range(-9, 10):
        sample = list(route[:153])
        sample[144 + offset - 1] = (0, 0)
        state = Ride(host, 2).replay(sample)
        require(state["mine"]["beam"] == int(abs(offset) <= 8), ("beam", offset))
    for center in (198, 306):  # first low canopy and first high rock
        for offset in range(-45, -6):
            sample = list(route[:center])
            for t in range(center-45, center):
                sample[t-1] = (JUMP if t == center+offset else 0, route[t-1][1])
            state = Ride(host, 2).replay(sample)
            require(state["mine"]["rock"] == int(offset > -8), ("rock", center, offset))
            require(state["mine"]["late_jump"] == int(offset > -8), ("late tap", center, offset))
            require(not state["mine"]["roof"], ("unexpected boost", offset))
        # The previous beam owns its very last tick. Jump must not bypass it.
        state = Ride(host, 2).replay(route[:center-47] + ((JUMP, 0),))
        require(state["mine"]["beam"] == 1, ("cut previous beam short", center))
        require(state["mine"]["early_jump"] == 1, ("early tap", center))
    for cancel in (False, True):
        r = Ride(host, 2)
        r.replay(route[:260])
        # Jump on the first cue, before P2 has even begun to lean.
        m = r.advance((JUMP, 0))["mine"]
        require(m["air"] == [0, 6] and m["due"] == m["cue"] == 45 and m["queued"] == [1, 0],
                ("P1 should buffer while P2 is landing", m))
        if cancel:
            host.action(CANCEL, True)
        r.advance((0, 0), 17)
        m = r.advance((0, RIGHT), 6)["mine"]
        require(not any(m["queued"]) and m["air"][0] == (0 if cancel else 30)
                and m["source"][0] == (0 if cancel else 2),
                "lost early tap, stale cancellation, or sampled the pedal too early")
    # With delayed input P2 may still be priming the spring when P1's early
    # tap would launch. The last useful press starts 20 ticks before centre.
    for lead in range(27, 18, -1):
        r = Ride(host, 2)
        r.replay(route[:265])
        r.advance((JUMP, 0))
        r.advance((0, 0), 39-lead)
        m = r.advance((0, RIGHT), lead-15+1)["mine"]
        require(m["due"] == 15 and m["source"][0] == (2 if lead>=20 else 0),
                ("delayed pedal", lead, m))
        hit = r.advance((0, RIGHT), 15)["mine"]
        require(hit["rock"] == int(lead<20), ("unearned boost", lead, hit))


def check_visual_taps(host):
    """Tap as the cart nose reaches each kind of stone in the solo exercise."""
    for center, peak in ((198, 42), (306, 90)):
        ride = Ride(host, 2)
        host.action(PRACTICE, True)
        ride.replay([(keys[0],) for keys in frames(2, 1)[:center-41]])
        host.action(KEYS + JUMP, True)
        host.action(KEYS, True)
        m = ride.advance(())["mine"]
        require(m["due"] == 40 and m["queued"][0] and not m["air"][0], ("tap", center))
        s = ride.advance((), 40)
        require(not s["retry"] and s["players"][0]["y"] == 345-peak, ("early landing", center))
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
        end = 144 + (length+count-2)*54 + 24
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
                if section == 2 and count == 6 and t in (414, 468):
                    want = [0,0,0,20,0,1] if t == 414 else [34,0,0,0,8,0]
                    require(m["source"] == want, ("handoff", t, m))
    require(s["ready"] == (1 << count)-1 and s["cleared"] & (1 << 10), "missing arrival")
    # From releasing the last pedal (+14) to leaving the stretch (+24),
    # then waiting for the next pedal (144-28). A car that drops one slot
    # sees exactly 'count' extra beats across the two stretches combined.
    # Measure uninterrupted zero input across checkpoints, not per section.
    gap = (24-14) + (144-28-1) + 54*count
    require(longest == [gap]*count and gap < 8*60, ("neutral ticks", count, longest))
    print(f"3-3 {count}P longest neutral ticks per seat {longest}")

    # Every player has to help an end car. Delaying the pedal still clears
    # their own beam, but misses the neighbour's instant of takeoff.
    require(set(required) == set(range(count)), ("unneeded player", count, required))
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
            for tile in range(1, length, 2):
                center = 144 + 54*(tile+expected_order(count, section).index(i))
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
        center = 144 + 54*(beat-1)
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
        elapsed += 144 + (LENGTHS[section]+count-2)*54 + 24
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
        expected = {1: [(4,2,1,4)], 2: [(6,1,32,2), (7,4,16,4)],
                    3: [(4,6,16,1), (8,6,16,1), (9,3,8,2)]}
        require(len(impacts) == (11,12,21)[section-1] and doubles == expected[section], impacts)
    print(f"{count}P section {section}: {len(impacts)}/{count*((length+1)//2)} reversed pedals "
          f"caused collisions, {len(doubles)} double impacts")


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
        for _ in range(136):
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
    require(r.advance((LEFT,), 83)["mine"]["step"] == 153, "practice cadence")
    # Frame 204 doesn't advance the game, but a tap on it must still count.
    require(r.advance((JUMP,))["mine"]["step"] == 153, "skipped frame")
    require(r.advance((0,))["mine"]["queued"][0], "slow play swallowed tap")
    host.action(speed, True)
    m = r.advance((0,), 44)["mine"]
    require(not m["slow"] and m["step"] == 198 and m["air"][0] and not m["rock"], "resume")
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
    launch = frames(6, 2, wrong=True)[:399] + frames(6, 2)[399:414]
    m = Ride(host, 6, 2).replay(launch)["mine"]
    require((m["rock"], m["roof"], m["blame"]) == (32, 2, 1), "rewritten launch")
    # P3 alone can cover P4 if the new tail (P5) presses outwards.
    route = list(frames(6, 2))
    for t in range(386, 429):
        route[t-1] = route[t-1][:4] + (LEFT,) + route[t-1][5:]
    r = Ride(host, 6, 2)
    require(r.replay(route[:414])["mine"]["source"][3] == 4, "missing backup")
    r.replay(route[414:])
    require(r.replay(frames(6, 3))["phase"] == "won", "alternate solution")
    print("3-3 OK: 2-6 seats, 20 solo runs, 20 required assists, 180 omitted jumps, rotation, beam and jump windows,"
          " pause, handoffs, double impact, alternate assist, checkpoints and retry")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            check_mine(runtime)
        finally:
            runtime.close()
