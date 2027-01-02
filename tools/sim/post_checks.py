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

    if level == 6 and n >= 4:
        high = trace[max(trace)]["mail"]["high"]
        check(high in (1, 2), "no high route selected")
        hits = []
        middle = (2, 3) if n == 6 else (1, n-2)
        for light, rider, base, x in ((1, 1, 0, 92), (32, n-2, n-1, 388),
                                      (4, middle[high-1], middle[2-high], 240)):
            thrown = moment(lambda s, m: m["launched"] & (1 << rider) and
                            (light != 4 or m["pos"] == [3, 4, 0]), "no rider on this spring")
            before = trace[thrown-1]
            critical.add(thrown-1)
            check(before["players"][rider]["support"] == base and before["mail"]["net"][base] == 12,
                  "launch without shoulder or full charge")
            hit = moment(lambda s, m: m["seals"] & light, "missing switch", thrown)
            p = trace[hit]["players"][rider]
            check(p["y"] <= 126 and abs(p["x"]-x) <= 26, "remote switch hit")
            if light == 4:
                check(before["mail"]["pos"] == [3, 4, 0] and not any(before["mail"]["flight"]),
                      "middle jump before both letters arrived")
                check(all(s["mail"]["high"] == high for t, s in trace.items() if t >= hit),
                      "high letter changed after selection")
            else:
                letter = int(light == 32)
                check(not any(s["mail"]["flight"][letter] for t, s in trace.items() if t < hit),
                      "letter bypassed an end switch")
            hits.append([thrown, hit])
        launch = moment(lambda s, m: m["flight"][high-1] == 30, "missing high toss")
        landing = launch + 30
        critical.add(landing)
        base, pad = (n-1, 6) if high == 1 else (0, 1)
        catch = trace[landing]
        if n == 4:
            x = catch["players"][base]["x"]
            check(x >= 444 if high == 1 else x <= 36, "high delivery away from the rim")
        else:
            rider = 2 if n == 5 else (4 if high == 1 else 1)
            check(catch["players"][rider]["support"] == base, "missing tower at high catch")
        check(catch["mail"]["net"][base] == 12 and catch["mail"]["pos"][high-1] == pad,
              "high delivery without a full net")
        if n < 6:
            low = 2-high
            t = moment(lambda s, m: m["flight"][low] == 18, "missing low pass", hits[2][1])
            check(not trace[t]["mail"]["high_net"] & (1 << low) and
                  trace[t+18]["mail"]["pos"][low] == 7-pad, "low pass required a low net")
        report.update(springs=hits, high=high)
    elif level == 6:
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
        if n == 3:
            skipped = trace[max(trace)]["mail"]["skip"]
            for bit, pad in enumerate((1, 3)):
                t = moment(lambda s, m: m["pos"][0] == pad and m["flight"][0] == 18,
                           "missing throw after spring")
                dest = pad + 1 + ((skipped >> bit) & 1)
                check(all(trace[t+i]["mail"]["dest"][0] == dest for i in range(18)) and
                      trace[t+18]["mail"]["pos"][0] == dest, "redirected pass after release")
        if n == 2:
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
        if n >= 3:
            # Base and operator by leg. Shared riders leave the handle
            # to a solo carrier when they work on the other crew.
            crews = {
                3: [(0, 0), (2, 2)],
                4: [(3, 2), (1, 0)],
                5: [(1, 1), (0, 4), (3, 3)],
                6: [(1, 0), (5, 4), (3, 2)],
            }[n]
            prior, changes = 0, []
            for t, s in trace.items():
                mail = s["mail"]
                b, lever = mail.get("box", {}), mail.get("reel")
                leg = b.get("leg", 0)
                gear = b.get("gear", lever["gear"] if lever else 0)
                if lever:
                    check((lever["base"], lever["top"]) == crews[leg] and lever["gear"] == gear,
                          "wrong crew or inconsistent stop")
                    check(t >= turn or (n == 6 and mail["pos"][2] >= 3), "early winding")
                    check(lever["y"] == (228 if lever["base"] == lever["top"] else 180),
                          "handle at wrong height")
                    if b:
                        check(set(crews[leg]).isdisjoint((b["top"], b["base"])),
                              "carrier also operating the reel")
                if gear and gear != prior:
                    before = trace[t-1]
                    lever = before["mail"]["reel"]
                    player = before["players"][lever["top"]]
                    check(lever["side"] == gear and player["vy"] < 0 and
                          abs(player["y"]-51-lever["y"]) <= 11, "changed rope without a jump")
                    changes.append((t, leg, gear))
                    critical.add(t)
                prior = gear
                if not b:
                    continue
                old = trace[t-1]["mail"].get("box")
                if not old:
                    check(gear == trace[t-1]["mail"].get("reel", {}).get("gear", 0),
                          "lost preselected stop")
                    check(b["hook"] == b["rail_left"], "empty hook started away from bumper")
                elif old["leg"] != leg:
                    check(not gear and not b["clock"], "retained previous stop")
                elif old["gear"] and not (old["gate"] or b["gate"]):
                    check(abs(old["hook"]-b["hook"]) <= 4, "hook teleported across a turn")
                if b["mode"] == 5:
                    check(gear, "boarded an idle hook")
            check([leg for _, leg, _ in changes] == list(range(len(crews))), "missing rope handoff")
            report["reels"] = changes
        previous = None
        events = []
        bars, trips = [], []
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
            if mode == 5:
                check(not gate and b["hook"] == b["x"] and s["players"][b["top"]]["y"] == 204,
                      "rider detached from hook")
            if mode == 2 and not gate and previous[1] != 2:
                check(previous[1] == 5 and b["x"] < b["bar"] and b["swing"] in (-1, 1),
                      "release did not come from the hook")
                trips.append(b["swing"])
            if mode == 7:
                check(not gate and s["players"][b["top"]]["support"] == b["base"],
                      "settling on the wrong hat")
                if previous[1] != 7:
                    before = trace[t-1]["mail"]["box"]
                    check(previous[1] == 2 and before["landing"] == b["x"] and
                          abs(s["players"][b["base"]]["x"]-b["x"]) <= 30, "missed projected catch")
            if gate and not previous[2]:
                check(previous[1] == 7 and not s["players"][b["base"]]["vx"],
                      "load was not braked before locking")
                check(mode == 1 and b["x"] < b["bar"] and
                      s["players"][b["base"]]["x"] < b["bar"], "no catch beyond bar")
                bars.append(t)
            if mode == 1:
                check(s["players"][b["top"]]["support"] == b["base"], "parcel afloat")
            if mode == 3 and previous[1] == 3:
                check(previous[3] == drops, "repeated drop")
            previous = event
        check(len(bars) == (n+1)//2 and mode == 4 and leg == len(bars)-1 and b["x"] == 55,
              "parcel never reached A")
        if n >= 3:
            check(trips == [1 if gear == 1 else -1 for _, _, gear in changes],
                  "wrong approach for selected rope")
        else:
            check(trips == [1], "wrong approach")
        check(not drops, "unexpected dropped load")
        report.update(parcel=events, bars=bars, passes=trips)
