#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise 2-3's real-time owner demo and audit independent C snapshot viewers."""

import argparse
from datetime import datetime
import json
import time

from check_duo import HERE, request
from check_network import require, timing
from duo_http import MAIL_LEVEL
from duo_snapshot import snapshot_room
from mail_demo import script

OUTPUT = HERE.parents[1] / ".codex-runs" / "mail-demo-check"

# One-based spawn step, starting pad and release steps, including the final stamp.
# Independent of the masks in mail_demo. A flight occupies [release, release + 18).
ROUTES = {
    2: ((1, 1, (116, 372, 497, 637)), (655, 3, (697, 822, 1027, 1087))),
    6: (
        (1, 1, (61, 252, 312, 372, 591, 731)),
        (270, 1, (312, 372, 591, 731, 791, 851)),
        (390, 1, (591, 731, 791, 851, 991, 1051)),
    ),
}
WIN = {2: 1116, 6: 1080}
# First exchange frame, first settled frame, parked mail, pad number per seat.
# The same expected assignments apply when live HTTP edges are a few ticks late.
EXCHANGES = {
    2: (
        (134, 258, [2, 0, 0], [2, 1]),
        (515, 591, [4, 0, 0], [3, 4]),
        (840, 916, [7, 5, 0], [4, 5]),
    ),
    6: (
        (79, 203, [2, 0, 0], [2, 1, 4, 3, 6, 5]),
        (609, 685, [6, 4, 2], [3, 1, 5, 2, 6, 4]),
        (869, 945, [7, 7, 5], [4, 2, 6, 1, 5, 3]),
    ),
}
MOVES = {2: (55, 56, 297, 341, 422, 466, 747, 791, 952, 996), 6: (462, 463, 492, 493, 560, 590)}


def expected_owners(count, number):
    """Translate absolute target pads into the repeating station assignments."""
    targets = EXCHANGES[count][number-1][3] if number else range(1, count+1)
    slots = [(pad - 1) % count for pad in targets]
    return [slots.index(i % count) for i in range(6)]


def check_exchange(count, mail, number, phase):
    """Check an entire crossing, including the frame that unlocks the next pass."""
    _, _, parked, targets = EXCHANGES[count][number-1]
    require((mail["round"], mail["swap"]) == (number, phase), f"unexpected phase in round {number}")
    require(mail["owners"] == expected_owners(count, number), f"wrong hat order in round {number}")
    require(mail["pos"] == parked and not any(mail["flight"]), f"mail moved during round {number}")
    require(not (mail["armed"] or mail["release"] or any(mail["net"])), f"stale net in round {number}")
    if phase == 1:
        require(mail["stops"] == parked, f"wrong letter stops for round {number}")
        require(mail["targets"] == targets, f"wrong target pads for round {number}")
    else:
        require(mail["pad"] == targets, f"not all players settled in round {number}")
        after = EXCHANGES[count][number][2] if number < len(EXCHANGES[count]) else [0, 0, 0]
        require(mail["stops"] == after, f"stale letter stops after round {number}")
        require(not any(mail["targets"]), f"stale target pads after round {number}")


