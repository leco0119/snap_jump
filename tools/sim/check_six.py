#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Replay seat masks on one authority and audit each of the five independent viewers."""

import argparse
from datetime import datetime
import json
import time

from check_duo import HERE, request
from check_network import require, timing
from duo_network import PROFILES
from duo_snapshot import snapshot_room
from six_demo import DEMO, MARKS, check_route

OUTPUT = HERE.parents[1] / ".codex-runs" / "six-check"
# One-based simulator numbers. Rotate the failure across all five TCP connections.
CUTS = {112: 2, 234: 4, 346: 6, 509: 3, 525: 5}
DROPS = {192: 6, 280: 2, 394: 5, 508: 4, 573: 3}


def check_viewers(room, trace, result, forced):
    states = [json.loads(request(port, "state")[0]) for port in room.ports]
    keys = ("count", "seq", "tick", "players", "state_hash", "phase", "bridge", "plate", "cleared")
    for seat, state in enumerate(states):
        require(state["seat"] == seat and state["pid"] == room.pids[seat], f"wrong seat {seat}")
        require(state["synced"] and state["seq"] == len(trace), "stale final HTTP state")
        require(all(state[k] == trace[len(trace)][k] for k in keys), f"different final state on P{seat + 1}")
    result["http"] = [{k: s[k] for k in ("pid", "seat", "seq", "tick", "state_hash")} for s in states]
    for peer in room.peers:
        stats = peer.network.snapshot()
        missing = sorted(trace.keys() - peer.verified.keys())
        mismatch = [seq for seq, s in trace.items() if peer.verified.get(seq, s["state_hash"]) != s["state_hash"]]
        stats.update(player=peer.seat + 1, missing=missing, mismatch=mismatch, verified=len(trace) - len(missing))
        stats["marks"] = {name: peer.verified.get(seq) for seq, (name, _) in MARKS.items()}
        result["viewers"].append(stats)
        require(not mismatch and len(missing) < len(trace) * 0.05, f"P{peer.seat + 1} receipt failure")
        require(stats["smooth"] > 0 and stats["ack_seq"] == len(trace), "no smoothing or final confirmation")
        require(stats["reconnects"] == int(forced), "unexpected reconnect count")
        if not forced:
            require(not set(missing).intersection(MARKS), "missed a critical transition")
        else:
            require(not set(missing).intersection(CUTS), "missing recovery baseline")
            require(stats["dropped"] == 1, "expected exactly one snapshot drop per guest")
        if stats["profile"] in ("poor", "loss"):
            require(stats["dropped"] > 0, "no simulated loss")


def run_case(case, seed, reference, result, compact=True):
    forced = case == "forced"
    profile = "normal" if forced else case
    with snapshot_room(0, players=6, profile=profile, seed=seed, compact=compact) as room:
        require(len(set(room.ports)) == len(set(room.pids)) == 6, "expected six separate simulators")
        result.update(pids=room.pids, ports=room.ports, viewers=[], marks={}, cuts=[])
        trace, times, work = {}, [], []
        cpu = time.process_time()
        start = time.perf_counter()
        for seq, (masks, _) in enumerate(DEMO, 1):
            if forced and seq in CUTS:
                sockets = [p.link.sock for p in room.peers]
                room.peers[CUTS[seq] - 2].network.force(seq, "snapshot", "cut")
            if forced and seq in DROPS:
                room.peers[DROPS[seq] - 2].network.force(seq, "snapshot", "drop")
            state = trace[seq] = room.step(masks=masks)
            times.append(time.perf_counter())
            work.append(room.work_ms / 1000)
            require(state["seq"] == seq, "lost owner step")
            sig = (state["state_hash"], state["cleared"])
            if reference is not None:
                require(sig == reference[seq], f"owner diverged at {seq}")
            if seq in MARKS:
                mark = {k: state[k] for k in ("seq", "tick", "state_hash", "plate", "bridge", "falling", "wet")}
                mark["supports"] = [actor["support"] for actor in state["players"]]
                result["marks"][MARKS[seq][0]] = mark
            if forced and seq in CUTS:
                replaced = [i for i, (p, sock) in enumerate(zip(room.peers, sockets), 2) if p.link.sock is not sock]
                require(replaced == [CUTS[seq]], f"wrong streams replaced: {replaced}")
                result["cuts"].append(dict(seq=seq, player=replaced[0]))
        elapsed = times[-1] - start
        cpu_used = time.process_time() - cpu
        gaps = [b - a for a, b in zip(times, times[1:])]
        tx = sum(p.tx_bytes for p in room.peers)
        result.update(
            elapsed_s=round(elapsed, 4),
            owner_hz=round(len(gaps) / sum(gaps), 2),
            cpu_pct=round(cpu_used * 100 / elapsed, 2),
            tx_bytes=tx,
            tx_kib_s=round(tx / 1024 / elapsed, 2),
            interval_p95_ms=timing(gaps)["p95_ms"],
            work_p95_ms=timing(work)["p95_ms"],
            intervals_over_25ms=sum(g > 0.025 for g in gaps),
        )
        check_route(trace)
        room.pump(0.35)
        check_viewers(room, trace, result, forced)
        return {seq: (s["state_hash"], s["cleared"]) for seq, s in trace.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--quick", action="store_true", help="only the normal and targeted fault cases")
    parser.add_argument("--seed", type=int, default=20261229)
    parser.add_argument("--full-snapshots", action="store_true", help="baseline with full JSON snapshots")
    args = parser.parse_args()
    directory = OUTPUT / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    path = directory / "report.json"
    report = dict(
        seed=args.seed,
        wire="full" if args.full_snapshots else "delta",
        steps=len(DEMO),
        scope="60 Hz authoritative replay, 5 independent links. No browser. CPU 100% = one logical core. "
        "Owner work excludes network pumping between steps. TX counts TCP game payloads excluding handshakes. "
        "Rate includes disconnects. Final 350 ms drain excluded from load.",
        cases=[],
    )
    reference = None
    cases = ["normal", "forced"] if args.quick else [*PROFILES, "forced"]
    for case in cases:
        result = dict(case=case, passed=False)
        report["cases"].append(result)
        print(case, "starting", flush=True)
        try:
            trace = run_case(case, args.seed, reference, result, compact=not args.full_snapshots)
            if case == "normal":
                reference = trace
            result["passed"] = True
            total = sum(p["verified"] for p in result["viewers"])
            print(
                f"{case}: {result['owner_hz']} Hz, CPU {result['cpu_pct']}%, {result['tx_kib_s']} KiB/s, "
                f"verified {total}/{len(DEMO) * 5}",
                flush=True,
            )
        except Exception as exc:
            result["error"] = f"{type(exc).__name__}: {exc}"
            print(case, result["error"], flush=True)
        report["passed"] = len(report["cases"]) == len(cases) and all(c["passed"] for c in report["cases"])
        path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        if not reference:
            break
    print(path)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
