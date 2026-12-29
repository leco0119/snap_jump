#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check burst loss, a late pre-jump frame and a fresh TCP baseline in one six-seat replay."""

from contextlib import ExitStack
from datetime import datetime
import json
import time
from unittest.mock import patch

from check_duo import HERE, request
from check_network import require
from duo_snapshot import snapshot_room
from six_demo import DEMO, check_route

# One-based player IDs and inclusive transport sequence ranges. Each gap exceeds
# the redundant tail. P4 also misses more than 64 steps, including the bridge opening.
GAPS = {2: (103, 112), 3: (500, 509), 4: (245, 325)}
LATE, CUT = (345, 508), 394
OUTPUT = HERE.parents[1] / ".codex-runs" / "six-check"


def impaired_plan(network, player, dropped, delayed):
    plan = network.plan
    first, last = GAPS.get(player, (-1, -1))
    resumed = False

    def schedule(seq, kind):
        nonlocal resumed
        if kind == "snapshot" and first <= seq <= last:
            # Block retries too. A slow scheduler must not accidentally shorten a gap.
            network.force(seq, kind, "drop")
            dropped.add(seq)
        elif kind == "snapshot" and seq == last + 1:
            # Only the first packet after the gap can restore this step.
            if resumed:
                network.force(seq, kind, "drop")
            resumed = True
        wait, accepted = plan(seq, kind)
        if kind == "snapshot" and player == 5 and seq in LATE:
            wait = 0.25
            delayed[seq] = time.perf_counter() + wait
        return wait, accepted

    return schedule


def compare(room, trace, player, seq):
    state = json.loads(request(room.ports[player - 1], "state")[0])
    require(state["pid"] == room.pids[player - 1] and state["seat"] == player - 1, f"wrong P{player} process")
    require(state["synced"] and state["seq"] == seq, f"P{player}: expected {seq}, got {state['seq']}")
    expected = trace[seq]
    for field in ("state_hash", "cleared", "level", "tick", "phase", "players", "plate", "bridge", "falling", "retry"):
        require(state[field] == expected[field], f"P{player} step {seq}: wrong {field}")
    return state["state_hash"]


def checkpoint(room, trace, seq, lagging=0):
    # Drain replies at a fixed game time so a later step cannot conceal a failed recovery.
    deadline = time.perf_counter() + 0.6
    while any(seq not in peer.verified for peer in room.peers if peer.seat + 1 != lagging):
        require(time.perf_counter() < deadline, f"missing guest confirmation at {seq}")
        room.pump(0.005)
    hashes = []
    for player in range(1, 7):
        at = GAPS[player][0] - 1 if player == lagging else seq
        value = compare(room, trace, player, at)
        if player > 1:
            require(room.peers[player - 2].verified.get(at) == value, f"unverified P{player} at {at}")
        hashes.append(value)
    return hashes


def exercise(room, result):
    require(len(set(room.pids)) == len(set(room.ports)) == 6, "expected six separate simulators")
    result.update(pids=room.pids, ports=room.ports, gaps={}, viewers=[], reorder=[])
    trace, delayed = {}, {}
    blocked = {player: set() for player in GAPS}
    with ExitStack() as patches:
        for player in (2, 3, 4, 5):
            net = room.peers[player - 2].network
            plan = impaired_plan(net, player, blocked.get(player), delayed)
            patches.enter_context(patch.object(net, "plan", plan))

        for seq, (masks, _) in enumerate(DEMO, 1):
            if seq == CUT:
                checkpoint(room, trace, seq - 1)
                sockets = [p.link.sock for p in room.peers]
                room.peers[-1].network.force(seq, "snapshot", "cut")
            state = trace[seq] = room.step(masks=masks)
            require(state["seq"] == seq, "owner skipped a step")
            for player, (first, last) in GAPS.items():
                if seq == first - 1:
                    checkpoint(room, trace, seq)
                elif seq == last:
                    checkpoint(room, trace, seq, lagging=player)
                    require(blocked[player] == set(range(first, last + 1)), f"incomplete outage for P{player}")
                elif seq == last + 1:
                    hashes = checkpoint(room, trace, seq)
                    peer = room.peers[player - 2]
                    require(not peer.network.generation, f"P{player} needed a reconnect to recover")
                    require(first not in peer.verified, f"P{player} did not actually skip old snapshots")
                    result["gaps"][player] = dict(first=first, last=last, recovered=seq, hashes=hashes)
                    print(f"P{player} recovered at {seq} after {last - first + 1} missing steps", flush=True)

            if seq - 1 in LATE:
                # Publish the jump first. Then deliver the delayed full-weight state with
                # the simulation clock stopped and check that it cannot rewind the viewer.
                late = seq - 1
                require(late in delayed and trace[late]["plate"] != state["plate"], "missing reordering fixture")
                before = checkpoint(room, trace, seq, lagging=3 if seq == 509 else 0)
                require(time.perf_counter() < delayed[late], "late packet arrived before the observation")
                room.pump(delayed[late] - time.perf_counter() + 0.05)
                after = checkpoint(room, trace, seq, lagging=3 if seq == 509 else 0)
                require(before == after, "late packet changed the displayed state")
                result["reorder"].append(dict(delayed=late, retained=seq, player=5, state_hash=after[4]))
            if seq == CUT:
                replaced = [i for i, (p, sock) in enumerate(zip(room.peers, sockets), 2) if p.link.sock is not sock]
                require(replaced == [6], f"wrong reconnect targets: {replaced}")
                require(all(p.verified.get(seq) == state["state_hash"] for p in room.peers), "wrong rejoin baseline")
                result["reconnect"] = dict(player=6, seq=seq, hashes=checkpoint(room, trace, seq))

    check_route(trace)
    result["final"] = checkpoint(room, trace, len(trace))
    for player, peer in enumerate(room.peers, 2):
        net = peer.network.snapshot()
        missing = sorted(trace.keys() - peer.verified.keys())
        allowed = blocked.get(player, set())
        result["viewers"].append(dict(player=player, missing=missing, verified=len(trace) - len(missing), network=net))
        require(net["generation"] == net["reconnects"] == int(player == 6), f"unexpected reconnect for P{player}")
        require(net["dropped"] >= len(allowed), f"underreported drops for P{player}")
        unexpected = set(missing) - allowed - (set(LATE) if player == 5 else set())
        require(not unexpected, f"P{player} lost receipts outside injected faults: {unexpected}")
        for seq, s in trace.items():
            if seq in peer.verified:
                require(peer.verified[seq] == s["state_hash"], f"wrong P{player} hash at {seq}")


def main():
    directory = OUTPUT / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    path = directory / "recovery.json"
    result = dict(steps=len(DEMO), passed=False)
    try:
        with snapshot_room(0, players=6) as room:
            exercise(room, result)
        result["passed"] = True
    except Exception as exc:
        result["error"] = f"{type(exc).__name__}: {exc}"
        raise
    finally:
        path.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(path, flush=True)


if __name__ == "__main__":
    main()
