#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise both crossing directions, including a missed net and a reconnect in flight."""
import argparse
from pathlib import Path
import tempfile
import zlib

from check_network import require
from cross_demo import script
from duo import GenericHostRuntime, PROJECT
from duo_codec import Codec
from mail_demo import script as line
from post_checks import audit_coop


def reject(codec, packet, edits):
    body = bytearray(packet[:-4])
    for offset, value in edits.items():
        body[offset] = value
    bad = bytes(body) + zlib.crc32(body).to_bytes(4, "little")
    for read in (codec.load, lambda raw: codec.smooth(raw, 0.5)):
        try:
            read(bad)
        except ValueError:
            require(codec.pack_bytes() == packet, "invalid snapshot changed live state")
        else:
            raise AssertionError(("accepted impossible mail state", edits))


def replay(host, count, route, miss=False):
    host.action(10+count, True)
    host.action(88, True)
    codec = Codec(host)
    first = previous = codec.pack_bytes()
    before = host.metadata()["mail"]
    trace, seen = {}, set()
    rejected = smooth = throws = 0
    trio = count == 3
    rows = line(count, 6, skip=route) if trio else script(count, route, miss)
    key = "skip" if trio else "high"
    for t, (keys, _) in enumerate(rows, 1):
        for i, mask in enumerate(keys):
            host.action(32+8*i+mask, True)
        host.step(False, False, False)
        state = trace[t] = host.metadata()
        m = state["mail"]
        packet = codec.pack_bytes()
        require(packet[:4] == b"SJ\x04\x06" and len(packet) == 36+10*count, "version or size")
        require(packet[12] == (m[key] << 6) | m["seals"], "wrong route/light packing")
        codec.load(first)
        codec.load(packet)
        require(host.metadata() == state and codec.pack_bytes() == packet, "lost mail on reload")
        event = (m["launched"], m["seals"], m[key], *m["pos"], *map(bool, m["flight"]))
        if event not in seen:
            seen.add(event)
            wrong = [{30: 32}, {12: packet[12] | 2}]
            if trio:
                # A bypass can't be selected before release or stop at the skipped pad.
                wrong.extend(({12: 65, 28: 32}, {12: 65, 28: 64},
                              {12: 133, 28: 96}, {12: 133, 28: 128}))
            else:
                wrong.extend(({12: 0xc0 | m["seals"]}, {12: packet[12] ^ 4}, {11: 1}))
            if not trio and not m[key]:
                wrong.extend(({28: 6 << 5}, {29: 1 << 5}, {29: 0}))
            elif not trio:
                # A high letter cannot stop on the low route's penultimate pad.
                wrong.append({27+route: (5 if route == 1 else 2) << 5})
                wrong.append({27+route: ((2+route) << 5) | 31})
                wrong.append({30-route: ((5-route) << 5) | 19})
                if count < 6:
                    wrong.append({30-route: (2 if route == 1 else 5) << 5})
            for edits in wrong:
                reject(codec, packet, edits)
                rejected += 1
        if not trio:
            throws += int(m["flight"][route-1] == 30)
        cut = (any(before[k] != m[k] for k in ("seals", key, "launched", "pos"))
               or list(map(bool, m["flight"])) != list(map(bool, before["flight"])))
        if cut or any(m["flight"]):
            image = codec.smooth(previous, 0.5)
            if cut:
                require(image == codec.smooth(packet, 1.0), "blended over a change of route")
            require(codec.pack_bytes() == packet, "render mutated live model")
            smooth += 1
        previous, before = packet, m
    require(state["phase"] == "won" and m[key] == route and m["pos"] == [7, 0 if trio else 7, 0],
            "missing stamps or wrong route")
    if not trio:
        require(throws == 1+miss, "duplicated or lost high toss")
    if not miss:
        audit_coop(trace, count, 6, {}, set())
    print(f"2-2 {count}P {key}={route} miss={miss}: {t} restores, {smooth} smooth, {rejected} invalid")


def network(high):
    from check_pilot_network import reconnect
    from check_six_inputs import Live
    from duo_snapshot import snapshot_room

    with snapshot_room(0, level=6, players=6, profile="poor") as room:
        test = Live(room, {})
        resumed = False
        for keys, _ in script(6, high):
            state = room.step(masks=keys)
            mail = state["mail"]
            if not resumed and mail["flight"][high-1] == 29:
                # Cancellation folds all nets. The same people must rebuild
                # them before the incoming high letter reaches the endpoint.
                after = reconnect(test, f"high-{high}", state)["mail"]
                require(after["high"] == high and after["pos"] == mail["pos"] and
                        after["flight"][high-1] == 28 and not any(after["net"]),
                        "reconnect reset the route, the clock or a net")
                resumed = True
        require(resumed and state["phase"] == "won", "failed to finish after reconnect")
        test.mark("both-stamped", state, {"cleared": 1 << 5})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--network", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for skip in range(4):
                replay(runtime, 3, skip)
            for count in (4, 5, 6):
                for route in (1, 2):
                    for missing in (False, True):
                        replay(runtime, count, route, missing)
        finally:
            runtime.close()
    if args.network:
        for route in (1, 2):
            network(route)
