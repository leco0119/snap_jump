#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent, asynchronous HTTP controls over lossy Cloud Post Office rooms."""
import argparse
from datetime import datetime
import json

from check_duo import request
from check_mail_inputs import ROOT, audit_viewers, drive_live
from check_network import require
from post_checks import audit_coop


def check_route(trace, n, level, report):
    # Specify required paths independently of the demo's movement script.
    short = n == 2 and level == 7
    high = 0
    if level == 5:
        paths = ["AB"] if n == 2 else ["AB", "CD", "EF"]
    elif n == 6 and level == 6:
        high = trace[max(trace)]["mail"]["high"]
        paths = ["ABCF", "FEDBA"] if high == 1 else ["ABCEF", "FEDA"]
    elif short:
        paths = ["ABCD", "CDEF"]
    else:
        paths = ["ABCDEF"] * (1 if n == 2 or level == 6 else 3)
    legs = [paths]
    turn = next((t for t, s in trace.items() if s["mail"]["returning"]), None)
    require(bool(turn) == (level == 8), "wrong return phase")
    won = next(t for t, s in trace.items() if s["phase"] == "won")
    require(trace[won]["ready"] == (1 << n) - 1 and trace[won]["cleared"] == 1 << (level - 1),
            "incomplete finish or wrong progress bit")
    critical = {won}
    report.update(turn=turn, won=won, legs=[])
    for leg, routes in enumerate(legs):
        rows = {t: s for t, s in trace.items() if int(s["mail"]["returning"]) == leg}
        require(max(rows) - min(rows) + 1 == len(rows), "changed direction more than once")
        launches = []
        for i, path in enumerate(routes):
            ticks = [t for t, s in rows.items() if s["mail"]["flight"][i] and
                     (t-1 not in rows or not rows[t-1]["mail"]["flight"][i])]
            actual = "".join(chr(64 + rows[t]["mail"]["pos"][i]) for t in ticks)
            require(actual == path, f"letter {i+1} went {actual} instead of {path}")
            for j, t in enumerate(ticks):
                dest = ord(path[j+1])-64 if j+1 < len(path) else 7
                src = ord(path[j])-64
                duration = 30 if high == i+1 and src in (3,4) else 18
                for offset in range(duration):
                    m = trace[t+offset]["mail"]
                    require(m["flight"][i] == duration-offset and m["pos"][i] == src,
                            f"interrupted or duplicated flight at step {t+offset}")
                arrival = t + duration
                if arrival == turn:
                    require(dest == 7 and i == len(paths)-1, "premature reversal")
                else:
                    m = trace[arrival]["mail"]
                    require(not m["flight"][i] and m["pos"][i] == dest, f"wrong delivery at {arrival}")
                critical.update((t, arrival))
            launches.append(ticks)
        leg_data = {"routes": routes, "launches": launches}
        if n == 2 and level != 5:
            pads = "CDEF"
            settled = {}
            for pad in pads:
                p = ord(pad)-64
                settled[pad] = next(t for t, s in rows.items() if s["mail"]["pad"][s["mail"]["owners"][p-1]] == p)
            require(list(settled.values()) == sorted(settled.values()), "incorrect relay order")
            critical.update(settled.values())
            leg_data["settled"] = settled
        if len(routes) == 3:
            triple = [t for t, s in rows.items() if all(s["mail"]["flight"]) and
                      s["mail"]["pos"] == ([1,3,5] if level == 5 else [5,3,1])]
            require(triple, "three simultaneous handoffs never overlapped")
            critical.add(triple[len(triple)//2])
            leg_data["triple_steps"] = len(triple)
        report["legs"].append(leg_data)
    audit_coop(trace, n, level, report, critical)
    report["critical"] = sorted(critical)
    return critical


class InterruptDelivery:
    """Cut the final client twice without injecting any game state."""
    def __init__(self):
        self.cuts = []
        self.held = set()

    def __call__(self, test, tick, masks):
        room = test.room
        s = room.owner.state
        mail = s["mail"]
        express = s["level"] == 7
        if express:
            trio = mail["pos"] == [5,3,1] and all(t > 1 for t in mail["flight"])
            solo = len(masks) == 2 and mail["pos"] == [3,0,0]
            first = not self.cuts and (trio or solo) and mail["flight"][0] == 9
            second = (len(self.cuts) == 1 and mail["round"] == 3 and mail["swap"] == 1 and
                      not any(masks) and all(p["vx"] == 0 for p in s["players"]) and
                      any(p["y"] < 315 and p["vy"] > 0 for p in s["players"]))
            label = "handoff" if first else "crossing"
        else:
            final = len(masks)//2 - 1
            first = not mail["returning"] and mail["pos"][final] == 6 and mail["flight"][final] == 1
            # Disconnect while actually attached. Use an idle interval so the
            # usual input cancellation cannot eat the deliberate release edge.
            second = (len(self.cuts) == 1 and mail.get("box", {}).get("mode") == 5
                      and not any(masks) and not any(test.masks))
            label = "turn" if first else "hook"
        if first or second:
            # All peers verify the last pre-cut frame. Simulate the UI's release
            # on disconnect, including suppressing repeated keydown heartbeats.
            test.mark(label+"-before", s, {})
            self.before = mail
            self.cuts.append(tick)
            self.held = {i for i, mask in enumerate(masks) if mask}
            test.masks = (0,)*len(masks)
            request(room.ports[0], "network", cut=True)
        elif self.cuts and tick == self.cuts[-1] + 1:
            test.mark("resume-"+str(len(self.cuts)), s, {})
            if express:
                require(all(mail[k] == self.before[k] for k in ("pos","round","swap","owners","targets"))
                        and mail["flight"] == [max(0,t-1) for t in self.before["flight"]]
                        and not any(mail["net"]), "lost flight, assignment or stale net on resume")
            else:
                b = mail["box"]
                require(mail["returning"] and not any(mail["net"]), "stale net on resume")
                if len(self.cuts) == 1:
                    require(b["mode"] == 0 and not b["drops"], "lost outbound stamp")
                    if len(masks) == 6:
                        require(b["gear"] == self.before["reel"]["gear"] and
                                b["hook"] == b["rail_left"], "lost rope at the last stamp")
                else:
                    old = self.before["box"]
                    if len(masks) == 6:
                        require(b["gear"] == old["gear"] and b["clock"] != old["clock"] and
                                abs(b["hook"]-old["hook"]) <= 4, "rope moved during disconnect")
                    require(all(b[k] == old[k] for k in ("mode", "leg", "base", "top", "drops", "gate"))
                            and b["x"] == b["hook"] == s["players"][b["top"]]["x"]
                            and not (b["swing"] or b["run"]), "detached or lost parcel on resume")
        self.held = {i for i in self.held if masks[i]}
        return tuple(0 if i in self.held else mask for i, mask in enumerate(masks))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--players", type=int, choices=(2,6), nargs="+", default=[2,6])
    parser.add_argument("--levels", type=int, choices=range(5,9), nargs="+")
    parser.add_argument("--cuts", action="store_true", help="two 2-second disconnects in 2-3 or 2-4")
    parser.add_argument("--seed", type=int, default=20261229)
    args = parser.parse_args()
    if args.cuts and args.levels and not set(args.levels) <= {7, 8}:
        parser.error("--cuts applies only to 2-3 and 2-4")
    levels = args.levels or ([8] if args.cuts else [5,6,7,8])
    root = ROOT.parent / "post-network" / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    print(root, flush=True)
    results = {}
    for n in args.players:
        for level in levels:
            label = f"{n}p-2-{level-4}"
            directory = root / label
            directory.mkdir(parents=True)
            print(label, "starting", flush=True)
            try:
                interrupt = InterruptDelivery() if args.cuts else None
                trace, expected, report = drive_live(n, level, directory, args.seed, interrupt)
                if interrupt:
                    require(len(interrupt.cuts) == 2 and report["links"][-1]["reconnects"] == 2,
                            "both disconnects must reach the designated peer")
                    report["cut_steps"] = interrupt.cuts
                critical = check_route(trace, n, level, report)
                audit_viewers(n, directory, report, expected, critical)
                total = (n-1)*len(trace)
                restored = total - sum(map(len, report["viewer_skips"].values()))
                received = total - sum(map(len, report["missing_receipts"]))
                dropped = sum(p["dropped"] for p in report["links"])
                sent = sum(p["sent"] for p in report["links"])
                results[label] = dict(restored=restored, expected=total, received=received,
                                      dropped=dropped, sent=sent, hz=report.get("owner_hz"), won=report["won"],
                                      cuts=report.get("cut_steps"),
                                      turn=report["turn"], legs=report["legs"], shoulders=report.get("shoulders"),
                                      springs=report.get("springs"), exchange=report.get("exchange"),
                                      parcel=report.get("parcel"), bars=report.get("bars"),
                                      passes=report.get("passes"), reels=report.get("reels"))
                print(f"{label} restored {restored}/{total}, ACKs {received}, won {report['won']}", flush=True)
            except Exception as error:
                import traceback
                traceback.print_exc()
                results[label] = {"error": str(error) or type(error).__name__}
            (root / "report.json").write_text(json.dumps(results, indent=2), encoding="utf8")
    return int(any("error" in r for r in results.values()))


if __name__ == "__main__":
    raise SystemExit(main())
