#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Audit 3-3 one beat at a time. Use --csv PATH to save the seat-by-seat evidence."""

import argparse
import csv
import os
import tempfile
from collections import Counter
from pathlib import Path

from check_mine_ride import LEFT, RIGHT, LENGTHS, Ride, expected_order, require
from duo import PROJECT, GenericHostRuntime
from duo_codec import Codec
from mine_demo import centre, interval, frames


# Count only edge-car jumps where exactly one neighbour can help. Middle
# cars can have a backup and cannot be credited for this responsibility.
def sole_assists(n):
    counts = [0]*n
    for section in (2, 3):
        cars = expected_order(n, section)
        counts[cars[1]] += 1
        counts[cars[-2]] += 1
    return counts


def seats(indices):
    return " ".join(str(i+1) for i in indices)


def screenshot(host, name):
    if output := os.environ.get("MINE_SHOTS"):
        path = Path(output)
        path.mkdir(exist_ok=True, parents=True)
        (path / f"roles-{name}.png").write_bytes(host.frame())


def check_lineup(ride, codec, count, section, route):
    """The local badge changes at the first cue, never hides its opening tick."""
    host = ride.host

    def badge(state):
        pitch = 46 if count == 6 else 54
        lead = 330 if count <= 4 else (480+(count-1)*pitch)//2
        x = lead-state["mine"]["order"].index(state["active"])*pitch
        pixels, width, _ = host.snapshot_rgb565()
        return b"".join(pixels[2*(y*width+x-18):2*(y*width+x+18)] for y in range(18, 75))

    lift = ride.replay(route[:36])
    m = lift["mine"]
    require(m["rotating"] and m["order"] == expected_order(count, section), "hoist")
    lineup = badge(lift)
    if count in (2, 6):
        screenshot(host, f"{count}p-s{section}-hoist")
    first = centre(count, 11, section)
    cue = first-m["cue"]
    require(badge(ride.replay(route[36:cue-1])) == lineup, "lineup vanished before the cue")
    state = ride.replay(route[cue-1:cue])
    require(state["mine"]["due"] == m["cue"] and badge(state) != lineup, "lineup covered the cue")
    if count in (2, 6):
        screenshot(host, f"{count}p-s{section}-cue")
    clean = codec.pack_bytes()
    # Miss the first beam, wait for the checkpoint, then launch without the lift.
    idle = (0,)*count
    crash = ride.advance(idle, first-8-cue)
    require(crash["retry"] and crash["mine"]["beam"], "expected first beam collision")
    restart = ride.advance(idle, crash["retry"])
    require(not restart["mine"]["step"] and badge(restart) == lineup, "missing retry lineup")
    if count in (2, 6):
        screenshot(host, f"{count}p-s{section}-retry")
    moving = ride.replay(route[:36])
    require(not moving["mine"]["rotating"] and badge(moving) == lineup, "wrong retry handoff")
    codec.load(clean)
    return cue


def reverse_pedal(ride, codec, before, sample, seat, action):
    """Change only one direction, preserving the beam, taps and every other pedal."""
    codec.load(before)
    opposite = LEFT + RIGHT - action
    result = ride.replay(row[:seat] + (opposite,) + row[seat+1:] for row in sample)
    m = result["mine"]
    require(not m["beam"] and not m["due"], ("lost the beam", seat, m))
    return m["rock"], m["roof"]


