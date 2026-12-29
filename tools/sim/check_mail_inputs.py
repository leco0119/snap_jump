#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Drive 2-3 through each independent HTTP input. Hold the clock at remote edges."""

import argparse
import json
import time
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from datetime import datetime

from check_duo import HERE, request
from check_mail_demo import EXCHANGES, WIN, check_exchange, expected_owners
from check_network import require
from check_six_inputs import Live
from duo_http import MAIL_ACTION, MAIL_LEVEL
from duo_snapshot import snapshot_room
from mail_demo import frames

ROOT = HERE.parents[1] / ".codex-runs" / "mail-inputs"
MARKS = {
    2: {56:"early", 116:"launch", 341:"at-C", 466:"at-D", 655:"second-letter",
        791:"at-E", 996:"at-F", 1105:"stamped", WIN[2]:"won"},
    6: {463:"shoulders", 493:"jump-off", 590:"six-nets",
        591:"triple", 600:"in-flight", 609:"landed", 749:"stamp-1", 869:"stamp-2",
        1069:"stamp-3", WIN[6]:"won"},
}
for roster, phases in EXCHANGES.items():
    for number, (start, end, _, _) in enumerate(phases, 1):
        # The second and third six-player triggers coincide with delivery events.
        MARKS[roster].setdefault(start, f"exchange-{number}")
        MARKS[roster][(start + end)//2] = f"crossing-{number}"
        MARKS[roster][end] = f"settled-{number}"


def check_point(n, name, s):
    m = s["mail"]
    pos, flight = m["pos"], m["flight"]
    if name == "won":
        require(s["phase"] == "won" and s["ready"] == (1<<n)-1 and s["cleared"] == 64, name)
    if n == 2:
        if name.startswith("at-"):
            target = ord(name[-1]) - 64
            require(m["pad"][m["owners"][target-1]] == target, name)
        if name == "early":
            require(pos == [1,0,0] and not any(flight), name)
        if name == "launch":
            require(flight == [18,0,0], name)
        if name == "second-letter":
            require(pos == [7,3,0], name)
        if name == "stamped":
            require(pos == [7,7,0], name)
    else:
        riders = s["players"][::2]
        if name == "shoulders":
            require([p["support"] for p in riders] == [1,3,5], name)
            require(m["pad"] == [0,1,0,3,0,5], "rider counted as receiver")
            require(pos == [5,3,1] and not any(flight), "early release sent a letter")
        if name == "jump-off":
            require(all(p["support"] == -1 and p["vy"] < 0 and p["vx"] > 0 for p in riders), name)
        if name == "six-nets":
            require(m["pad"] == [2,1,4,3,6,5] and m["net"] == [12]*6, name)
        if name in ("triple","in-flight"):
            require(pos == [5,3,1] and flight == [18 if name == "triple" else 9]*3, name)
        if name == "landed":
            require(pos == [6,4,2] and not any(flight), name)
        if name.startswith("stamp-"):
            require(pos.count(7) == int(name[-1]), name)


def run(n, output):
    report = {"count": n, "profile": "poor", "seed": 20261229}
    expected = {}
    with snapshot_room(0, level=MAIL_LEVEL, players=n, profile="poor", trace_dir=output) as room:
        test = Live(room, report)
        for invalid in ({"mask": 8}, {"cancel": 1}, {"cancel": False}, {"cancel": True, "mask": 0}):
            request(room.ports[-1], "input", status=400, **invalid)
        for tick, masks in enumerate(frames(n), 1):
            test.refresh()
            if masks != test.masks:
                if tick > 1 and s["mail"]["swap"] == 1 and not any(masks) and 4 in test.masks:
                    # Each exchange clears every remote input queue. Releasing
                    # that stale hold unlocks the browser, with no new wire edge.
                    for seat, held in enumerate(test.masks):
                        if held:
                            test.post(seat, 0)
                    test.masks = masks
                else:
                    test.inputs(masks)
            s = room.step()  # No owner-injected masks or demo command.
            expected[tick] = room.owner.signature
            require(s["tick"] == tick and not s["demo"], f"wrong tick at {tick}")
            for number, (begin, end, _, _) in enumerate(EXCHANGES[n], 1):
                if begin <= tick <= end:
                    check_exchange(n, s["mail"], number, 1 if tick < end else 2)
            if tick in MARKS[n]:
                name = MARKS[n][tick]
                check_point(n,name,s)
                test.mark(name,s,{"level": MAIL_LEVEL})
                test.marks[name].update(mail=s["mail"], ready=s["ready"], phase=s["phase"])
                if name in ("shoulders","in-flight","at-C","won"):
                    for seat, port in enumerate(room.ports):
                        (output / f"{n}-{name}-p{seat+1}.png").write_bytes(request(port,"frame")[0])
        test.mark("end",s,{"phase":"won"})
        report["missing_receipts"] = [sorted(expected.keys() - p.verified.keys()) for p in room.peers]
        report["verified"] = [room.seq - len(missing) for missing in report["missing_receipts"]]
        report["steps"] = room.seq
        report["all_posts"] = sum(test.posts)
        report["links"] = [p.network.snapshot() for p in room.peers]
        require(all(test.posts), "a seat never sent HTTP inputs")

        # Change chapter with the same sockets and preserve the independent stamp.
        for code, level in [(81,1),(MAIL_ACTION,MAIL_LEVEL)]:
            request(room.ports[0], "control", code=code)
            s = room.step()
            test.mark(f"switch-{level}",s,{"level":level,"cleared":64})
        for _ in range(10):
            test.refresh()
            room.step()
        # With a full net on both sides, clearing inputs must not act as key-up.
        test.inputs((4,)*n)
        for _ in range(13):
            test.refresh()
            s=room.step()
        require(s["mail"]["net"][:n]==[12]*n,"nets not ready")
        test.mark("before-cut",s,{})
        request(room.ports[0], "network", cut=True)
        test.masks=(0,)*n
        s=room.step()
        test.mark("resumed",s,{})
        require(not any(s["mail"]["flight"]) and not any(s["mail"]["net"]) and
                s["mail"]["pos"] == [1,0,0], "synthetic mail release on reconnect")
        report["same_pids_after_cut"] = list(room.pids) == list(test.pids)

    audit_viewers(n, output, report, expected, MARKS[n])


def audit_viewers(n, output, report, expected, critical):
    # Read each process's own post-decode log after shutdown. The reverse path
    # resends only six receipts, so ACK coverage alone cannot identify a skipped step.
    report["viewer_skips"] = {}
    for seat in range(2, n + 1):
        seen = set()
        for row in (output / f"{n}p-viewer-{seat}.log").read_text(encoding="ascii").splitlines():
            seq, state_hash, cleared = row.split()
            tick = int(seq)
            if tick in expected:
                require([state_hash, int(cleared)] == expected[tick], f"P{seat} mismatch at {tick}")
                seen.add(tick)
        skipped = sorted(expected.keys() - seen)
        report["viewer_skips"][seat] = skipped
        require(not (set(skipped) & set(critical)), f"P{seat} missed a handoff")
        print(f"{n}P viewer {seat}: restored {len(seen)}/{len(expected)}, "
              f"no receipt for {report['missing_receipts'][seat-2]}, skipped {skipped}")
    (output / f"inputs-{n}.json").write_text(json.dumps(report, ensure_ascii=False, indent=2),encoding="utf8")


def drive_live(n, level, output, seed=20261229, interrupt=None):
    """Submit all edges at their scripted ticks without waiting for any guest ACK."""
    report = {"level": level, "count": n, "profile": "poor", "seed": seed, "realtime": True}
    trace, expected = {}, {}
    with snapshot_room(0, level=level, players=n, profile="poor", trace_dir=output, seed=seed) as room:
        test = Live(room, report)
        # Match the browser's independent, ordered request queue per port. Blocking
        # on six HTTP refreshes in the physics thread would slow down the owner.
        with ExitStack() as stack:
            clients = [stack.enter_context(ThreadPoolExecutor(max_workers=1)) for _ in room.ports]
            posts = []
            for tick, masks in enumerate(frames(n, level), 1):
                if interrupt is not None:
                    masks = interrupt(test, tick, masks)
                for seat, (old, new) in enumerate(zip(test.masks, masks)):
                    if old != new or (new and tick % 10 == 0):
                        posts.append(clients[seat].submit(test.post, seat, new))
                test.masks = masks
                s = trace[tick] = room.step()
                require(not s["demo"] and s["tick"] == tick and s["level"] == level,
                        f"unexpected level or clock at {tick}")
                if tick == 1:
                    start = time.perf_counter()
                expected[tick] = room.owner.signature
            elapsed = time.perf_counter() - start
            report["owner_hz" if interrupt is None else "hz_including_pauses"] = round((room.seq - 1) / elapsed, 2)
            for response in posts:
                response.result()
        room.pump(0.35)
        report["steps"] = room.seq
        report["missing_receipts"] = [sorted(expected.keys() - p.verified.keys()) for p in room.peers]
        report["links"] = [p.network.snapshot() for p in room.peers]
        with (output / f"{n}p-owner.jsonl").open("w", encoding="utf8") as log:
            for row in trace.values():
                log.write(json.dumps(row, ensure_ascii=False) + "\n")
        test.mark("end", s, {"phase": "won"})
        require(all(test.posts), "a seat never submitted input")
    return trace, expected, report


def continuous(n, output):
    trace, expected, report = drive_live(n, MAIL_LEVEL, output)
    critical = set()
    # Live input timings vary. Verify all six state transitions in order and
    # audit every waiting frame, including the last, staggered landing.
    report["exchanges"] = []
    previous = (0, 0)
    for tick, s in trace.items():
        m = s["mail"]
        number, phase = m["round"], m["swap"]
        stage = (number, phase)
        require(m["owners"] == expected_owners(n, number), f"wrong assignments at {tick}")
        if stage != previous:
            old_round, old_phase = previous
            wanted = (old_round, 2) if old_phase == 1 else (old_round + 1, 1)
            require(stage == wanted, f"skipped exchange at {tick}: {previous} -> {stage}")
            if phase == 1:
                report["exchanges"].append([tick])
            else:
                report["exchanges"][-1].append(tick)
                critical.add((report["exchanges"][-1][0] + tick)//2)
            critical.add(tick)
        if phase == 1 or stage != previous:
            check_exchange(n, m, number, phase)
        previous = stage
    require(previous == (3, 2), "missing final exchange")
    if n == 2:
        check_point(2, "early", trace[56])
        critical.add(56)
        # A delayed stop can settle later than the barrier-driven reference.
        # Require the right seat to stand still at each pad before the relay.
        report["settled"] = {}
        for pad in range(3, 7):
            tick = next(t for t, s in trace.items()
                        if s["mail"]["pad"][s["mail"]["owners"][pad-1]] == pad)
            report["settled"][chr(64 + pad)] = tick
            critical.add(tick)
    else:
        for tick, name in ((475, "shoulders"), (501, "jump-off"), (587, "six-nets")):
            check_point(6, name, trace[tick])
            critical.add(tick)
    starts = [[t for t, state in trace.items() if state["mail"]["flight"][i] == 18]
              for i in range(3 if n == 6 else 2)]
    report["launch_steps"] = starts
    for letter, ticks in enumerate(starts):
        require(len(ticks) == (6 if n == 6 else 4), f"wrong handoff count: {starts}")
        for tick in ticks:
            m = trace[tick]["mail"]
            if n == 2 and m["pos"][letter] >= 3:
                require(report["settled"][chr(64 + m["pos"][letter])] < tick, "sent before settling")
            dest = 7 if m["pos"][letter] == m["end"][letter] else m["pos"][letter] + 1
            require(trace[tick+18]["mail"]["pos"][letter] == dest, f"mail {letter} lost at {tick}")
            critical.update((tick, tick + 18))
    if n == 6:
        times = [starts[0][4], starts[1][2], starts[2][0]]
        report["three_in_air_steps"] = sum(all(s["mail"]["flight"]) for s in trace.values()
                                           if s["mail"]["pos"] == [5, 3, 1])
        require(report["three_in_air_steps"] > 0, f"no overlapping flight: {times}")
        require(max(times) + 18 == report["exchanges"][1][0],
                "second exchange did not wait for all three letters")
    report["won"] = next(t for t, s in trace.items() if s["phase"] == "won")
    critical.add(report["won"])
    print(f"{n}P {report['owner_hz']} Hz, exchanges {report['exchanges']}, "
          f"launch ticks {starts}, won {report['won']}")
    audit_viewers(n, output, report, expected, critical)


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--realtime", action="store_true", help="keep advancing physics during input delivery")
    args = parser.parse_args()
    out=ROOT / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    out.mkdir(parents=True)
    print(out,flush=True)
    for count in (2,6):
        (continuous if args.realtime else run)(count,out)
    print("PASS live weak-network mail inputs" if args.realtime else
          "PASS independent mail input, handoffs, chapter switch, disconnect")
