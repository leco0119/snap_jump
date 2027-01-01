#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Play 3-1 with ordinary inputs. Use --network for the dual and six-host demos."""

import argparse
import os
import tempfile
from pathlib import Path

from check_mine_ride import COUNT, JUMP, KEYS, PAUSE, RESET, ROOM, require
from duo import GenericHostRuntime, PROJECT
from duo_codec import Codec
from duo_http import FIRST_ACTION, FIRST_LEVEL
from duo_snapshot import snapshot_room
from mine_demo import APPROACH, PITCH, first_script, first_stretch

PRACTICE, SEAT, CLEAR = 146, 20, 1 << 8


def capture(host, name):
    if output := os.environ.get("MINE_SHOTS"):
        path = Path(output)
        path.mkdir(exist_ok=True, parents=True)
        (path / f"rail-{name}.png").write_bytes(host.frame())


def tap(host, seat):
    code = KEYS + 8 * seat
    host.action(code + JUMP, True)
    host.action(code, True)


def step(host, frames=1):
    for _ in range(frames):
        host.step(False, False, False)
    return host.metadata()


def play(host, rows):
    old = None
    for keys, _ in rows:
        if old != keys:
            for i, key in enumerate(keys):
                host.action(KEYS + 8*i + key, True)
            old = keys
        host.step(False, False, False)
    return host.metadata()


def solo(host, count):
    for seat in range(count):
        host.action(PRACTICE, True)
        host.action(SEAT+seat, True)
        host.action(KEYS+8*seat+1, True)
        require(not step(host, 4)["mine"]["step"], "left key launched train")
        tap(host, seat)
        for section, tile in ((1, 0), (2, 0), (2, 2), (3, 0)):
            s = step(host, 850)
            m = s["mine"]
            require(s["active"] == seat and m["waiting"] and m["section"] == section and
                    m["step"] == 144+54*(seat+tile)-38, ("unexpected stop", section, count, seat, m))
            require(step(host, 60)["state_hash"] == s["state_hash"], "practice drifted")
            if section == 1:
                host.action(PAUSE, True)
                require(step(host)["phase"] == "paused", "practice cannot pause")
                host.action(PAUSE, True)
                require(step(host)["mine"]["waiting"], "lost practice prompt")
            tap(host, seat)
        s = step(host, 500)
        require(s["phase"] == "won" and not s["cleared"], ("solo failed", count, seat))


def early_taps(host, count):
    # The tail can tap while the previous car still owns the main cue.
    for seat in range(count):
        center = 144 + 54*seat
        for lead in (54, 46, 45):
            host.action(PRACTICE, True)
            host.action(SEAT+seat, True)
            tap(host, seat)
            step(host, center-lead-1)
            tap(host, seat)
            m = step(host)["mine"]
            require(m["queued"][seat] and not m["air"][seat],
                    ("early tap not buffered", count, seat, lead))
            s = step(host, lead)
            require(not s["retry"] and s["mine"]["step"] == center and s["mine"]["air"][seat],
                    ("buffer missed obstacle", count, seat, lead))


def test_rails(host, count, routes):
    """Jump on each pressure shoe. Preserve seat, reason and checkpoint on wire."""
    codec = Codec(host)
    for section in (2, 3):
        for seat in range(count if section == 2 else count-1):
            host.action(RESET, True)
            for prior in routes[:section-1]:
                play(host, prior)
            center = 144+54*(seat+1)
            rows = routes[section-1]
            play(host, rows[:center-31])
            tap(host, seat)
            s = play(host, rows[center-31:center-30])
            m = s["mine"]
            require(s["retry"] == 96 and m["rail"] == m["rock"] == 1 << seat
                    and not (s["ready"] & (1 << seat)), ("lifted rail", section, count, seat))
            target = (1 << (seat+1)) & ((1 << count)-1)
            previous = 0
            for delay in (0, 11, 12, 24):
                if delay:
                    s = step(host, delay-previous)
                previous = delay
                m = s["mine"]
                require(m["rail_to"] == target and m["rail_lost"] == (target if delay >= 12 else 0)
                        and m["rock"] == 1 << seat and not m["missed"],
                        ("wrong rail consequence", count, section, seat, delay, m))
                codec.load(codec.pack_bytes())
                require(host.metadata() == s, "lost rail failure on wire")
                if count in (2, 6) and seat in (0, 1, count-1) and delay in (0, 12):
                    capture(host, f"{count}p-s{section}-car{seat+1}-off{delay}")
            after = step(host, 100)
            require(after["mine"]["section"] == section and not after["mine"]["step"]
                    and not (after["mine"]["rail_to"] | after["mine"]["rail_lost"]),
                    ("wrong rail restart", section, seat))
            tap(host, 0)
            replay = play(host, rows)
            require(not replay["retry"] and replay["mine"]["step"] == len(rows),
                    "normal route failed after a lifted rail")
    # The former all-in-lockstep solution must now lift a pressure shoe.
    host.action(RESET, True)
    for tick in range(sum(map(len, routes))):
        if tick % 54 == 0:
            for seat in range(count):
                tap(host, seat)
        s = step(host)
        if s["retry"]:
            break
    require(s["retry"] and s["mine"]["rail"] & s["mine"]["rock"],
            ("synchronized jumps bypassed the rail", count, s["mine"]))


