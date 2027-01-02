#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Run 3-3 over separate HTTP inputs and impaired TCP links, without demo or ACK barriers."""

import argparse
import json
import time
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from datetime import datetime

from check_duo import HERE, request
from check_mail_inputs import audit_viewers
from check_network import require
from check_six_inputs import Live
from duo_http import MINE_LEVEL
from duo_snapshot import snapshot_room
from mine_demo import frames

ROOT = HERE.parents[1] / ".codex-runs" / "mine-inputs"


# Independently describe the action expected under each car. The clock and the
# collision oracle below do not inspect the owner's suggested action to drive keys.
MOVES = {1: (1, 3, 2), 2: (2, 4, 1), 3: (1, 3, 2, 0, 0, 0, 2, 4, 1)}


def center(n, beat):
    return 90 + beat*(102+6*(n-2))


def attempts(n, tail):
    """A wrong pedal, an idle wait after recovery, then a clean pass at each lamp."""
    for section in MOVES:
        if tail and section == 2:
            # P4 now occupies the fifth slot, with P5 immediately behind.
            yield from (keys[:3] + (2,) + keys[4:] if center(n, n+1)-28 <= t <= center(n, n+1)+14 else keys
                        for t, keys in enumerate(frames(n, section)[:center(n, n+1)+30], 1))
        else:
            yield from frames(n, section, wrong=True)
        yield from [(0,) * n] * 84
        yield from frames(n, section)
    yield from [(0,) * n] * 30


def check_hit(n, m, tail):
    # Each row is (beat, rock, roof, wrong pedal). P1 is the least significant bit.
    expected = {1: (2, 0, 1, 2),
                2: (7, 16, 0, 8) if tail else (2, 32, 0, 1) if n == 6 else (2, 2, 0, 1),
                3: (n+7, 8, 0, 4) if n == 6 else (n+7, 2, 0, 1)}
    beat, rock, roof, blame = expected[m["section"]]
    require((m["step"], m["beam"], m["rock"], m["roof"], m["blame"]) ==
            (center(n, beat), 0, rock, roof, blame), f"unexpected impact {m}")
    if rock:
        seat = rock.bit_length()-1
        require(m["wrong"][seat] == blame and not m["source"][seat], "missing reversed pedal")
    if roof:
        require(m["source"][roof.bit_length()-1] == blame, "wrong helper at canopy")


def check_beat(n, seq, m, result):
    beat = (m["step"] - 90) // (102+6*(n-2))
    moves = MOVES[m["section"]]
    expected = [0]*n
    for pos, i in enumerate(m["order"]):
        if 1 <= beat-pos <= len(moves):
            expected[i] = moves[beat-pos-1]
    require(m["beat"] == beat and m["action"] == expected and not m["due"], f"bad prompts at {seq}")
    for i, move in enumerate(expected):
        if move in (1, 2):
            require(m["lean"][i] == move and m["press"][i] == 6, f"missed duck P{i+1} at {seq}")
            result["duck"] += 1
        if move in (3, 4):
            pos = m["order"].index(i)
            helpers = sum(1 << j for p, j in enumerate(m["order"])
                          if (p == pos-1 and expected[j] == 1) or (p == pos+1 and expected[j] == 2))
            require(m["air"][i] and m["source"][i] == helpers and bool(helpers) == (move == 4),
                    f"wrong handoff P{i+1} at {seq}: {m}")
            result["high" if move == 4 else "short"] += 1
        if result["beats"] and move:
            old = result["beats"][-1]["moves"][i]
            if old and (old >= 3) != (move >= 3):
                result["switches"][i] += 1
    result["beats"].append(dict(seq=seq, beat=beat, moves=expected, sources=m["source"], air=m["air"]))


