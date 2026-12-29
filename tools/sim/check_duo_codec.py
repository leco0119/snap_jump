#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Audit SJ v1/v2 on 2–6 seats, including every two- and six-seat replay frame."""

import base64
import json
import time
import zlib
from collections import Counter
from pathlib import Path

from duo import room
from duo_codec import Codec
from duo_demo import DEMO

HERE = Path(__file__).resolve().parent


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def model(runtime):
    # Host timing counters and raster statistics change on a render.
    return {k: v for k, v in runtime.metadata().items() if k != "raster" and not k.startswith("host_")}


def edges(before, after):
    if before["level"] != after["level"]:
        yield "level"
    if after["tick"] < before["tick"]:
        yield "restart"
    for field in ("bridge", "deck", "plate", "far", "falling", "wet", "phase", "unlocked"):
        if before[field] != after[field]:
            yield field
    for a, b in zip(before["players"], after["players"]):
        if a["support"] != b["support"]:
            yield "shoulder"
        if a["floor"] and not b["floor"] and b["vy"] < 0:
            yield "jump"
        if not a["floor"] and b["floor"]:
            yield "landing"


class Audit:
    def __init__(self, pair):
        self.pair = pair
        self.runtime = pair.owner.runtime
        self.codec = Codec(self.runtime)
        self.seats = 2
        self.blank = self.parked = self.previous = self.codec.pack()
        self.before = model(self.runtime)
        self.counts = Counter()
        self.heartbeat = time.monotonic()

    def select(self, seats):
        self.seats = seats
        self.runtime.action(10 + seats, True)
        self.runtime.action(112 + seats - 1, True)
        self.before = model(self.runtime)
        self.blank = self.previous = self.codec.pack()
        raw = base64.b64decode(self.blank)
        require(raw[:3] == b"SJ\x02" and len(raw) == 36 + 10 * seats, f"wrong {seats}P wire layout")
        require(raw[31] == seats << 4 and self.before["cleared"] == 0, "leaked roster state")

    def restore_pair(self):
        self.runtime.action(12, True)
        self.runtime.action(112, True)
        self.codec.load(self.parked)
        require(self.pair.step()["synced"], "room did not resume")
        self.parked = self.codec.pack()

    def frame(self, label):
        runtime, codec = self.runtime, self.codec
        runtime.step(False, False, False)
        state = model(runtime)
        packet = codec.pack()
        native = runtime.snapshot_rgb565()
        # Discard the live world, including any completion marks, before each load.
        codec.load(self.blank)
        codec.load(packet)
        require(model(runtime) == state and codec.pack() == packet, f"{label}: restore changed state")
        require(codec.smooth(self.previous, 1.0) == native, f"{label}: endpoint differs from native render")
        half = codec.smooth(self.previous, 0.5)
        transitions = set(edges(self.before, state))
        if transitions:
            require(half == native, f"{label}: blended across {sorted(transitions)}")
            self.counts.update(transitions)
        elif half != native:
            self.counts["blended"] += 1
        require(model(runtime) == state and codec.pack() == packet, f"{label}: smooth modified the simulation")
        self.before, self.previous = state, packet
        self.counts["frames"] += 1
        # Original replays have keyboard seat-selection events. Keep their private
        # test world separate from the room's idle, synchronized pair of worlds.
        if time.monotonic() - self.heartbeat > 1:
            self.restore_pair()
            runtime.action(10 + self.seats, True)
            runtime.action(112 + self.seats - 1, True)
            codec.load(packet)
            self.heartbeat = time.monotonic()

    def replay(self, level):
        path = HERE / f"replays/1-{level}-{self.seats}p.json"
        if self.seats == 6 and level == 2:
            path = HERE / "replay6.json"
        replay = json.loads(path.read_text(encoding="utf-8"))
        events = iter(replay["events"])
        event = next(events, None)
        for frame in range(replay["frames"]):
            while event and event["frame"] == frame:
                require(event["type"] == "action", f"{path.name}: unexpected input")
                self.runtime.action(event["code"], event.get("pressed", True))
                event = next(events, None)
            self.frame(f"{path.name} frame {frame}")
        require(event is None and self.before["phase"] == "won", f"{path.name}: incomplete replay")
        require(self.before["ready"] == (1 << self.seats) - 1, f"{path.name}: incomplete team")
        require(self.before["state_hash"] == replay["state_hash"], f"{path.name}: wrong replay hash")
        require(self.before["cleared"] == (1 << level) - 1, f"{path.name}: lost campaign progress")
        print(f"{path.name}: {replay['frames']} frames, {replay['state_hash']} OK", flush=True)

    def bridge_failure(self):
        self.runtime.action(83, True)
        for frame, (p1, p2, _) in enumerate(DEMO):
            self.runtime.action(32 + p1, True)
            self.runtime.action(40 + p2, True)
            self.frame(f"demo frame {frame}")
        require(self.before["cleared"] == 15, "retry lost completion bits")
        for edge in ("jump", "landing", "shoulder", "plate", "bridge", "deck", "falling", "wet", "restart", "blended"):
            require(self.counts[edge], f"missing coverage: {edge}")

    def hop(self, seat, right_ticks=10):
        for mask, ticks in ((4, 12), (6, right_ticks), (0, 56 - right_ticks)):
            self.runtime.action(32 + 8 * seat + mask, True)
            for _ in range(ticks):
                self.frame(f"{self.seats}P hop {seat}")

    def support_chain(self):
        # Each roster's last seat rides the second-last. The active seat is
        # independent of the local arrow, and can be higher than one.
        self.runtime.action(82, True)
        self.runtime.action(20 + self.seats - 1, True)
        # With three or more bodies in a row, ten ticks carries the jumper
        # just beyond the intended hat's centre. At that point the next hat
        # also overlaps and can legitimately win the contact tie.
        self.hop(self.seats - 1, 8)
        require(self.before["active"] == self.seats - 1, "lost active seat")
        players = self.before["players"]
        require(players[-1]["support"] == self.seats - 2, f"wrong {self.seats}P carrier: {players}")
        if self.seats != 6:
            return
        self.runtime.action(82, True)
        for mask, ticks in ((2, 66), (0, 8)):
            for seat in range(6):
                self.runtime.action(32 + 8 * seat + mask, True)
            for _ in range(ticks):
                self.frame("6P wall queue")
        self.hop(1)
        self.hop(3)
        self.hop(3, 18)
        players = self.before["players"]
        require(players[3]["support"] == 1 and players[1]["support"] == 0, "lost three-tier tower")
        self.runtime.action(33, True)
        for _ in range(6):
            self.frame("moving tower")
        players = self.before["players"]
        require(players[0]["y"] - players[3]["y"] == 102, "slipping tower")

    def reject_bad_packets(self):
        codec = self.codec
        original = codec.pack()
        state = model(self.runtime)
        wire = base64.b64decode(original)
        if self.seats == 2:
            require(len(wire) == 67 and wire[:3] == b"SJ\x01", "unexpected SJ v1 layout")

        def damaged(changes, fix_crc=True):
            raw = bytearray(wire)
            for index, value in changes.items():
                raw[index] = value
            if fix_crc:
                raw[-4:] = zlib.crc32(raw[:-4]).to_bytes(4, "little")
            return base64.b64encode(raw).decode("ascii")

        cases = {
            "truncated": original[:-1],
            "invalid base64": "!" + original[1:],
            "wrong CRC": damaged({0: 0}, False),
            "unknown version": damaged({2: 255}),
            "invalid level": damaged({3: 0}),
            "invalid plate mask": damaged({22: 1 << self.seats}),
            "invalid camera": damaged({12: 255}),
        }
        if self.seats == 2:
            cases["wrong version"] = damaged({2: 2})
            cases["invalid coordinate"] = damaged({32: 255})
            cases["invalid contact"] = damaged({39: 7})
            cases["cyclic support"] = damaged({39: 2, 55: 2})
        else:
            # SJ v2 stores support+1 at bits 27..29 and contact at bits
            # 6..8 of the motion word. Build a 0 -> 1 -> 2 -> 0 cycle.
            cases["wrong team size"] = damaged({31: 0x20})
            cases["wrong version"] = damaged({2: 1})
            cases["active outside roster"] = damaged({31: (self.seats << 4) | self.seats})
            cases["other room packet"] = self.parked
            cases["invalid coordinate"] = damaged({32: 255, 33: 63})
            cases["invalid carrier"] = damaged({35: 7 << 3, 38: 128, 39: 0})
            cases["unsupported shoulder"] = damaged({35: 0, 38: 128, 39: 0})
            cases["reserved bit"] = damaged({41: 128})
            cycle = {}
            for i, support in enumerate((1, 2, 0)):
                base = 32 + i * 10
                cycle.update({base + 3: (support + 1) << 3, base + 6: 128, base + 7: 0})
            cases["three-player cycle"] = damaged(cycle)
        for name, bad in cases.items():
            for method, args in ((codec.load, (bad,)), (codec.smooth, (bad, 0.5))):
                try:
                    method(*args)
                except ValueError:
                    pass
                else:
                    raise AssertionError(f"{method.__name__} accepted {name}")
                require(model(self.runtime) == state and codec.pack() == original, f"{name} changed state")
        for alpha in (-0.1, 1.1, float("nan"), float("inf")):
            try:
                codec.smooth(original, alpha)
            except ValueError:
                continue
            raise AssertionError(f"accepted alpha={alpha}")
        require(codec.pack() == original, "invalid alpha changed state")
        print(f"{self.seats}P: {len(cases)} invalid packets rejected on both paths, invalid alpha rejected")


def main():
    with room(0) as pair:
        audit = Audit(pair)
        for level in range(1, 5):
            audit.replay(level)
        audit.bridge_failure()
        audit.reject_bad_packets()
        for seats in range(3, 7):
            audit.select(seats)
            audit.support_chain()
            audit.reject_bad_packets()
        for level in range(1, 5):
            audit.replay(level)
        audit.restore_pair()
        print(f"Codec OK: {dict(audit.counts)}")


if __name__ == "__main__":
    main()