def check_follow_taps(host, count, routes):
    """A fresh press during the neighbour's cue must survive our own descent."""
    codec = Codec(host)
    hit, idle = (JUMP,)*count, (0,)*count

    def together(length, ticks):
        return play(host, ((hit if t in ticks else idle, "") for t in range(1, length+1)))

    for section in (2, 3):
        host.action(RESET, True)
        for prior in routes[:section-1]:
            play(host, prior)
        seed = codec.pack_bytes()
        rows = routes[section-1]
        # A held first press must never relaunch. At the second log the
        # normal nine ticks of pre-buffer start *on* the weight rail.
        clean = []
        for t, (keys, _) in enumerate(rows, 1):
            held = 99 <= t < 197 or (section == 2 and t == 198)
            clean.append(((JUMP if held else 0,) + keys[1:], ""))
        s = play(host, clean)
        require(not s["retry"] and s["mine"]["step"] == len(rows),
                ("held jump or legitimate early second tap", count, section))

        for lead in range(40, 55):
            # Every cart taps together once per obstacle. Previously the
            # front cart discarded the second press while still airborne.
            codec.load(seed)
            second = 198-lead
            s = together(second, (144-lead, second))
            m = s["mine"]
            require(m["air"][0] and m["queued"][0] and not s["retry"],
                    ("lost landing press", count, section, lead))
            saved = codec.pack_bytes()
            if lead == 45:
                if count in (2, 6):
                    capture(host, f"{count}p-s{section}-queued")
                host.action(PAUSE, True)
                held = step(host, 30)
                require(held["phase"] == "paused" and held["mine"]["step"] == second and
                        not any(held["mine"]["queued"]), "pause retained landing jump")
                host.action(PAUSE, True)
            codec.load(seed)
            codec.load(saved)
            require(host.metadata()["mine"] == m and codec.pack_bytes() == saved,
                    "pending landing jump lost on restore")
            for i in range(count):
                host.action(KEYS+8*i, True)
            s = step(host, 159-second)
            require(s["mine"]["air"][0] == 30 and not s["mine"]["queued"][0] and
                    not s["retry"], ("no real takeoff at touchdown", count, section, lead))
            s = step(host, 9)
            require(s["retry"] == 96 and s["mine"]["rail"] == s["mine"]["rock"] == 1 and
                    s["mine"]["air"][0] and not s["mine"]["rail_lost"],
                    ("unweighted rail", count, section, lead))
            require(step(host, 12)["mine"]["rail_lost"] == 2, "missing lost follower")

    # Two former shortcuts: restart a shared rhythm at each lamp, or
    # keep tapping at one fixed rate from the very first departure.
    turn = len(routes[0])
    for period, ticks in ((52, {*range(1, turn+1, 52), *range(turn+1, turn+181, 52)}),
                          (55, {1, *range(48-2*count, turn+181, 55)})):
        host.action(RESET, True)
        s = together(turn+180, ticks)
        require(s["retry"] and s["mine"]["rail"] & s["mine"]["rock"],
                ("synchronized rhythm cleared rail", count, period))


def sweep(host, count):
    """Look for wins without one seat ever diverging from the others."""
    lengths = [len(list(first_stretch(count, section))) for section in (1, 2, 3)]
    duration = sum(lengths)
    hit, idle = (JUMP,)*count, (0,)*count

    def check(label, taps):
        host.action(RESET, True)
        taps.add(1)  # Start on the same tick so each trial covers a complete trip.
        s = play(host, ((hit if t in taps else idle, "") for t in range(1, duration+1)))
        require(s["phase"] != "won", ("shared rhythm cleared 3-1", count, label))

    cases = 0
    for period in range(47, 64):
        for offset in range(1, period+1):
            check((period, offset), set(range(offset, duration+1, period)))
            cases += 1
    for lead in range(8, 55):
        hits, start = set(), 0
        for length in lengths:
            hits.update(range(start+APPROACH-lead, start+length+1, PITCH))
            start += length
        check(("beat", lead), hits)
    print(f"3-1 {count}P: {cases} fixed rhythms and 47 synchronized beat offsets blocked", flush=True)