def audit_route(trace, count):
    """Check every landing, flight countdown, missing receiver and finish step."""
    marks = {1, WIN[count], len(trace), *MOVES[count]}
    for begin, end, _, _ in EXCHANGES[count]:
        marks.update((begin, (begin + end)//2, end))
    expected = script(count)
    require(len(trace) == len(expected), "Incomplete demonstration")
    for step, state in trace.items():
        def check(ok, label):
            require(ok, f"P1 step {step}: {label}")

        mail = state["mail"]
        actors = state["players"]
        masks, caption = expected[step - 1]
        check(state["level"] == MAIL_LEVEL and state["count"] == count, "wrong room")
        check(state["seq"] == state["tick"] == step and state["demo"] == caption, "demo skipped a tick")
        check(tuple(p["keys"] for p in actors) == masks, "wrong replay inputs")
        check(state["phase"] == ("won" if step >= WIN[count] else "playing"), "unexpected finish")
        check(state["cleared"] == (1 << (MAIL_LEVEL - 1) if step >= WIN[count] else 0), "wrong marks")
        number = sum(step >= begin for begin, _, _, _ in EXCHANGES[count])
        end = EXCHANGES[count][number-1][1] if number else 0
        phase = (1 if step < end else 2) if number else 0
        check((mail["round"], mail["swap"]) == (number, phase), "wrong exchange phase")
        check(mail["owners"] == expected_owners(count, number), "wrong hat order")
        if step <= end:
            check_exchange(count, mail, number, phase)
        pos, flight = [0] * 3, [0] * 3
        for i, (spawn, pad, launches) in enumerate(ROUTES[count]):
            if step < spawn:
                continue
            for start in launches:
                if step < start:
                    break
                if step < start + 18:
                    flight[i] = start + 18 - step
                    break
                pad += 1
            else:
                pad = 7
            pos[i] = pad
        check(mail["pos"] == pos and mail["flight"] == flight, f"expected {pos}/{flight}, got {mail}")
        if 18 in flight:
            marks.update((step, step + 18))
        if count == 2:
            if step in (297, 422, 747, 952):
                seat = 1 if step == 297 else 0
                check(actors[seat]["floor"] == 0 and actors[seat]["vx"] > 0, "missing forward leap")
            for arrival, pads in ((341, [2, 3]), (466, [4, 3]), (791, [5, 4]), (996, [6, 5])):
                if step == arrival:
                    check(mail["pad"] == pads, f"wrong stations {mail['pad']}")
            if step == 55:
                check(mail["net"][:2] == [12, 0], "early release did not test an empty net")
        else:
            if 462 <= step <= 492:
                check(mail["pad"] == [0, 1, 0, 3, 0, 5], "rider counted as receiver")
                for seat in (0, 2, 4):
                    check(actors[seat]["support"] == seat + 1, "lost a shoulder pair")
                    check(actors[seat + 1]["y"] - actors[seat]["y"] == 51, "wrong hat height")
                check(mail["armed"] == (42 if step == 462 else 8), "only C should keep its net")
                check(not mail["bounce"] and not mail["rescuer"], "unexpected express detour")
            if step == 493:
                check(all(actors[i]["vy"] < 0 and actors[i]["vx"] > 0 for i in (0, 2, 4)), "no takeoff")
            if step in (560, 590):
                check(mail["pad"] == [2, 1, 4, 3, 6, 5], "receivers did not return")
            if step == 590:
                check(mail["net"] == [12] * 6, "not all three pairs ready")
    return sorted(marks)


def exercise(room, count, profile, result, reference, frames_path):
    require(len(set(room.pids)) == len(set(room.ports)) == count, "simulators not independent")
    result.update(pids=room.pids, ports=room.ports, trace=frames_path.name, viewers=[])
    trace, clocks, work = {}, [], []
    cpu, start = time.process_time(), time.perf_counter()
    try:
        for seq in range(1, len(script(count)) + 1):
            # Passing idle masks once prevents the HTTP poll replacing command 86.
            trace[seq] = room.step(command=86, masks=(0,) * count) if seq == 1 else room.step()
            clocks.append(time.perf_counter())
            work.append(room.work_ms)
        elapsed, used = clocks[-1] - start, time.process_time() - cpu
        tx = sum(p.tx_bytes for p in room.peers)
        gaps = [b - a for a, b in zip(clocks, clocks[1:])]
        result.update(
            steps=len(trace), elapsed_s=round(elapsed, 4), owner_hz=round(len(gaps) / sum(gaps), 2),
            cpu_pct=round(100 * used / elapsed, 2), tx_bytes=tx, tx_kib_s=round(tx / elapsed / 1024, 2),
            interval_p95_ms=timing(gaps)["p95_ms"], work_p95_ms=timing([t / 1000 for t in work])["p95_ms"],
            max_interval_step=gaps.index(max(gaps)) + 2, max_interval_ms=round(1000 * max(gaps), 3),
            max_work_step=work.index(max(work)) + 1, max_work_ms=round(max(work), 3),
        )
        room.pump(0.35)
        marks = audit_route(trace, count)
        signatures = [(s["state_hash"], s["cleared"]) for s in trace.values()]
        require(reference is None or reference == signatures, "owner diverged from normal replay")
        peak = max(trace, key=lambda step: sum(bool(t) for t in trace[step]["mail"]["flight"]))
        result.update(peak_step=peak, peak_mail=trace[peak]["mail"], won_step=WIN[count], marks=marks)
        for peer in room.peers:
            stats = peer.network.snapshot()
            missing = sorted(trace.keys() - peer.verified.keys())
            mismatch = [seq for seq in trace.keys() & peer.verified.keys()
                        if peer.verified[seq] != trace[seq]["state_hash"]]
            stats.update(player=peer.seat + 1, missing=missing, mismatch=sorted(mismatch),
                         verified=len(trace) - len(missing) - len(mismatch),
                         missing_marks=sorted(set(missing) & set(marks)))
            result["viewers"].append(stats)
        for field in ("verified", "sent", "dropped", "retries"):
            result[field] = sum(p[field] for p in result["viewers"])
        for field in ("missing", "mismatch", "missing_marks"):
            result[field] = sum(len(p[field]) for p in result["viewers"])
        result["expected"] = len(trace) * (count - 1)
        for peer in result["viewers"]:
            require(not peer["missing_marks"] and not peer["mismatch"], f"bad key frames or hashes: {peer}")
            require(len(peer["missing"]) < len(trace) * 0.05, f"too many missing receipts: {peer}")
            require(peer["ack_seq"] == len(trace) and not peer["reconnects"], "late viewer or reconnect")
            require((profile == "poor") == bool(peer["dropped"]), "unexpected impairment")
        final = trace[len(trace)]
        for seat, port in enumerate(room.ports):
            state = json.loads(request(port, "state")[0])
            require(state["pid"] == room.pids[seat] and state["seat"] == seat and state["synced"], "wrong process")
            for key in ("seq", "tick", "level", "phase", "mail", "players", "ready", "cleared", "state_hash"):
                require(state[key] == final[key], f"P{seat + 1} final HTTP {key} mismatch")
        return signatures
    finally:
        with frames_path.open("w", encoding="utf-8") as stream:
            for step, state in trace.items():
                row = dict(state, viewer_hashes=[p.verified.get(step) for p in room.peers],
                           wall_ms=round(1000 * (clocks[step - 1] - start), 3), work_ms=round(work[step - 1], 3))
                stream.write(json.dumps(row, ensure_ascii=False, separators=(",", ":")) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--players", type=int, choices=(2, 6), help="default: both sizes")
    parser.add_argument("--profile", choices=("normal", "poor"), help="default: both profiles")
    parser.add_argument("--seed", type=int, default=20261229)
    args = parser.parse_args()
    directory = OUTPUT / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    path = directory / "report.json"
    report = dict(
        seed=args.seed, cases=[],
        scope="2-3 native owner demo, independent TCP viewers. Viewer hashes in P2..Pn order after "
        "350 ms drain. CPU is owner process, 100% = one logical core. Load excludes drain and HTTP checks. "
        "Loss is injected per game message. This run does not measure user input lag.",
    )
    for count in ([args.players] if args.players else (2, 6)):
        reference = None
        for profile in ([args.profile] if args.profile else ("normal", "poor")):
            name = f"{count}p-{profile}"
            case = dict(players=count, profile=profile, passed=False)
            report["cases"].append(case)
            print(name, "starting", flush=True)
            try:
                with snapshot_room(0, level=MAIL_LEVEL, players=count, profile=profile, seed=args.seed) as room:
                    trajectory = exercise(room, count, profile, case, reference, directory / f"{name}.jsonl")
                if profile == "normal":
                    reference = trajectory
                case["passed"] = True
                print(f"{name} {case['owner_hz']} Hz, {case['verified']}/{case['expected']} confirmed, "
                      f"{case['missing']} missing, {case['mismatch']} mismatches, "
                      f"{case['dropped']}/{case['sent']} dropped, won at {case['won_step']}", flush=True)
            except Exception as exc:
                case["error"] = f"{type(exc).__name__}: {exc}"
                print(name, case["error"], flush=True)
            report["passed"] = all(c["passed"] for c in report["cases"])
            path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(path)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
