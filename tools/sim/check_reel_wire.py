#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Reload each hook phase and rope selection, from the first stamp to the last handoff."""
import argparse
from pathlib import Path
import tempfile

from check_cross_wire import reject
from check_factory import advance
from check_network import require
from duo import GenericHostRuntime, PROJECT
from duo_codec import Codec
from mail_demo import script as outgoing, LEFT, RIGHT, JUMP
from post_checks import audit_coop
from reel_demo import script


def replay(host, count, route):
    host.action(10+count, True)
    host.action(90, True)
    codec = Codec(host)
    first = previous = codec.pack_bytes()
    before, trace, seen = {}, {}, set()
    rejected = smooth = 0
    for t, (keys, _) in enumerate(script(count, route), 1):
        for i, key in enumerate(keys):
            host.action(32+8*i+key, True)
        host.step(False, False, False)
        state = trace[t] = host.metadata()
        m = state["mail"]
        b = m.get("box", {})
        gear = b.get("gear", m.get("reel", {}).get("gear", 0))
        pkt = codec.pack_bytes()
        require(pkt[:4] == b"SJ\x04\x08" and len(pkt) == 36+10*count, "version or size")
        require(pkt[11] == gear and pkt[12] == b.get("clock", 0), "wrong winch packing")
        codec.load(first)
        codec.load(pkt)
        require(host.metadata() == state and codec.pack_bytes() == pkt, "lost the winch on restore")
        event = (gear, "reel" in m, b.get("leg"), b.get("mode"), b.get("gate"))
        if event not in seen:
            seen.add(event)
            invalid = [{11: 3}]
            if b:
                period = (114, 134, 112)[b["leg"]]
                invalid.extend(({12: period}, {11: 0, 12: 1}, {26: 255}))
                if b["mode"] in (4, 5, 7) or b["gate"] or b["swing"]:
                    invalid.append({11: 0, 12: 0})
            else:
                invalid.append({12: 1})
                if "reel" not in m:
                    invalid.append({11: 1})
            for edits in invalid:
                reject(codec, pkt, edits)
                rejected += 1
        cut = (previous[11] != pkt[11] or any(b.get(k) != before.get(k)
               for k in ("leg", "mode", "dir", "swing", "gate")))
        if cut or (b and b["mode"] == 5):
            image = codec.smooth(previous, 0.5)
            if cut:
                require(image == codec.smooth(pkt, 1.0), "interpolated over a rope change")
            require(codec.pack_bytes() == pkt, "render changed game state")
            smooth += 1
        previous, before = pkt, b
    require(state["phase"] == "won", "parcel did not reach A")
    report = {}
    audit_coop(trace, count, 8, report, set())
    require(report["reels"][0][2] == route, "first rope never changed")
    print(f"2-4 {count}P route {route}: {t} restores, {smooth} smooth, {rejected} invalid", flush=True)


def sweep(host, gear):
    """Select before the final stamp, then try the other bumper at every hook phase."""
    host.action(16, True)
    host.action(90, True)
    codec = Codec(host)
    age = 0
    for row, _ in outgoing(6, 8, outbound=True):
        keys = list(row)
        if 1 <= age <= 23:
            keys[0] = RIGHT | JUMP
        if 50 <= age < 57:
            keys[1] = RIGHT if gear == 1 else LEFT
        if 67 <= age < 76:
            keys[0] = JUMP
        m = advance(host, 1, *keys)["mail"]
        if m["returning"]:
            break
        if "reel" in m:
            age += 1
            if m["reel"]["gear"]:
                packet = codec.pack_bytes()
                require(packet[11:13] == bytes((gear, 0)), "premature hook motion")
                codec.load(packet)
    b = m["box"]
    require(b["gear"] == gear and b["hook"] == b["rail_left"], "preselection not retained")
    advance(host, 14, 0, LEFT if gear == 1 else RIGHT, 0, 0, 0, 0)
    m = advance(host, 12, 0, 0, 0, 0, 0, 0)["mail"]
    require(m["reel"]["side"] == 3-gear, "crew missed the other ring")
    for _ in range(114):
        seed = codec.pack_bytes()
        old = host.metadata()["mail"]["box"]
        for tick in range(70):
            b = advance(host, 1, JUMP if tick < 10 else 0)["mail"]["box"]
            require(abs(old["hook"]-b["hook"]) <= 4, "teleport when changing the return path")
            if old["gear"] != b["gear"]:
                codec.load(codec.pack_bytes())
                require(host.metadata()["mail"]["box"] == b, "lost new stop after a change")
            old = b
        require(b["gear"] == 3-gear, "could not move the bumper")
        codec.load(seed)
        advance(host, 1)
    print(f"2-4 6P: preselected {gear}, changed while running at 114 offsets", flush=True)


def network(route):
    from check_pilot_network import reconnect
    from check_six_inputs import Live
    from duo_snapshot import snapshot_room

    with snapshot_room(0, level=8, players=6, profile="poor") as room:
        test = Live(room, {})
        resumed = False
        state = room.owner.state
        for keys, _ in script(6, route):
            b = state["mail"].get("box")
            if not resumed and b and b["mode"] == 5 and b["leg"] == 0 and not any(keys):
                # Spend this idle tick on reconnect. Preserve the original
                # release time and the carrier's run against the local rail.
                state = reconnect(test, f"rope-{route}", state)
                after = state["mail"]["box"]
                require(after["gear"] == b["gear"] == route and after["mode"] == 5 and
                        after["clock"] != b["clock"] and abs(after["hook"]-b["hook"]) <= 4,
                        "lost rope, rider or hook phase on rejoin")
                resumed = True
            else:
                state = room.step(masks=keys)
        require(resumed and state["phase"] == "won", "unverified hook")
        test.mark("delivered", state, {"cleared": 1 << 7})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--network", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for gear in (1, 2):
                for count in (3, 4, 5, 6):
                    replay(host, count, gear)
                sweep(host, gear)
        finally:
            host.close()
    if args.network:
        for gear in (1, 2):
            network(gear)
