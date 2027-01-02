#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check all 20 Cloud Post Office routes and restore every native snapshot."""

import tempfile
import zlib
from itertools import permutations
from pathlib import Path

from duo import PROJECT, GenericHostRuntime
from duo_codec import Codec
from mail_demo import JUMP, LEFT, RIGHT, frames
from post_checks import audit_coop


def itineraries(count, level):
    """Each digit is one pad that must dispatch the letter, including the stamp."""
    if level == 5:
        return ("12", "123", "12 34", "123 45", "12 34 56")[count - 2].split()
    if level == 6:
        if count >= 4:
            return ["1236", "65421" if count==6 else "6541"]
        return ["123456"]
    if level == 7 and count <= 3:
        return ["1234", "3456"]
    return ["123456"] * (count // 2)


def play(host, inputs, omit=None, *, jumper=False):
    for tick, masks in enumerate(inputs, 1):
        for seat, mask in enumerate(masks):
            # Five-player #3 builds either high net by jumping to it.
            # The other roles are tested with directional jumps intact.
            if seat == omit and (mask == JUMP or jumper):
                mask &= ~JUMP
            host.action(32 + 8 * seat + mask, True)
        host.step(False, False, False)
        yield tick


def stagger_triple(host, codec, packet, check):
    """At A/C/E allow the three senders to release in any order, well apart."""
    for order in permutations(range(3)):
        codec.load(packet)
        keys, parked = [JUMP]*6, [5,3,1]
        for index, letter in enumerate(order):
            # Owners of E/C/A after the first exchange are seats 6/4/2.
            keys[5-2*letter] = 0
            parked[letter] += 1
            for _ in play(host, [keys]*22):
                pass
            mail = host.metadata()["mail"]
            check(mail["pos"] == parked and not any(mail["flight"]), "staggered landing")
            if index == 2:
                check((mail["round"],mail["swap"]) == (2,1) and not mail["armed"],
                      "exchange before all three letters settled")
            else:
                # Even the player at F cannot stamp a parked letter early.
                keys[4-2*letter] = 0
                for _ in play(host, [keys]*20):
                    pass
                mail = host.metadata()["mail"]
                check(mail["pos"] == parked and not any(mail["flight"]) and mail["round"] == 1,
                      "early release let a parked letter through")
    codec.load(packet)


def check_express_snapshots(host, codec, packet, count, check):
    """Fork the safe route once. Every bounce tick and either catcher must restore."""
    idle = (0,) * count
    start = host.metadata()["mail"]
    sender, receiver = start["owners"][2:4]
    urgent = 0 if count <= 3 else 1

    def restore():
        saved = codec.pack_bytes()
        state = host.metadata()
        codec.load(packet)
        codec.load(saved)
        check(host.metadata() == state and codec.pack_bytes() == saved, "lost express state")
        return saved

    def reject(saved, changes):
        raw = bytearray(saved[:-4])
        for offset, value in changes.items():
            raw[offset] = value
        bad = bytes(raw) + zlib.crc32(raw).to_bytes(4, "little")
        for method, args in ((codec.load, (bad,)), (codec.smooth, (bad, 0.5))):
            try:
                method(*args)
            except ValueError:
                check(codec.pack_bytes() == saved, "invalid express snapshot changed live state")
            else:
                check(False, "invalid express packet accepted")

    # Both couriers release. With D closed the winged letter rebounds twice.
    for tick in play(host, [idle] * 169):
        mail = host.metadata()["mail"]
        check(mail["bounce"] == 169 - tick and not mail["rescuer"] and
              mail["pos"][urgent] == 3 and not mail["flight"][urgent], "bad miss countdown")
        saved = restore()
        if tick == 1:
            drop = saved
            reject(drop, {11: drop[11] | 128})  # Reserved bit.
            reject(drop, {12: drop[12] + 4})  # One tick too long.
            reject(drop, {11: drop[11] | ((sender + 1) << 2)})  # Already caught.
            reject(drop, {22: drop[22] | (1 << receiver)})  # Net still open.
            reject(drop, {28 + urgent: 4 << 5})  # Already at D.
    for seat, direction in ((sender, RIGHT), (receiver, LEFT)):
        codec.load(drop)
        keys = list(idle)
        keys[seat] = JUMP | direction
        for _ in play(host, [idle] * 22 + [keys] * 10):
            mail = host.metadata()["mail"]
            caught = restore()
            if mail["rescuer"]:
                break
        check(mail["rescuer"] == seat + 1 and not mail["bounce"] and
              mail["pos"][urgent] == 4, "wrong rescuer after reload")
        if mail["round"] == 2:
            check(mail["targets"][seat] == 4, "rescuer lost the new assignment")
        other = next((i + 1 for i in range(count) if i not in (sender, receiver)), 7)
        reject(caught, {11: (caught[11] & 3) | (other << 2)})
    codec.load(packet)


def check_spring(host, codec, packet, count, check):
    """Fork each staffed pair before the rider mounts, including reused hats."""
    start = host.metadata()["mail"]
    pad = start["spring"]
    base, rider = start["owners"][pad-1:pad+1]

    def hold(ticks=1, low=0, high=0):
        keys = [0] * count
        keys[base], keys[rider] = low, high
        for _ in play(host, [keys]*ticks):
            pass
        return host.metadata()["mail"]

    def parked(mail):
        check(not mail["launched"] and not any(mail["flight"]) and
              mail["pos"] == start["pos"] and mail["seals"] == start["seals"],
              f"early release at {pad} moved the letter, switch or passenger")

    hold()
    hold(12, JUMP, JUMP)
    empty = hold(high=JUMP)
    parked(empty)
    check(not empty["recoil"] and empty["net"][rider] == 12, "empty shoulder bounced")
    hold()
    hold(23, high=LEFT | JUMP)
    hold(41)
    seated = host.metadata()["players"][rider]
    check(seated["support"] == base, "wrong spring pair")
    for duration in (1, 11):
        hold(duration, JUMP)
        short = hold()
        parked(short)
        check(short["recoil"] == 12 and not short["armed"], "missing light rebound")
        for left in range(12, 0, -1):
            state, saved = host.metadata(), codec.pack_bytes()
            check(state["mail"]["recoil"] == left and state["players"][rider] == seated,
                  "rebound changed the rider's input, position or support")
            codec.load(packet)
            codec.load(saved)
            check(host.metadata() == state and codec.pack_bytes() == saved, "lost rebound")
            # The base may start charging again on the very next tick.
            parked(hold(low=JUMP if duration == 11 else 0))
    full = hold()
    check(not full["recoil"] and full["launched"] == 1 << rider and not any(full["flight"]),
          "rebound interrupted the next launch or sent the letter too")
    # The packed effects timer cannot be used to freeze a player as if wet.
    bad = bytearray(packet[:-4])
    if count == 2:
        bad[31 + 16*rider + 15] = 21
    else:
        bad[32 + 10*rider + 9] = 21 << 1  # motion bits 25..30
    saved = codec.pack_bytes()
    try:
        codec.load(bytes(bad) + zlib.crc32(bad).to_bytes(4, "little"))
    except ValueError:
        check(codec.pack_bytes() == saved, "bad recoil packet changed live state")
    else:
        check(False, "invalid recoil timer accepted")
    codec.load(packet)


def check_first_groups(host, codec, packet, count, check):
    """2-1: any group can stamp first and keep it while a neighbour retries."""
    def advance(ticks):
        for _ in play(host, [keys]*ticks):
            pass
        return host.metadata()["mail"]

    for order in permutations(range(count//2)):
        codec.load(packet)
        mail = host.metadata()["mail"]
        keys = [0]*count
        expected = mail["pos"][:]
        for index in order:
            first, stop = mail["start"][index]-1, mail["end"][index]
            # The next pad hasn't opened its net yet. Neither this group
            # nor any already-stamped neighbour should have to start over.
            keys[first] = JUMP
            advance(12)
            keys[first] = 0
            mail = advance(21)
            check(mail["pos"] == expected and not any(mail["flight"]),
                  f"closed net disturbed the group order {order} at {index}")
            keys[first:stop] = [JUMP]*(stop-first)
            advance(12)
            for sender in range(first, stop):
                keys[sender] = 0
                mail = advance(19)
                expected[index] = 7 if sender == stop-1 else sender+2
                check(mail["pos"] == expected and not any(mail["flight"]),
                      f"lost a stamp in group order {order} at {sender}")
        advance(20)
        check(host.metadata()["phase"] == "won", f"unfinished order {order}")
    codec.load(packet)


def check_wrong_base(host, codec, packet, count, check):
    """Even an empty hat on the next carrier cannot bypass a handoff."""
    start = host.metadata()
    box = start["mail"]["box"]

    def rider(mask):
        keys = [0]*count
        keys[box["top"]] = mask
        return keys

    # D has just unlocked the hook in the small rosters. Remove the
    # receiver's passenger and park D under the wrong landing.
    idle = rider(0)
    for _ in play(host, [idle]*70):
        pass
    leave = idle[:]
    if box["next_top"] != box["top"]:
        leave[box["next_top"]] = LEFT | JUMP
    for _ in play(host, [leave]*23 + [idle]*50):
        pass
    wait = (-host.metadata()["mail"]["box"]["clock"]-36) % 114
    for _ in play(host, [idle]*wait + [rider(JUMP)]*8 + [idle]*60 + [rider(JUMP)] + [idle]*25):
        pass
    state = host.metadata()
    missed = state["mail"]["box"]
    check(state["players"][box["top"]]["support"] == box["next_base"] and
          missed["mode"] == 3 and missed["drops"] == 1 and not missed["leg"] and
          not missed["gate"] and missed["x"] > missed["bar"], "wrong base stole a catch")
    codec.load(packet)


def check_trolley(host, codec, packet, count, check):
    """Try both passes for every roster and bar, starting at real pickups."""
    start = host.metadata()
    box = start["mail"]["box"]
    leg = box["leg"]
    period = 188 if count == 2 else (114, 134, 112)[leg]

    def move(ticks, rider=0, base=0, waiting=0):
        keys = [0]*count
        keys[box["top"]], keys[box["base"]] = rider, base
        if waiting:
            keys[box["next_base"]] = waiting
        for _ in play(host, [keys]*ticks):
            pass
        return host.metadata()["mail"]["box"]

    def board(lead, after):
        # Wait for the empty hook approaching from the left. Times below
        # are relative to its next departure from the right bumper.
        state = host.metadata()
        phase = state["tick"] if count==2 else state["mail"]["box"]["clock"]
        move((-phase - lead) % period)
        move(8, JUMP)
        check(move(lead+after-8)["mode"] == 5, "missed hook")

    def missed(b):
        check(b["mode"] == 3 and b["leg"] == leg and b["drops"] == 1 and
              b["x"] > b["bar"] and not b["gate"], f"bad miss on leg {leg}: {b}")

    def passed(b):
        check(b["leg"] == leg+1 and not b["drops"], f"no clean handoff: {b}")

    if count == 2:
        check_parcel_catch(codec, move, missed, start["tick"], period, check)
    elif leg == 0:
        board(36, 15)
        hung = codec.pack_bytes()
        # Same jump, same carrier. The next team can block the landing
        # with their hats, or take a few steps left to free it.
        for shift in (0, LEFT):
            codec.load(hung)
            move(12, base=LEFT, waiting=shift)
            move(4, base=LEFT)
            move(1, JUMP, LEFT)
            move(28, base=LEFT)
            b = move(12)
            if shift:
                passed(b)
            else:
                missed(b)
                hats = host.metadata()["players"]
                check(hats[box["top"]]["support"] in (box["next_top"], box["next_base"])
                      and hats[box["top"]]["support"] >= 0, "did not hit the waiting crew")
        # If they stay put, the return can still land on our own shoulder.
        codec.load(hung)
        move(45, base=LEFT)
        window = move(6)
        if count >= 4:
            check(not window["aligned"], "green catch through another crew's upper hat")
        move(2)
        check(move(1, JUMP, RIGHT)["swing"] == 1, "lost return direction")
        move(7, base=RIGHT)
        passed(move(23))
    elif count <= 4:
        # Miss the return, destroy the live world, restore the dropped load.
        board(23, 79)
        move(1, JUMP)
        lost = move(41)
        missed(lost)
        saved = codec.pack_bytes()
        codec.load(packet)
        codec.load(saved)
        check(host.metadata()["mail"]["box"] == lost, "lost second drop on restore")
        move(16, base=LEFT)
        move(10)
        move(20, RIGHT | JUMP)
        check(move(45)["mode"] == 1, "could not remount at the retry mark")
        # This time catch on the way out from the new pickup.
        board(5, 20)
        move(9, base=LEFT)
        move(1, JUMP, LEFT)
        move(13, base=LEFT)
        check(move(21)["gate"] and move(50, base=LEFT)["mode"] == 4,
              "late carrier could not finish after recovery")
    elif leg == 1:
        board(23, 21)
        move(10, base=LEFT)
        move(1, JUMP, LEFT)
        move(19, base=LEFT)
        passed(move(18))
    else:
        # Short final rail: make room left of the returning shadow.
        board(8, 34)
        move(22, base=LEFT)
        move(5)
        move(1, JUMP, RIGHT)
        move(6, base=RIGHT)
        check(move(30)["gate"] and move(38, base=LEFT)["mode"] == 4, "last return")
    codec.load(packet)


def check_parcel_catch(codec, move, missed, now, period, check):
    """Compare two departures from the same hook, varying only the carrier."""
    # Use the next departure with at least 30 ticks of approach.
    move((-now-30) % period)
    approach = codec.pack_bytes()
    move(117)  # Hook out of reach. Try the former side-by-side jump.
    missed(move(67, LEFT | JUMP, LEFT))
    codec.load(approach)
    check(move(28+period, JUMP)["mode"] == 5, "holding jump detached the rider")
    codec.load(approach)
    move(22, JUMP)
    check(move(6)["mode"] == 5, "no rider on hook")
    hung = codec.pack_bytes()
    move(45)
    check(move(1, JUMP)["mode"] == 5, "tap on bar should stay hooked")
    codec.load(hung)
    move(121)
    move(1, JUMP)
    check(move(28)["mode"] == 5, "unsafe return tap leaked into a release")

    for delay in (0, 12):
        codec.load(hung)
        move(delay)
        move(66-delay, base=LEFT)
        jump = move(1, JUMP, LEFT)
        check(jump["swing"] == -1 and jump["landing"] == 123, "chase projection")
        contact = move(23, base=LEFT)
        if delay:
            missed(move(12))
        else:
            check(contact["mode"] == 7 and not contact["gate"], "latched before braking")
            check(move(12)["gate"] and move(74, base=LEFT)["mode"] == 4, "failed chase")

    codec.load(hung)
    move(12)
    move(80, base=LEFT)
    move(16)
    parked = move(200)
    check(parked["aligned"] and parked["mode"] == 5, "hook did not wait for the carrier")
    ready = codec.pack_bytes()
    check(move(600) == parked, "aligned hook timed out")
    move(1, JUMP)
    check(move(36)["gate"] and move(74, base=LEFT)["mode"] == 4, "failed standing catch")
    codec.load(ready)
    check(not move(16, base=RIGHT)["aligned"], "could not choose a different landing")
    check(not move(20, base=RIGHT)["gate"], "moving alone cleared the pole")
    # Chase a moving shadow on the way back. Do not stop under the
    # outward projection or the new standing catch will hold it there.
    codec.load(hung)
    move(20)
    move(82, base=LEFT)
    move(4)
    jump = move(1, JUMP, RIGHT)
    check(jump["swing"] == 1 and jump["landing"] == 195, f"return projection: {jump}")
    move(10, base=RIGHT)
    check(move(22)["gate"] and move(74, base=LEFT)["mode"] == 4, "failed return")

    # Sweep every release in the old hold-left shortcut, including the
    # turnaround. A one-tick shoulder contact must never unlock the goal.
    codec.load(approach)
    move(21, JUMP)
    move(51, base=LEFT)
    running = codec.pack_bytes()
    for offset in range(52):
        codec.load(running)
        move(offset, base=LEFT)
        release = move(1, JUMP, LEFT)
        after = move(60, base=LEFT)
        if release["mode"] == 5:
            check(after["mode"] == 5 and not after["gate"] and not after["drops"], "red tap detached")
        else:
            missed(after)


def replay(host, codec, count, level):
    label = f"2-{level - 4} {count}P"
    tick = 0

    def check(condition, message):
        if not condition:
            raise AssertionError(f"{label} step {tick}: {message}")

    host.action(82 + level, True)
    first = host.metadata()
    check(first["count"] == count and first["level"] == level, "wrong room")
    inputs = frames(count, level)
    initial = codec.pack_bytes()
    if level == 5:
        check_first_groups(host, codec, initial, count, check)
    for omit in range(count):
        codec.load(initial)
        helper = level==6 and count==5 and omit==2
        for tick in play(host, inputs, omit, jumper=helper):
            pass
        check(host.metadata()["phase"] != "won", f"completed without P{omit + 1} jumps/net")

    codec.load(initial)
    old = first["mail"]
    routes = itineraries(count, level)
    sent = [""] * len(routes)
    turn = won = transfers = stamps = 0
    walked = set()
    springs = set()
    tested_triple = False
    tested_express = False
    trace = {}
    for tick in play(host, inputs):
        state = host.metadata()
        mail = state["mail"]
        check(state["tick"] == tick, "skipped a game step")
        # Discard the live world before loading, so an omitted field cannot
        # survive by accident. Continue the route from the restored snapshot.
        packet = codec.pack_bytes()
        check(packet[2] == {5: 3, 6: 4, 7: 5, 8: 4}[level], "wrong wire version")
        if count in (2, 6):
            check(len(packet) == (67 if count == 2 else 96), "larger physical snapshot")
        box = mail.get("box")
        if tick == 1 or (mail["returning"] and not turn):
            # An intact checksum alone must not admit an invalid mechanic.
            bad = bytearray(packet[:-4])
            offset, value = {5: (11, 1), 6: (12, 2), 7: (11, 3),
                             8: (26, 5) if box else (11, 1)}[level]
            bad[offset] = value
            try:
                codec.load(bytes(bad) + zlib.crc32(bad).to_bytes(4, "little"))
            except ValueError:
                check(codec.pack_bytes() == packet, "rejected snapshot changed live state")
            else:
                check(False, "invalid mechanism accepted")
        codec.load(initial)
        codec.load(packet)
        check(host.metadata() == state and codec.pack_bytes() == packet, "snapshot round trip")

        trace[tick] = state
        if level == 6 and mail["spring"] and mail["spring"] not in springs:
            pad = mail["spring"]
            base, rider = mail["owners"][pad-1:pad+1]
            if mail["pad"][base] == pad and mail["pad"][rider] == pad+1:
                check_spring(host, codec, packet, count, check)
                springs.add(pad)

        if level == 7 and not tested_express and mail["express"]:
            sender, receiver = mail["owners"][2:4]
            if mail["net"][sender] == mail["net"][receiver] == 12:
                check_express_snapshots(host, codec, packet, count, check)
                tested_express = True
        if (level == 7 and count == 6 and not tested_triple and mail["pos"] == [5,3,1]
                and mail["net"] == [12]*6 and not any(mail["flight"])):
            stagger_triple(host, codec, packet, check)
            tested_triple = True
        if box and box["mode"] == 1 and (count==2 or box["gear"]) and box["leg"] not in walked:
            # Fork the real route at the first pickup of each leg. A carrier
            # cannot walk the parcel through the bar without the rider jumping.
            walked.add(box["leg"])
            walking = tuple(int(i == box["base"]) for i in range(count))
            for _ in play(host, [walking]*120):
                pass
            failed = host.metadata()["mail"]["box"]
            check(failed["mode"] == 3 and failed["drops"] == box["drops"]+1 and
                  not failed["gate"] and failed["leg"] == box["leg"], "walked through bar")
            codec.load(packet)
            # The host counts every runtime step, including this side branch.
            check(host.metadata() == dict(state, frames=state["frames"]+120) and
                  codec.pack_bytes() == packet, "failed to resume after collision branch")
            # D operates the first winch for 3/4P. Let the operator land,
            # then move the receiver back to D for the collision controls.
            if count>2 and not box["leg"]:
                if count<=4:
                    idle = [0]*count
                    shift = idle[:]
                    shift[box["next_base"]] = RIGHT
                    for _ in play(host, [idle]*64+[shift]*6+[idle]*10):
                        pass
                check_wrong_base(host, codec, codec.pack_bytes(), count, check)
            check_trolley(host, codec, codec.pack_bytes(), count, check)
            codec.load(packet)

        if old["returning"] != mail["returning"]:
            check(level == 8 and not turn and sent == routes, "wrong turnaround")
            check(old["flight"][:len(routes)] == [0] * (len(routes) - 1) + [1], "early turnaround")
            check(old["net"][4 % count] == 12, "missing held E net before turnaround")
            turn = tick
        for slot, flight in enumerate(mail["flight"]):
            remaining = old["flight"][slot]
            if remaining:
                check(flight == remaining - 1, "wrong flight duration")
                if remaining == 1 and tick != turn:
                    pad = old["pos"][slot]
                    target = old["dest"][slot] if old.get("cross") else (7 if pad == old["end"][slot] else pad + 1)
                    check(mail["pos"][slot] == target, "wrong destination")
            elif flight:
                high = mail.get("high") == slot+1 and mail["pos"][slot] == 3+slot
                check(flight == (30 if high else 18) and slot < len(routes), "unexpected dispatch")
                pad = mail["pos"][slot]
                sent[slot] += str(pad)
                check(routes[slot].startswith(sent[slot]), f"off route: {sent}")
                if pad == mail["end"][slot]:
                    stamps += 1
                else:
                    transfers += 1
        if not won and state["phase"] == "won":
            won = tick
        old = mail

    check(bool(turn) == (level == 8) and sent == routes, f"incomplete route {sent}")
    check(won and state["ready"] == (1 << count) - 1, "incomplete team")
    check(state["cleared"] == (1 << level) - 16, "wrong campaign marks")
    if level == 8:
        check(len(walked) == (count+1)//2, "untested bar")
    if level == 6 and count < 4:
        check(springs == {1,3,5}, "untested spring")
    if level == 7 and count == 6:
        check(tested_triple, "missed staggered handoffs")
    if level == 7:
        check(tested_express, "missed express snapshot fork")
    audit_coop(trace, count, level, {}, set())
    host.action(85, True)
    check(host.metadata()["level"] == level + 1, "next level")
    print(f"{label} steps={tick} transfers={transfers} stamps={stamps} turn={turn} "
          f"won={won} hash={state['state_hash']}", flush=True)
    return tick, transfers, stamps


def main():
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        results = []
        try:
            codec = Codec(host)
            for count in range(2, 7):
                host.action(10 + count, True)
                for level in range(5, 9):
                    results.append(replay(host, codec, count, level))
        finally:
            host.close()
    steps, transfers, stamps = map(sum, zip(*results))
    if (transfers, stamps) != (132, 37):
        raise AssertionError(f"unexpected totals: {transfers} transfers, {stamps} stamps")
    print(f"PASS 20 routes, {steps} snapshots, {transfers} transfers, {stamps} stamps, 80 single-seat "
          "jump/net omissions, 11 bar collisions, both passes on all 11 rails, "
          "52 hold-left attempts, parked catch, 6 empty shoulders, 12 light rebounds, "
          "12 group orders, 4 blocked landings, "
          "4 clearances, 4 wrong-base catches, 2 late recoveries, "
          "invalid snapshots, 6 landing orders, 5 express misses and 10 catches")


if __name__ == "__main__":
    main()
