#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Compare the same two-player HTTP inputs with and without loopback network faults."""

import argparse
import io
import json
import math
import time
from concurrent.futures import ThreadPoolExecutor
from contextlib import redirect_stdout
from datetime import datetime
from unittest.mock import patch

import check_duo
from duo import room

OUTPUT = check_duo.OUTPUT.parent / "network-check"
PROFILES = {"normal": (0, 0, 0), "delay": (10, 3, 0), "loss": (0, 0, 10), "poor": (25, 10, 10)}
# Use transport sequence numbers. The game tick freezes on pause and resets on retry.
# Cut before key sampling only on a settled frame. The two jump edges must survive
# an interruption after the guest has sampled them, without being applied twice.
FAULTS = {
    68: ("shoulder", "poll", "cut"),
    113: ("carried", "poll", "drop"),
    114: ("unloaded", "keys", "cut"),
    169: ("reloaded", "keys", "drop"),
    324: ("crossing", "step", "drop"),
    325: ("broken", "step", "cut"),
    341: ("water", "ok", "cut"),
    389: ("team-reset", "ok", "drop"),
}


def require(ok, message):
    if not ok:
        raise AssertionError(message)


def timing(seconds):
    ordered = sorted(seconds)
    n = len(ordered)
    return {
        "p50_ms": round(ordered[math.ceil(n * 0.50) - 1] * 1000, 3),
        "p95_ms": round(ordered[math.ceil(n * 0.95) - 1] * 1000, 3),
        "max_ms": round(ordered[-1] * 1000, 3),
        "step_hz_upper_bound": round(min(60, n / sum(seconds)), 2),
    }


class Clock:
    """Time only Pair.step, excluding browser HTTP, screenshot encoding and test assertions."""

    def __init__(self, pair, result, reference):
        self.pair = pair
        self.ports = pair.ports
        self.network = pair.network
        self.result = result
        self.reference = reference
        self.trace = []
        self.seconds = []
        self.pids = self.read_pids()
        result.update(pids=self.pids, milestones={})

    def read_pids(self):
        return [json.loads(check_duo.request(port, "state")[0])["pid"] for port in self.ports]

    def check_frozen_pair(self, seq):
        # If only the receipt is missing, the guest may already have computed
        # this step. The two pictures actually shown must still be the last
        # pair that the owner confirmed, not two independently sampled latest frames.
        until = time.monotonic() + 0.6
        while time.monotonic() < until:
            if self.network.snapshot()["status"] == "offline":
                time.sleep(0.08)
                break
            time.sleep(0.005)
        else:
            raise AssertionError("No offline window while holding back the receipt")
        _, a = check_duo.request(self.ports[0], "frame")
        owner = json.loads(a)
        _, b = check_duo.request(self.ports[1], f"frame?seq={owner['seq']}")
        guest = json.loads(b)
        require(not owner["synced"] and not guest["synced"], "offline pair reported as live")
        require(owner["seq"] == guest["seq"] == seq - 1, "wrong visible sequence during reconnect")
        require(owner["state_hash"] == guest["state_hash"] == self.trace[-1][0], "unconfirmed frame published")

    def step(self):
        seq = len(self.trace) + 1
        forced = self.result["case"] == "forced" and seq in FAULTS
        if forced:
            _, kind, action = FAULTS[seq]
            before = self.network.snapshot()
            self.network.force(seq, kind, action)
        if forced and kind == "ok" and action == "cut":
            with ThreadPoolExecutor(max_workers=1) as pool:
                check = pool.submit(self.check_frozen_pair, seq)
                state = self.timed_step()
                check.result()
        else:
            state = self.timed_step()
        signature = state["state_hash"], state["cleared"]
        if self.reference is not None:
            expected = self.reference[seq - 1]
            require(signature == expected, f"seq {seq}: hash/cleared {signature} != normal {expected}")
        self.trace.append(signature)
        if seq in FAULTS:
            name = FAULTS[seq][0]
            fields = "seq tick state_hash cleared phase plate bridge falling wet retry".split()
            mark = self.result["milestones"][name] = {key: state[key] for key in fields}
            mark["guest_support"] = state["players"][1]["support"]
            if forced:
                after = self.network.snapshot()
                mark.update(kind=kind, action=action, generation=after["generation"])
                if action == "cut":
                    require(after["generation"] != before["generation"], f"seq {seq}: stale connection")
                    require(after["reconnects"] > before["reconnects"], f"seq {seq}: missing reconnect")
                    require(self.read_pids() == self.pids, f"seq {seq}: simulator restarted")
                else:
                    require(after["dropped"] > before["dropped"], f"seq {seq}: missing drop")
                    require(after["retries"] > before["retries"], f"seq {seq}: missing retransmission")
        return state

    def timed_step(self):
        start = time.perf_counter()
        state = self.pair.step()
        self.seconds.append(time.perf_counter() - start)
        return state


