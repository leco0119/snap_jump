#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Replay owner-side inputs at 60 Hz and verify the other process's snapshot receipts."""

import argparse
import json
import time
from datetime import datetime

from check_duo import HERE, JUMP, RIGHT, request
from check_network import require
from duo_network import PROFILES
from duo_snapshot import snapshot_room

OUTPUT = HERE.parents[1] / ".codex-runs" / "snapshot-check"
STEPS, TAIL = 389, 8
# Reference values from the original lockstep normal run (20261229-071614-093319).
# Game time can freeze or reset, so these keys are transport sequence numbers.
MARKS = {
    68: ("shoulder", "01b5c317", "cut"),
    113: ("carried", "e4938b27", "drop"),
    114: ("unloaded", "fb5e40d2", "cut"),
    169: ("reloaded", "6d6028f8", "drop"),
    324: ("crossing", "57c2fabd", "drop"),
    325: ("broken", "4cf625fd", "cut"),
    341: ("water", "71ad9f03", "cut"),
    389: ("team-reset", "517c3aec", "drop"),
}
# Match check_duo.riding and broken_bridge. A row holds (steps, P1 mask, P2 mask, command).
# Both masks are applied by the owner, isolating downstream snapshots from upstream input delay.
ROUTE = (
    (12, 0, JUMP, 0),
    (10, 0, JUMP | RIGHT, 0),
    (46, 0, 0, 0),
    (37, RIGHT, 0, 0),
    (8, 0, 0, 0),
    (1, 0, JUMP, 0),
    (55, 0, 0, 0),
    (1, 0, 0, 3),  # pause
    (8, 0, 0, 0),
    (1, 0, 0, 3),  # resume
    (1, 0, 0, 4),  # restart
    (49, RIGHT, 0, 0),
    (8, 0, 0, 0),
    (51, 0, RIGHT, 0),
    (8, 0, 0, 0),
    (20, RIGHT, 0, 0),
    (8, 0, 0, 0),
    (1, 0, JUMP, 0),
    (64, 0, 0, 0),  # 16 steps to water, 48 to restart
    (TAIL, 0, 0, 0),
)


def check_endpoints(pair, trace, result):
    states = [json.loads(request(p, "state")[0]) for p in pair.ports]
    result["http"] = [
        {k: s[k] for k in ("pid", "seat", "seq", "tick", "state_hash", "cleared", "synced")} for s in states
    ]
    owner, guest = states
    require(owner["pid"] != guest["pid"], "expected separate simulator processes")
    require(owner["seq"] == guest["seq"] == len(trace), "incomplete final snapshot after draining")
    for seat, state in enumerate(states):
        require(state["seat"] == seat and state["pid"] == result["pids"][seat], "wrong seat or process")
        require(state["synced"] and state["phase"] == "playing", f"P{seat + 1} did not resume")
        require((state["state_hash"], state["cleared"]) == trace[state["seq"]], "wrong final HTTP state")


def check_receipts(trace, receipts, result):
    received = {seq for seq in receipts if 1 <= seq <= STEPS}
    missing = sorted(set(range(1, STEPS + 1)) - received)
    mismatch = [s for s, value in receipts.items() if s and (s not in trace or trace[s][0] != value)]
    result.update(
        verified_steps=len(received),
        coverage_pct=round(100 * len(received) / STEPS, 2),
        missing_steps=missing,
        mismatches=mismatch,
    )
    forced = result["case"] == "forced"
    for seq, (name, _, action) in MARKS.items():
        mark = result["milestones"][name]
        mark["guest_hash"] = receipts.get(seq)
        if forced and action == "cut":
            # A new connection establishes a fresh baseline. Older missing receipts
            # (including a dropped snapshot one step before a cut) need not reappear.
            mark["first_verified_after_cut"] = next((i for i in range(seq, seq + TAIL + 1) if i in receipts), None)
    require(not mismatch, f"guest hash mismatch at {mismatch[:10]}")
    require(len(received) >= 0.9 * STEPS, f"only {len(received)}/{STEPS} receipts")
    for seq, (name, _, action) in MARKS.items():
        if not forced:
            require(seq in received, f"missing guest milestone {name}")
        elif action == "cut":
            require(result["milestones"][name]["first_verified_after_cut"], f"no new baseline after {name}")