def check_run(n, trace, report):
    """Check both visits to each section and every clean handoff within it."""
    critical, starts, hits, resets = set(), [], [], []
    sections = {i: dict(beats=[], jumps=[], high=0, short=0, duck=0, switches=[0]*n, idle=0)
                for i in MOVES}
    offset = 0
    for i, moves in MOVES.items():
        sections[i].update(offset=offset, end=center(n, len(moves)+n-1)+24)
        offset += sections[i]["end"]
    previous = None
    won = False
    for seq, s in trace.items():
        m = s["mine"]
        section, step = m["section"], m["step"]
        order = list(range(n))
        for _ in range(section-1):
            order.insert(0, order.pop())
        require(m["order"] == order and [s["players"][i]["x"] for i in order] ==
                [330-54*i for i in range(n)], f"wrong train order at {seq}")
        require(m["rotating"] == (section > 1 and section not in resets and 0 < step < 72),
                f"unexpected hoist at {seq}")
        result = sections[section]
        require(s["elapsed"] == result["offset"]+step and m["total"] == n+len(MOVES[section])-1,
                f"bad progress at {seq}")
        if s["phase"] == "won":
            require(section == 3 and step == result["end"] and s["cleared"] == 1024,
                    f"wrong finish at {seq}")
            if not won:
                critical.add(seq)
                won = True
            continue
        require(not won and not s["cleared"], f"premature completion at {seq}")
        if previous:
            old = previous["mine"]
            if old["section"] != section:
                require(old["section"]+1 == section and old["step"] == sections[section-1]["end"]
                        and step == 1 and not previous["retry"], f"bad lamp transition at {seq}")
                critical.update((seq-1, seq))
            elif previous["retry"] == 1:
                require(step == 0 and not s["retry"], f"lost lamp at {seq}")
                resets.append(section)
                critical.add(seq)
            elif previous["retry"]:
                require(m == old and s["retry"] == previous["retry"]-1, f"moving during retry at {seq}")
            elif old["step"]:
                require(step == old["step"]+1, f"skipped step at {seq}")
        previous = s
        if step == 1:
            starts.append(section)
            critical.add(seq)
        if s["retry"]:
            if s["retry"] == 96:
                check_hit(n, m, report["tail"])
                hits.append(section)
                result.update(collision=m, impact_seq=seq)
                critical.add(seq)
            continue
        if not step:
            require(not any(m["press"] + m["air"] + m["source"] + m["lean"] + m["wrong"]) and
                    not (m["beam"] | m["rock"] | m["roof"] | m["blame"]) and
                    not any(p["keys"] for p in s["players"]), "leaked keys or impact across retry")
            if section in resets:
                result["idle"] += 1
            continue
        if section not in resets:
            continue
        for i, left in enumerate(m["air"]):
            if left == 30:
                result["jumps"].append([i+1, step, m["source"][i]])
                critical.add(seq)
        if step >= center(n, 1) and (step-90) % (102+6*(n-2)) == 0:
            critical.add(seq)
            check_beat(n, seq, m, result)
    require(won and hits == resets == [1, 2, 3] and starts == [1, 1, 2, 2, 3, 3],
            f"bad checkpoint order {starts=} {hits=} {resets=}")
    for i, r in sections.items():
        require(r["idle"] >= 12 and len(r["beats"]) == len(MOVES[i])+n-1, f"missing wait or beats: {i}")
        jumps = 2 if i == 3 else 1
        require(len(r["jumps"]) == jumps*n and r["duck"] == 2*jumps*n and
                r["high"] == MOVES[i].count(4)*n and r["short"] == MOVES[i].count(3)*n and
                r["switches"] == [2*jumps]*n, f"incomplete pass {i}")
        print(f"{n}P section {i}: retry from lamp, {r['duck']} ducks, {r['high']} boosts, "
              f"{r['short']} short jumps, {sum(r['switches'])} role changes")
    report.update(sections=sections, departures=starts, critical=sorted(critical))
    return critical


