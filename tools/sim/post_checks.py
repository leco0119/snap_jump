# SPDX-License-Identifier: Apache-2.0
"""Check game events, independent of demo timings and snapshot delivery order."""


def audit_coop(trace, n, level, report, critical):
    def check(ok, why):
        if not ok:
            raise AssertionError(f"{n}P 2-{level-4}: {why}")

    def moment(predicate, reason, after=0):
        t = next((t for t, s in trace.items() if t > after and predicate(s, s["mail"])), None)
        check(t, reason)
        critical.add(t)
        return t

    if level == 6:
        hits = []
        for pad, seals in [(1, 1), (3, 5), (5, 21)]:
            rider, base = pad % n, (pad - 1) % n
            thrown = moment(lambda s, m: m["spring"] == pad and m["launched"] == 1 << rider,
                            f"no catapult from {pad}")
            before = trace[thrown-1]
            check(before["players"][rider]["support"] == base and before["mail"]["net"][base] == 12,
                  "launch without shoulder or full charge")
            hit = moment(lambda s, m: m["seals"] == seals, "missing switch", thrown)
            p = trace[hit]["players"][rider]
            check(p["y"] <= 126 and abs(p["x"] - (92 + (pad-1)*74)) <= 26, "remote switch hit")
            check(all(not any(s["mail"]["flight"]) for t, s in trace.items()
                      if s["mail"]["pos"][0] == pad and t <= hit), "letter bypassed a switch")
            land = moment(lambda s, m: not m["launched"] and m["pad"][rider] == pad + 1,
                          "rider missed the receiving pad", hit)
            critical.add(thrown - 1)
            hits.append([thrown, hit, land])
        if n in (2, 6):
            early = moment(lambda s, m: m["net"][:2] == [12, 12], "missing early attempt")
            miss = moment(lambda s, m: not m["net"][0], "no early release", early)
            m = trace[miss]["mail"]
            check(miss < hits[0][0] and m["spring"] == 1 and not m["launched"] and not m["seals"],
                  "early release moved a player or letter")
        report["springs"] = hits

    if level == 7:
        # Specify the intended physical pairs separately from the control script.
        # A repeated hat on an old pad must not count as arrival.
        plan = [
            (1, list(range(1, n, 2)), [2,0,0]),
            (3 if n <= 3 else 7-n, [3] if n <= 3 else [4] if n == 4 else [2,4],
             [4,0,0] if n <= 3 else [6,4,2 if n == 6 else 0]),
            (4 if n == 2 else 7-n, [4] if n == 2 else [p for p in (1,3,5) if p >= 7-n],
             [7,7,5] if n == 6 else [7,5,0]),
        ]
        changes = []
        owners = list(range(n))
        exchanges = report["exchange"] = []
        for t, s in trace.items():
            current = (s["mail"]["round"], s["mail"]["swap"])
            if not changes or changes[-1] != current:
                changes.append(current)
        check(changes == [(0,0),(1,1),(1,2),(2,1),(2,2),(3,1),(3,2)], "wrong phase sequence")
        for r, (first, pairs, resting) in enumerate(plan, 1):
            start = moment(lambda s, m: m["round"] == r and m["swap"] == 1, "missing swap")
            end = moment(lambda s, m: m["round"] == r and m["swap"] == 2, "missing relock")
            check(1 in trace[start-1]["mail"]["flight"], "swap did not start on arrival")
            critical.add(start-1)
            participants = []
            for p in pairs:
                a, b = (p-1) % n, p % n
                participants.append((owners[a], owners[b]))
                owners[a], owners[b] = owners[b], owners[a]
            targets = [0]*n
            for p in range(first, first+n):
                targets[owners[(p-1)%n]] = p
            expected = [owners[i % n] for i in range(6)]
            for t in range(start, end+1):
                m = trace[t]["mail"]
                check(m["pos"] == resting and not any(m["flight"]) and m["owners"] == expected,
                      "letter or station moved during exchange")
                check(not (m["armed"] or m["release"] or any(m["net"])), "stale charge")
                if t < end:
                    check(m["targets"] == targets, "wrong active group of pads")
            check(trace[end]["mail"]["pad"] == targets, "wrong landing pads")
            if r == 1:
                bump = moment(lambda s, m: 0 < s["players"][1]["x"]-s["players"][0]["x"] <= 31 and
                              s["players"][0]["y"] == s["players"][1]["y"], "no contact", start)
                check(bump < end, "late contact")
                report["bump"] = bump
            def crossed(s, m):
                ps = s["players"]
                return all(ps[a]["x"] > ps[b]["x"] and
                           (ps[a]["y"] > ps[b]["y"] if r == 2 else ps[a]["y"] < ps[b]["y"])
                           for a,b in participants)
            cross = moment(crossed, "no crossover", start)
            check(cross < end, "late crossover")
            exchanges.append(dict(start=start, cross=cross, end=end, targets=targets, parked=resting))
        if n == 6:
            lock = exchanges[0]["end"]
            held = moment(lambda s, m: m["pos"] == [5,3,1] and not any(m["flight"]) and
                          all(s["players"][i]["support"] == i+1 for i in (0,2,4)),
                          "missing three shoulder pairs", lock)
            jump = moment(lambda s, m: all(s["players"][i]["vy"] < 0 and
                          s["players"][i]["support"] == -1 for i in (0,2,4)), "no jump off", held)
            restored = moment(lambda s, m: m["pad"] == [2,1,4,3,6,5] and m["pos"] == [5,3,1] and
                              not any(m["flight"]), "letter sent before restaffing", jump)
            report["shoulders"] = [held, jump, restored]

    if level == 8:
        turn = moment(lambda s, m: m["returning"], "no parcel")
        check(trace[turn-1]["mail"]["flight"][n//2-1] == 1, "early turnaround")
        critical.add(turn-1)
        previous = None
        events = []
        bars = []
        for t in range(turn, max(trace)+1):
            s = trace[t]
            m = s["mail"]
            check(not (m["armed"] or m["release"] or any(m["net"]) or any(m["pos"]) or
                       any(m["flight"]) or any(m["end"])), "net carried into return")
            b = m["box"]
            event = [b[k] for k in ("leg", "mode", "gate", "drops")]
            if event != previous:
                critical.add(t)
                events.append([t] + event)
            leg, mode, gate, drops = event
            if not previous:
                check(event == [0,0,0,0] and b["x"] == 425, "parcel did not start at F")
            elif leg != previous[0]:
                check(leg == previous[0]+1 and previous[2] and not gate and mode in (0,1),
                      "skipped a transfer")
            if gate and not previous[2]:
                check(mode == 2 and s["players"][b["top"]]["y"] <= 248, "walked through bar")
                bars.append(t)
            if mode == 1:
                check(s["players"][b["top"]]["support"] == b["base"], "parcel afloat")
            if mode == 3 and previous[1] == 3:
                check(previous[3] == drops, "repeated drop")
            previous = event
        check(len(bars) == (n+1)//2 and mode == 4 and leg == len(bars)-1 and b["x"] == 55,
              "parcel never reached A")
        if n in (2,6):
            check(drops == 1 and [e[2] for e in events[:5]] == [0,1,2,3,1],
                  "missing drop and remount")
        report.update(parcel=events, bars=bars)