def manual(host, count):
    codec = Codec(host)
    host.action(FIRST_ACTION, True)
    routes = [list(first_stretch(count, i)) for i in (1, 2, 3)]
    jumps = [0]*count
    for section, rows in enumerate(routes, 1):
        for tick, (keys, _) in enumerate(rows, 1):
            for i, key in enumerate(keys):
                host.action(KEYS + 8*i + key + 1, True)  # side pedals must stay folded
            s = step(host)
            m = s["mine"]
            require(s["level"] == FIRST_LEVEL and not s["retry"] and not m["practice"] and
                    not m["rotating"] and (m["section"], m["step"]) == (section, tick) and
                    m["order"] == list(range(count)), ("wrong segment", count, section, tick))
            require(not any(m["press"] + m["lean"] + m["source"]), "unexpected pedal")
            for i, air in enumerate(m["air"]):
                if air == 30:
                    jumps[i] += 1
            if section == 2 and not m["due"]:
                expected = [3 if m["beat"]-i in (1, 3) else 0 for i in range(count)]
                require(m["action"] == expected, ("wrong stagger", m))
            rail = sum(1 << i for i in range(count if section == 2 else count-1)
                       if section > 1 and -8 <= 198+i*54-tick <= 45)
            require(m["rail"] == rail, ("wrong rail cue", section, count, tick))
            require(m["rail_to"] == ((rail << 1) & ((1 << count)-1)) and not m["rail_lost"],
                    ("wrong follower", section, count, tick))
            ready = sum(1 << i for i in range(count)
                        if section == 3 and tick >= 144+i*54+(12 if i == count-1 else 63))
            require(s["ready"] == ready, ("station lights", count, tick))
            packet = codec.pack_bytes()
            codec.load(packet)
            require(host.metadata() == s, ("snapshot mismatch", count, section, tick))
            if count in (2, 6) and rail in (1, 2) and m["due"] in (30, 0):
                capture(host, f"{count}p-s{section}-car{m['beat']-1}-on{m['due']}")
    require(s["phase"] == "won" and s["cleared"] == CLEAR and jumps == [4]*count, "wrong finish")
    host.action(144, True)  # Must not set 3-3 after the first tick.
    for code in (85, 87, ROOM, FIRST_ACTION):
        host.action(code, True)
        codec.load(codec.pack_bytes())
        if code == 85:
            require(host.metadata()["level"] == 10, "3-1 should advance to 3-2")
        require(host.metadata()["cleared"] == CLEAR, "3-1 mark lost on level switch")
    host.action(144, True)
    codec.load(codec.pack_bytes())
    require(host.metadata()["cleared"] == CLEAR | 1024, "3-1 and 3-3 marks overlap")

    for section, rows in enumerate(routes, 1):
        for tile in ([0, 2] if section == 2 else [0]):
            for seat in range(count):
                host.action(RESET, True)
                for prior in routes[:section-1]:
                    play(host, prior)
                center = 144+54*(seat+tile)
                altered = list(rows[:center])
                for t in range(center-16, center):
                    keys, note = rows[t]
                    altered[t] = (keys[:seat]+(0,)+keys[seat+1:], note)
                miss = play(host, altered)
                require(miss["retry"] == 96 and miss["mine"]["rock"] == 1 << seat,
                        ("missed jump", count, section, seat, tile))
                codec.load(codec.pack_bytes())
                reset = step(host, 100)
                require(reset["mine"]["section"] == section and not reset["mine"]["step"],
                        "retry lost the checkpoint")
                tap(host, 0)
                require(step(host)["mine"]["step"] == 1, "failed to restart")
    test_rails(host, count, routes)
    check_follow_taps(host, count, routes)
    print(f"3-1 {count}P: {count} solo runs, {count*4} missed jumps, "
          f"{2*count-1} lifted rails, 30 follow taps, 2 shared rhythms, "
          f"{sum(map(len,routes))} decoded frames, finish and recovery OK",
          flush=True)


def network(count):
    with snapshot_room(0, FIRST_LEVEL, players=count) as room:
        idle = (0,)*count
        for i in range(len(first_script(count))):
            s = room.step(86 if not i else 0, idle)
            require(not s["retry"] and s["level"] == FIRST_LEVEL, ("demo collision", i))
        require(s["phase"] == "won" and s["cleared"] == CLEAR, "incomplete demo")
        room.pump(0.5)
        for peer in room.peers:
            require(peer.verified.get(s["seq"]) == s["state_hash"], "unconfirmed end state")
        print(f"3-1 {count}P: {len(room.pids)} hosts, all confirmed step {s['seq']}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--network", action="store_true")
    parser.add_argument("--sweep", action="store_true", help="Also try 4,910 synchronized input patterns")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for n in range(2, 7):
                runtime.action(COUNT+n, True)
                early_taps(runtime, n)
                solo(runtime, n)
                manual(runtime, n)
                if args.sweep:
                    sweep(runtime, n)
        finally:
            runtime.close()
    if args.network:
        for n in (2, 6):
            network(n)