def run(n, output, seed, tail=False, cut=False):
    report = dict(count=n, level=MINE_LEVEL, profile="poor", seed=seed, tail=tail)
    trace, expected = {}, {}
    receipts = [set() for _ in range(n-1)]
    last_jump = center(n, n+7)
    with snapshot_room(0, level=MINE_LEVEL, players=n, profile="poor", seed=seed, trace_dir=output) as room:
        test = Live(room, report)
        with ExitStack() as stack:
            clients = [stack.enter_context(ThreadPoolExecutor(max_workers=1)) for _ in room.ports]
            pending = []
            for tick, masks in enumerate(attempts(n, tail), 1):
                # After the low beam clears, the boosted carts are still in flight.
                # Interrupt only the successful pass. No new inputs for either side
                # should be needed until the next beat.
                disconnect = (cut and tick > 1 and trace[tick-1]["mine"]["section"] == 3 and
                              trace[tick-1]["mine"]["step"] == last_jump+10)
                if disconnect:
                    before = trace[tick-1]["mine"]
                    rider, helper = before["order"][-1], before["order"][-2]
                    require(before["source"][rider] == 1 << helper and before["air"][rider] > 1,
                            "missed launch")
                    request(room.ports[0], "network", cut=True)
                    lost = time.perf_counter()
                for seat, (old, new) in enumerate(zip(test.masks, masks)):
                    if old != new or (new and tick % 10 == 0):
                        pending.append(clients[seat].submit(test.post, seat, new))
                test.masks = masks
                s = trace[tick] = room.step()
                if disconnect:
                    after = s["mine"]
                    report["cut"] = dict(seq=tick, seconds=round(time.perf_counter()-lost, 3))
                    require(after["section"] == 3 and after["step"] == last_jump+11 and after["source"] == before["source"] and
                            after["air"] == [max(0, a-1) for a in before["air"]] and
                            not any(after["lean"] + after["press"]), f"bad resume: {after}")
                    require(tuple(room.pids) == test.pids and report["cut"]["seconds"] >= 2, "missing freeze")
                if tick == 1:
                    start = time.perf_counter()
                require(not s["demo"] and s["seq"] == tick and s["level"] == MINE_LEVEL, "wrong room")
                expected[tick] = room.owner.signature
                # The live peer evicts receipts older than 2048 ticks, before
                # this longer course finishes. Archive them while still available.
                if tick % 1024 == 0:
                    for seen, peer in zip(receipts, room.peers):
                        seen.update(peer.verified)
            report["hz_including_cut" if cut else "owner_hz"] = round((room.seq - 1) / (time.perf_counter() - start), 2)
            for future in pending:
                future.result()
        room.pump(0.35)
        report["steps"] = room.seq
        report["links"] = [peer.network.snapshot() for peer in room.peers]
        report["missing_receipts"] = [sorted(expected.keys()-seen-p.verified.keys())
                                      for seen, p in zip(receipts, room.peers)]
        with (output / f"{n}p-owner.jsonl").open("w", encoding="utf8") as log:
            for row in trace.values():
                log.write(json.dumps(row, ensure_ascii=False) + "\n")
        critical = check_run(n, trace, report)
        if cut:
            critical.add(report["cut"]["seq"])
            report["critical"] = sorted(critical)
            require(report["links"][-1]["reconnects"] == 1, "wrong number of reconnects")
            print("Airborne cut", report["cut"])
        test.mark("end", s, {"phase": "won", "cleared": 1024})
        require(all(test.posts) and all(p["dropped"] for p in report["links"]), "missing inputs or loss")
        # Switching away must not truncate the 11th completion bit.
        for code, level in [(81, 1), (89, 7), (93, 11)]:
            request(room.ports[0], "control", code=code)
            switched = room.step()
            test.mark(f"switch-{level}", switched, {"level": level, "cleared": 1024})
            if level == MINE_LEVEL:
                require(switched["mine"]["section"] == 1 and not switched["mine"]["step"], "stale lamp")
    audit_viewers(n, output, report, expected, critical)
    print(n, "seats", report["pids"], report["hz_including_cut" if cut else "owner_hz"], "Hz",
          sum(p["dropped"] for p in report["links"]), "dropped", len(critical), "critical frames OK")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--players", nargs="+", type=int, choices=(2, 6), default=[2, 6])
    parser.add_argument("--seed", type=int, default=20261229)
    parser.add_argument("--tail", action="store_true", help="6P only: send P4's pedal the wrong way on beat 7")
    parser.add_argument("--cut", action="store_true", help="Disconnect the last guest during the final tail jump")
    args = parser.parse_args()
    out = ROOT / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    out.mkdir(parents=True)
    print(out, flush=True)
    for count in ([6] if args.tail else args.players):
        run(count, out, args.seed, args.tail, args.cut)