def audit(host, count):
    ride = Ride(host, count)
    codec = Codec(host)
    rows, sole_counts, totals = [], [0]*count, Counter()
    last_help = {}
    for section, length in LENGTHS.items():
        route = frames(count, section)
        previous, pedal, help_dir = None, {}, {}
        cursor = check_lineup(ride, codec, count, section, route) if section > 1 else 0
        for beat in range(1, count+length):
            center = centre(count, 11, section, beat-1)
            # Demo pedals begin 28 ticks before contact. Branch just before
            # those inputs and return to the clean snapshot after each beat.
            start = center-29
            ride.replay(route[cursor:start])
            before = codec.pack_bytes()
            sample = route[start:center]
            state = ride.replay(sample)
            cursor = center
            clean = codec.pack_bytes()
            m = state["mine"]
            cars, actions = m["order"], m["action"]
            require(not state["retry"] and not m["practice"] and m["interval"] == interval(count, 11, section)
                    and cars == expected_order(count, section) and m["beat"] == beat and not m["due"],
                    ("wrong beat", count, section, beat, m))
            changed = [i for i in cars if previous is None or previous[i] != actions[i]]
            previous = actions
            solo, choices, doubles, turns, carried = [], [], [], [], []
            faults = {}
            if count in (3, 6) and (section, beat) == (2, 2):
                screenshot(host, f"{count}p-middle")
            for pos, i in enumerate(cars):
                action = actions[i]
                if action not in (LEFT, RIGHT):
                    continue
                if i in pedal and pedal[i] != action:
                    turns.append(i)
                pedal[i] = action
                near = [cars[p] for p in (pos-1, pos+1) if 0 <= p < count]
                high = [j for j in near if actions[j] == 4]
                low = [j for j in near if actions[j] == 3]
                if not high and not low:
                    continue
                rock, roof = reverse_pedal(ride, codec, before, sample, i, action)
                faults[i] = rock, roof
                if i not in help_dir and i in last_help and last_help[i] != action and (rock or roof):
                    carried.append(i)
                help_dir[i] = action
                if high and low:
                    choices.append(f"{i+1}>{high[0]+1}/{low[0]+1}")
                    require(roof == 1 << low[0], ("wrong canopy", section, beat, i))
                    if rock:
                        require(rock == 1 << high[0], ("wrong rock", section, beat, i))
                        doubles.append(i)
                if count in (3, 6) and (section, beat, i) == (2, 2, 0):
                    require((rock, roof) == (1 << (count-1), 0), "isolated reversal")
                    screenshot(host, f"{count}p-middle-reversed")
            codec.load(clean)
            # Only a train end has no second neighbour. Check both the
            # observed source and the actual outcome of reversing it.
            for rider, helper in ((cars[0], cars[1]), (cars[-1], cars[-2])):
                if actions[rider] != 4:
                    continue
                require(m["source"][rider] == 1 << helper and faults[helper][0] == 1 << rider,
                        ("unproven sole assist", count, section, beat, rider, helper))
                solo.append(f"{helper+1}>{rider+1}")
                sole_counts[helper] += 1
            buffer = "approach" if beat == 1 else "exit" if beat == count+length-1 else ""
            if not buffer and not any(a >= 3 for a in actions):
                buffer = "breath"
            require(sum(a >= 3 for a in actions) <= 1 and sum(bool(a) for a in actions) <= 3,
                    "overlapping instructions")
            # Same obstacle at a different car is a different assignment.
            candidate = not changed and not buffer
            totals.update(choices=len(choices), doubles=len(doubles), turns=len(turns),
                          carried=len(carried), buffers=int(bool(buffer)), candidates=int(candidate))
            rows.append(dict(players=count, section=section, beat=beat, tick=center,
                             lead_to_tail=seats(cars), by_seat="".join(".LRsH"[a] for a in actions),
                             changed=seats(changed), sole_helper_to_rider=" ".join(solo),
                             middle_to_high_low=" ".join(choices), double_if_reversed=seats(doubles),
                             changed_pedal=seats(turns), old_direction_hits=seats(carried),
                             buffer=buffer, repeat_candidate=int(candidate)))
        last_help = help_dir
        state = ride.replay(route[cursor:])
    require(state["phase"] == "won" and sole_counts == sole_assists(count),
            ("missing sole assist", count, sole_counts))
    require(not totals["candidates"] and totals["buffers"] == 6 + (6-count) and not totals["doubles"], ("recheck repeats", count, totals))
    print(f"3-3 {count}P: {len(rows)} beats, sole assists {sole_counts}, {dict(totals)}")
    return rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--csv", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            report = [row for n in range(2, 7) for row in audit(runtime, n)]
        finally:
            runtime.close()
    if args.csv:
        args.csv.parent.mkdir(parents=True, exist_ok=True)
        with args.csv.open("w", newline="", encoding="utf-8-sig") as out:
            writer = csv.DictWriter(out, fieldnames=report[0])
            writer.writeheader()
            writer.writerows(report)
