#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check all 20 Cloud Post Office routes and restore every native snapshot."""

import tempfile
import zlib
from itertools import permutations
from pathlib import Path

from duo import PROJECT, GenericHostRuntime
from duo_codec import Codec
from mail_demo import JUMP, frames
from post_checks import audit_coop


def itineraries(count, level):
    """Each digit is one pad that must dispatch the letter, including the stamp."""
    if level == 5:
        return ("12", "123", "12 34", "123 45", "12 34 56")[count - 2].split()
    if level == 6:
        return ["123456"]
    if level == 7 and count <= 3:
        return ["1234", "3456"]
    return ["123456"] * (count // 2)


def play(host, inputs, omit=None):
    for tick, masks in enumerate(inputs, 1):
        for seat, mask in enumerate(masks):
            # Keep directional jumps. Withhold stationary presses, including nets.
            if seat == omit and mask == JUMP:
                mask = 0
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
    for omit in range(count):
        codec.load(initial)
        for tick in play(host, inputs, omit):
            pass
        check(host.metadata()["phase"] != "won", f"completed without P{omit + 1} standing presses")

    codec.load(initial)
    old = first["mail"]
    routes = itineraries(count, level)
    sent = [""] * len(routes)
    turn = won = transfers = stamps = 0
    walked = set()
    tested_triple = False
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
        if (level == 7 and count == 6 and not tested_triple and mail["pos"] == [5,3,1]
                and mail["net"] == [12]*6 and not any(mail["flight"])):
            stagger_triple(host, codec, packet, check)
            tested_triple = True
        if box and box["mode"] == 1 and box["leg"] not in walked:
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
                    target = 7 if pad == old["end"][slot] else pad + 1
                    check(mail["pos"][slot] == target, "wrong destination")
            elif flight:
                check(flight == 18 and slot < len(routes), "unexpected dispatch")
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
    if level == 7 and count == 6:
        check(tested_triple, "missed staggered handoffs")
    audit_coop(trace, count, level, {}, set())
    host.action(85, True)
    check(host.metadata()["level"] == level % 8 + 1, "next level")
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
    if (transfers, stamps) != (128, 34):
        raise AssertionError(f"unexpected totals: {transfers} transfers, {stamps} stamps")
    print(f"PASS 20 routes, {steps} snapshots, 128 transfers, 34 stamps, 80 single-seat "
          "stationary jump omissions, 11 bar collisions, 25 malformed snapshots, 6 landing orders")


if __name__ == "__main__":
    main()