def run_case(result, seed, reference, directory):
    case = result["case"]
    profile = "normal" if case == "forced" else case
    frames = directory / case
    frames.mkdir(parents=True, exist_ok=True)
    with room(0, level=3, profile=profile, seed=seed) as pair:
        clock = Clock(pair, result, reference)
        try:
            # Keep check_duo's buffered-frame validation, with separate PNGs for each case.
            with patch.object(check_duo, "OUTPUT", frames), redirect_stdout(io.StringIO()):
                t = check_duo.Run(clock)
                initial = t.state
                check_duo.riding(t)
                check_duo.broken_bridge(t, initial)
            result["http_checks"] = t.checkpoints
            require(t.steps == max(FAULTS), f"unexpected scenario length {t.steps}")
            require(clock.read_pids() == clock.pids, "simulator PIDs changed")
        finally:
            result["verified_steps"] = len(clock.trace)
            net = pair.network.snapshot()
            # The preview's rolling Hz counter runs on an uncapped test clock here.
            result["network"] = {k: v for k, v in net.items() if k != "hz"}
            if clock.seconds:
                result["timing"] = timing(clock.seconds)
        config = net["delay_ms"], net["jitter_ms"], net["loss_pct"]
        require(net["profile"] == profile and config == PROFILES[profile], f"wrong profile: {net}")
        require(net["status"] == "online", f"room ended {net['status']}")
        require(net["sent"] >= 4 * t.steps, "incomplete four-message exchange")
        if case in ("forced", "loss", "poor"):
            require(net["dropped"] > 0 and net["retries"] >= net["dropped"], "loss/retry coverage missing")
        else:
            require(net["dropped"] == 0 and net["retries"] == 0, "unexpected loss or retry")
        return clock.trace


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--quick", action="store_true", help="normal and forced faults only")
    group.add_argument(
        "--profiles", nargs="+", help="space/comma separated normal,delay,loss,poor,forced; normal first"
    )
    parser.add_argument("--seed", type=int, default=20261229)
    args = parser.parse_args()
    cases = ["normal", "forced"] if args.quick else [*PROFILES, "forced"]
    if args.profiles:
        names = " ".join(args.profiles).replace(",", " ").split()
        if not names or any(name not in cases for name in names):
            parser.error("expected one or more of " + ", ".join(cases))
        cases = list(dict.fromkeys(["normal", *names]))

    directory = OUTPUT / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    path = directory / "report.json"
    report = {
        "seed": args.seed,
        "timing_scope": "Pair.step only. Service rate capped at 60 Hz = min(60, N / sum(elapsed_s)). Excludes HTTP and UI.",
        "profiles": cases,
        "passed": False,
        "cases": [],
    }
    path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    reference = None
    for case in cases:
        result = {"case": case, "passed": False}
        report["cases"].append(result)
        print(f"{case}: starting", flush=True)
        try:
            trace = run_case(result, args.seed, reference, directory)
            if case == "normal":
                reference = trace
            net, cost = result["network"], result["timing"]
            print(
                f"{case}: {len(trace)} steps OK, dropped={net['dropped']} retries={net['retries']} "
                f"reconnects={net['reconnects']} p50/p95/max={cost['p50_ms']}/{cost['p95_ms']}/{cost['max_ms']} ms "
                f"step rate <= {cost['step_hz_upper_bound']} Hz",
                flush=True,
            )
            result["passed"] = True
        except Exception as exc:
            result["error"] = f"{type(exc).__name__}: {exc}"
            print(f"{case}: FAIL {result['error']}", flush=True)
        report["passed"] = len(report["cases"]) == len(cases) and all(r["passed"] for r in report["cases"])
        path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        if reference is None:
            break
    print(path)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
