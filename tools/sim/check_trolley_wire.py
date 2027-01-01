#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Resume the same two-player hook on both passes using ordinary seat inputs."""
import tempfile
import zlib
from pathlib import Path

from duo import GenericHostRuntime, PROJECT
from duo_codec import Codec
from mail_demo import JUMP, LEFT, RIGHT, frames

PAUSE, ROOM, KEYS = 3, 90, 32
AIR, DROP, HOOK, BOARD, SETTLE = 2, 3, 5, 6, 7


def require(ok, reason):
    if not ok:
        raise AssertionError(reason)


def reject(codec, packet, changes):
    """Reject inconsistent gameplay fields even when the checksum is correct."""
    body = bytearray(packet[:-4])
    for byte, value in changes.items():
        body[byte] = value
    bad = bytes(body) + zlib.crc32(body).to_bytes(4, "little")
    for read in (codec.load, lambda raw: codec.smooth(raw, 0.5)):
        try:
            read(bad)
        except ValueError:
            require(codec.pack_bytes() == packet, "rejected packet changed live game")
        else:
            raise AssertionError(("accepted invalid trolley packet", changes))


def check(host):
    host.action(ROOM, True)
    codec = Codec(host)
    initial = codec.pack_bytes()
    tested = set()
    last = None
    restored = rejected = blended = 0

    def step(keys=(0, 0)):
        nonlocal last, restored, rejected, blended
        for i, key in enumerate(keys):
            host.action(KEYS + 8*i + key, True)
        host.step(False, False, False)
        state = host.metadata()
        b = state["mail"].get("box")
        if not b:
            return state
        packet = codec.pack_bytes()
        require(len(packet) == 67 and packet[:4] == b"SJ\x04\x08", "SJ v4 size/version")
        require(packet[22] == {-1: 1, 0: 0, 1: 2}[b["swing"]] and packet[30] == b["run"],
                "wrong release direction or runner count")
        if b["gate"]:
            require(not any(b[k] for k in ("hook", "dir", "landing", "rail_left", "rail_right")),
                    "inactive hook still visible")
        codec.load(initial)
        codec.load(packet)
        require(host.metadata() == state and codec.pack_bytes() == packet, "lost transfer state")
        restored += 1
        key = b["mode"], b["swing"], b["gate"]
        if key not in tested:
            tested.add(key)
            cases = [{27: 8}, {22: 3}, {30: b["run_need"] + 1}]
            if b["mode"] in (HOOK, BOARD, SETTLE):
                cases.extend([{28: 1}, {22: 1}])
            if b["mode"] == HOOK:
                cases.extend([{24: packet[24] ^ 1}, {27: SETTLE}])
            if b["mode"] == SETTLE:
                cases.append({24: b["bar"] & 255, 25: b["bar"] >> 8})
            if b["swing"]:
                cases.extend([{22: 0}, {22: 3 - packet[22]}, {28: 1}, {22: 0, 27: BOARD, 30: 0}])
            else:
                cases.append({30: 1})
            for edits in cases:
                reject(codec, packet, edits)
                rejected += 1
        if last:
            previous, old = last
            cut = any(old[k] != b[k] for k in ("dir", "mode", "gate", "swing")) or (
                (b["run"] == b["run_need"]) != (old["run"] == old["run_need"]))
            if cut or b["mode"] in (HOOK, AIR, BOARD, SETTLE):
                image = codec.smooth(previous, 0.5)
                if cut:
                    require(image == codec.smooth(packet, 1.0), "blended over a handoff")
                require(codec.pack_bytes() == packet, "rendering changed live game")
                blended += 1
        last = packet, b
        return state

    def until(condition, keys=(0, 0)):
        for _ in range(480):
            state = step(keys)
            if condition(state["mail"]["box"], state):
                return state
        raise AssertionError(("timeout", keys, state))

    # Fork once the demo has boarded. No dependency on its frame numbers.
    for keys in frames(2, 8):
        state = step(keys)
        if state["mail"].get("box", {}).get("mode") == HOOK:
            break
    else:
        raise AssertionError("demo never boarded")
    step()
    host.action(PAUSE, True)
    frozen = step()
    require(frozen["phase"] == "paused" and step()["tick"] == frozen["tick"], "hook moved on pause")
    host.action(PAUSE, True)
    seed = codec.pack_bytes()
    # Restoring a missed release must clear its drift and catch progress.
    until(lambda b, s: b["dir"] < 0 and b["landing"] <= 144)
    step((JUMP, 0))
    miss = until(lambda b, s: b["mode"] == DROP)["mail"]["box"]
    require(miss["drops"] == 1 and not (miss["swing"] or miss["run"] or miss["gate"]),
            "miss left a latch or drift")
    for direction, target, run in ((-1, 144, LEFT), (1, 200, RIGHT)):
        codec.load(seed)
        last = None
        # Reserve a running start on the trailing side of each shadow.
        origin = target - direction*59
        position = host.metadata()["players"][1]["x"]
        if position > origin:
            until(lambda b, s: s["players"][1]["x"] <= origin + 5, (0, LEFT))
        else:
            until(lambda b, s: s["players"][1]["x"] >= origin - 5, (0, RIGHT))
        until(lambda b, s: b["dir"] == direction and abs(b["landing"] - target) <= 2
              and not s["players"][1]["vx"])
        launch = step((JUMP, run))["mail"]["box"]
        require(launch["swing"] == direction, "release lost inertia")
        for _ in range(17):
            step((0, run))
        contact = until(lambda b, s: b["mode"] in (SETTLE, DROP))["mail"]["box"]
        require(contact["mode"] == SETTLE and not contact["gate"], "caught without braking")
        until(lambda b, s: b["gate"])
        until(lambda b, s: s["phase"] == "won", (0, LEFT))
    print(f"2-4 both passes: {restored} restores, {blended} smooth checks, {rejected} invalid packets")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            check(runtime)
        finally:
            runtime.close()