def run_case(result, seed, normal):
    forced = result["case"] == "forced"
    profile = "normal" if forced else result["case"]
    trace, receipts = {}, {}
    marks = result["milestones"] = {}
    with snapshot_room(0, level=3, profile=profile, seed=seed) as pair:
        result["pids"] = list(pair.pids)
        generation = pair.network.snapshot()["generation"]
        start = None
        for ticks, p1, p2, command in ROUTE:
            for _ in range(ticks):
                seq = len(trace) + 1
                fault = MARKS.get(seq)
                if forced and fault:
                    receipts.update(pair.verified)
                    pair.network.force(seq, "snapshot", fault[2])
                state = pair.step(command=command, masks=(p1, p2))
                if seq == 1:
                    start = time.perf_counter()
                require(state["seq"] == seq, f"owner skipped step {seq}")
                trace[seq] = state["state_hash"], state["cleared"]
                if normal is not None:
                    require(trace[seq] == normal[seq], f"owner diverged from normal at step {seq}")
                if fault:
                    name, expected_hash, action = fault
                    mark = marks[name] = {k: state[k] for k in ("seq", "tick", "state_hash", "cleared", "phase")}
                    mark.update(
                        plate=state["plate"], bridge=state["bridge"], guest_support=state["players"][1]["support"]
                    )
                    if forced:
                        mark["fault"] = action
                        mark["generation"] = pair.network.snapshot()["generation"]
                        if action == "cut":
                            require(mark["generation"] > generation, f"connection not replaced at {name}")
                            generation = mark["generation"]
                    require(trace[seq] == (expected_hash, 0), f"legacy mismatch at {name}: {trace[seq]}")
                if seq == STEPS:
                    elapsed = time.perf_counter() - start
                    result.update(owner_steps=seq, elapsed_s=round(elapsed, 4), owner_hz=round((seq - 1) / elapsed, 2))
        require(len(trace) == STEPS + TAIL, "changed input route length")
        pair.pump(0.25)
        receipts.update(pair.verified)
        net = result["network"] = pair.network.snapshot()
        check_endpoints(pair, trace, result)
        check_receipts(trace, receipts, result)
        if forced:
            require(net["dropped"] >= 4 and net["reconnects"] >= 4 and net["generation"] >= 4, "faults not exercised")
        elif profile in ("loss", "poor"):
            require(net["dropped"] > 0, "expected message loss")
    return trace


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--quick", action="store_true", help="normal and forced cases only")
    parser.add_argument("--seed", type=int, default=20261229)
    args = parser.parse_args()
    cases = ["normal", "forced"] if args.quick else [*PROFILES, "forced"]
    directory = OUTPUT / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    path = directory / "report.json"
    report = {
        "scope": "Owner input replay, downstream snapshots. Rate from first to last step includes reconnects, excludes tail and final pump.",
        "seed": args.seed,
        "legacy_source": "lockstep normal 20261229-071614-093319",
        "profiles": cases,
        "steps": STEPS,
        "tail_steps": TAIL,
        "cases": [],
    }
    normal = None
    for case in cases:
        result = {"case": case, "passed": False}
        report["cases"].append(result)
        print(f"{case}: starting", flush=True)
        try:
            trace = run_case(result, args.seed, normal)
            if case == "normal":
                normal = trace
            print(
                f"{case}: {result['owner_hz']} Hz, receipts {result['verified_steps']}/{STEPS}, "
                f"dropped={result['network']['dropped']} reconnects={result['network']['reconnects']} OK",
                flush=True,
            )
            result["passed"] = True
        except Exception as exc:
            result["error"] = f"{type(exc).__name__}: {exc}"
            print(f"{case}: FAIL {result['error']}", flush=True)
        report["passed"] = len(report["cases"]) == len(cases) and all(c["passed"] for c in report["cases"])
        path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        if normal is None:
            break
    print(path)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
