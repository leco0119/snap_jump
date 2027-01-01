#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Audit SJ v1/v2 on 2–6 seats, including every two- and six-seat replay frame."""

import base64
import json
import tempfile
import time
import zlib
from collections import Counter
from pathlib import Path

import balance_route
import mill_route
import relay_route
import winch_route
from check import PROJECT, STAIR, GenericHostRuntime, Run, mill, relay
from duo import room
from duo_codec import Codec
from duo_demo import DEMO
from duo_http import Inputs

HERE = Path(__file__).resolve().parent


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def model(runtime):
    # Host timing counters and raster statistics change on a render.
    return {k: v for k, v in runtime.metadata().items() if k != "raster" and not k.startswith("host_")}


def river_replays(seats):
    """Keep the fixture, then generate the opposite bell and the timed launch."""
    saved = json.loads((HERE / f"replays/1-3-{seats}p.json").read_text(encoding="utf-8"))
    primary, other = (relay_route.TEAL, relay_route.GOLD) if seats == 2 else (relay_route.GOLD, relay_route.TEAL)
    with tempfile.TemporaryDirectory() as scratch:
        host = GenericHostRuntime(PROJECT, Path(scratch))
        try:
            run = Run(host, seats, 3)
            relay(run)
            relay_route.finale(run, other)
            alternate = dict(events=run.events, frames=run.frame, state_hash=run.s["state_hash"])
            run = Run(host, seats, 3)
            relay(run)
            relay_route.ferry(run, relay_route.TEAL)
            balance_route.finale(run, boost=True)
            launch = dict(events=run.events, frames=run.frame, state_hash=run.s["state_hash"], boost=True)
        finally:
            host.close()
    return [(primary, saved), (other, alternate), (relay_route.TEAL, launch)]


def at_fork(state):
    return bool(state["meadow"].get("fork"))


def edges(before, after):
    if before["level"] != after["level"]:
        yield "level"
    for field in ("stage", "team", "phase", "rig", "hook", "choice"):
        if before["meadow"][field] != after["meadow"][field]:
            yield "meadow_" + field
    if after["level"] == 4 and before["meadow"].get("wind") and after["meadow"].get("wind"):
        if before["meadow"]["wind"] != after["meadow"]["wind"]:
            yield "wind_change"
        if before["meadow"]["carrier"] != after["meadow"]["carrier"]:
            yield "letter_handoff"
    if after["level"] == 3:
        if before["bases"] != after["bases"]:
            yield "boarding"
        if after["meadow"]["stage"] == 1 and bool(before["meadow"]["timer"]) != bool(after["meadow"]["timer"]):
            yield "bell_conflict"
        if at_fork(before) != at_fork(after):
            yield "fork"
        elif at_fork(after) and bool(before["charge"]) != bool(after["charge"]):
            yield "launch_window"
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

    def replay(self, level, bell=None, replay=None):
        path = HERE / f"replays/1-{level}-{self.seats}p.json"
        if self.seats == 6 and level == 2:
            path = HERE / "replay6.json"
        if replay is None:
            replay = json.loads(path.read_text(encoding="utf-8"))
        events = iter(replay["events"])
        event = next(events, None)
        stage = assignment = rig = hook = 0
        phases = set()
        shoulder = charged = launched = False
        for frame in range(replay["frames"]):
            while event and event["frame"] == frame:
                require(event["type"] == "action", f"{path.name}: unexpected input")
                self.runtime.action(event["code"], event.get("pressed", True))
                event = next(events, None)
            self.frame(f"{path.name} frame {frame}")
            meadow = self.before["meadow"]
            if assignment:
                require(meadow["team"] == assignment, f"{path.name}: lost original assignment")
            elif meadow["team"]:
                assignment = meadow["team"]
                expected = 1 if level == 2 else self.seats // 2
                require(not meadow["stage"] and assignment.bit_count() == expected,
                        f"{path.name}: invalid first assignment")
            if level == 3:
                if rig:
                    require(meadow["rig"] == rig, f"{path.name}: changed the first anchor")
                elif meadow["rig"]:
                    rig = meadow["rig"]
                    require(rig in (1, 2) and assignment and not meadow["stage"], "late anchor")
                    self.reject_bad_packets()
                if (self.seats == 6 and meadow["stage"] == 1 and meadow["phase"] == 2 and
                        not self.counts["bell_conflict"]):
                    self.simultaneous_bells()
                if hook:
                    require(meadow["hook"] == hook, f"{path.name}: lost bell choice")
                elif meadow["hook"]:
                    hook = meadow["hook"]
                    require(hook == bell and meadow["stage"] == 1 and meadow["phase"] == 3,
                            "wrong river choice at midstream")
                    self.reject_bad_packets(checkpoint=True)
                if meadow["stage"] == 2:
                    phase = meadow["phase"]
                    if phase and phase not in phases:
                        self.reject_bad_packets(checkpoint=True)
                    phases.add(phase)
                    if at_fork(self.before):
                        shoulder |= any(p["support"] >= 0 for p in self.before["players"])
                        charged |= bool(self.before["charge"])
                        launched |= bool(meadow["boost"])
            if level == 4 and meadow["stage"] == 2:
                phase = meadow["phase"]
                require(bool(meadow["carrier"]) == (phase == mill_route.FLY), "lost the airborne hat")
                if phase and phase not in phases:
                    self.reject_bad_packets(checkpoint=True)
                    if phase == mill_route.FLY and self.seats == 2:
                        self.missed_catch()
                phases.add(phase)
            if meadow["stage"] != stage:
                stage += 1
                require(assignment and meadow["stage"] == stage, f"{path.name}: skipped a checkpoint")
                if level == 3:
                    if stage == 1:
                        require(any(p["keys"] for p in self.before["players"]), "lost walk across dock")
                    else:
                        require(hook and meadow["travel"] == balance_route.STROKE, "changed boat at midstream")
                else:
                    require(not any(p["keys"] for p in self.before["players"]), "held key crossed checkpoint")
                require(self.before["phase"] != "won", "intermediate checkpoint marked complete")
                self.reject_bad_packets(checkpoint=True)
        require(stage == (0, 1, 2, 2)[level-1], f"{path.name}: missing meadow stage")
        if level == 4:
            required = {mill_route.SEEK, mill_route.FLY, mill_route.SEALED}
            require(required <= phases, f"{path.name}: incomplete rooftop catch {phases}")
        if level == 3:
            last = winch_route.EXIT if bell == relay_route.GOLD else balance_route.DOCK
            require(rig and hook and phases == set(range(last + 1)), f"{path.name}: missing river phases {phases}")
            if bell == relay_route.TEAL:
                require(shoulder, "skipped the shoulder jump")
                require(launched == replay.get("boost", False), "wrong launch method")
                require(not launched or charged, "boost without a landing impulse")
        require(event is None and self.before["phase"] == "won", f"{path.name}: incomplete replay")
        require(self.before["ready"] == (1 << self.seats) - 1, f"{path.name}: incomplete team")
        require(self.before["state_hash"] == replay["state_hash"], f"{path.name}: wrong replay hash")
        require(self.before["cleared"] == (1 << level) - 1, f"{path.name}: lost campaign progress")
        name = f"1-3-{self.seats}p bell {bell}" if bell else path.name
        if replay.get("boost"):
            name += " assisted"
        print(f"{name}: {replay['frames']} frames, {replay['state_hash']} OK", flush=True)

    def missed_catch(self):
        # Branch at pickup. Stand still instead of following the rider, wait
        # for the wind to turn, then restore the flight for the actual catch.
        saved, packet = self.before, self.previous
        for seat in range(self.seats):
            self.runtime.action(32 + seat * 8, True)
        missed = False
        returned_wind = None
        for tick in range(360):
            self.frame(f"missed catch {tick}")
            m = self.before["meadow"]
            require(m["stage"] == 2 and not self.before["unlocked"], "miss changed the roof lock")
            if m["phase"] == mill_route.FLY:
                require(m["wind"] == saved["meadow"]["wind"], "gust changed under the same hat")
            if m["phase"] == mill_route.LOST and not missed:
                missed = True
                self.reject_bad_packets(checkpoint=True)
            if missed and m["phase"] == mill_route.SEEK:
                if returned_wind is None:
                    returned_wind = m["wind"]
                    require(returned_wind != saved["meadow"]["wind"], "miss did not reverse the gust")
                elif m["wind"] != returned_wind:
                    # This reversal does not change phase. It must still
                    # draw the new landing cue immediately on the client.
                    break
        else:
            raise AssertionError("missing miss, return or wind change")
        self.codec.load(packet)
        self.before, self.previous = saved, packet

    def wind_rescues(self):
        # Reuse the input routes for a late handoff and a three-level
        # tower. Advance each tick from the restored packet, as on replay.
        audit = self

        class NetworkRun(Run):
            def __init__(self, host, count, level):
                super().__init__(host, count, level)
                audit.seats = count
                audit.blank = audit.previous = audit.codec.pack()
                audit.before = model(host)

            def tick(self, frames=1):
                for _ in range(frames):
                    audit.frame(f"{self.n}P rooftop relief frame {self.frame}")
                    self.s = audit.before
                    self.frame += 1

        mill_route.check_wind(self.runtime, NetworkRun, mill)

    def simultaneous_bells(self):
        # Branch off the recorded approach, then put it back for the selected route.
        saved, packet = self.before, self.previous
        crew = [i for i in range(self.seats) if saved["meadow"]["team"] & (1 << i)]
        crew.sort(key=lambda i: saved["players"][i]["x"])
        for seat in (crew[0], crew[-1]):
            self.runtime.action(32 + 8 * seat + relay_route.JUMP, True)
        timers = []
        for tick in range(60):
            self.frame(f"simultaneous bells {tick}")
            m = self.before["meadow"]
            require(m["phase"] == 2 and m["travel"] == balance_route.STROKE and not m["hook"],
                    "one seat won the tie")
            if m["timer"]:
                timers.append(m["timer"])
        require(timers == list(range(30, 0, -1)), "lost the bell conflict on restore")
        self.codec.load(packet)
        self.before, self.previous = saved, packet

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

    def reject_bad_packets(self, checkpoint=False):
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
        if checkpoint:
            cases.update({
                "missing assignment": damaged({12: 128}),
                "invalid team size": damaged({12: 128 | ((1 << self.seats)-1) << 1}),
                "missing stage": damaged({11: 0}),
                "unknown stage": damaged({11: 2 if state["level"] == 2 else 3}),
                "unknown checkpoint phase": damaged({25: 255}),
                "excess travel": damaged({26: 255}),
            })
            if state["level"] in (2, 4):
                cases["invalid clock"] = damaged({28: 255})
                if state["level"] == 4 and state["meadow"]["stage"] == 2:
                    m = state["meadow"]
                    require(wire[29] == m["carrier"], "wrong airborne hat in snapshot")
                    cases["unknown airborne hat"] = damaged({29: self.seats + 1})
                    cases["wrong roof lock"] = damaged({8: 0 if state["unlocked"] else 22})
                    cases["obsolete basket"] = damaged({21: 1})
                    if m["phase"] == mill_route.FLY:
                        cases["no carrier"] = damaged({29: 0})
                        cases["glide too long"] = damaged({26: 73})
                        grounded = next((i + 1 for i, p in enumerate(state["players"]) if p["floor"]), None)
                        if grounded:
                            cases["grounded carrier"] = damaged({29: grounded})
                    else:
                        cases["carrier without flight"] = damaged({29: 1})
                        cases["invalid animation"] = damaged({26: 45 if m["phase"] == mill_route.LOST else 1})
                else:
                    cases["reserved checkpoint byte"] = damaged({29: 1})
            if state["level"] == 3:
                cases["obsolete bridge"] = damaged({4: wire[4] | 8})
                cases["obsolete deck"] = damaged({4: wire[4] | 16})
                if state["meadow"]["stage"] == 1:
                    cases["invalid ferry offset"] = damaged({26: 1})
                    cases["excess bell conflict"] = damaged({28: 31})
                else:
                    gold = state["meadow"]["hook"] == relay_route.GOLD
                    last = winch_route.EXIT if gold else balance_route.DOCK
                    cases["unknown river phase"] = damaged({25: last + 1})
                    cases["excess slide or tilt"] = damaged({28: 61 if gold else 33})
                    phase = state["meadow"]["phase"]
                    if gold and phase == winch_route.SLIDE:
                        cases["missing passenger"] = damaged({22: 0})
                        cases["slide past gate"] = damaged({28: 60})
                    elif not gold and phase in (balance_route.RETURN, balance_route.BOW):
                        # SJ v1 stores pose and takeoff in separate bytes.
                        # SJ v2 packs contact at bit 6 and takeoff at bit 23.
                        perch = {39: STAIR} if self.seats == 2 else {38: STAIR << 6, 39: 0}
                        cases["perch away from branch"] = damaged(perch)
                        if phase == balance_route.RETURN:
                            cases["return below pier"] = damaged({26: 1})
                            stomp = {45: 1} if self.seats == 2 else {40: wire[40] | 128}
                            cases["early stomp"] = damaged(stomp)
                        else:
                            cases["bow before halfway"] = damaged({26: balance_route.STROKE - 1})
                            cases["excess launch window"] = damaged({7: 13})
        elif state["meadow"]["team"]:
            cases["missing assignment"] = damaged({12: wire[12] & 1})
        else:
            cases["premature assignment"] = damaged({12: 2})
        if state["level"] == 3:
            rig, hook = state["meadow"]["rig"], state["meadow"]["hook"]
            require(wire[29] == rig | (hook << 2), "wrong relay rigging bits")
            cases.update({
                "missing or premature rig": damaged({29: (0 if rig else 1) | (hook << 2)}),
                "missing or premature hook": damaged({29: rig | (0 if hook else 4)}),
                "unknown rig": damaged({29: 3 | (hook << 2)}),
                "unknown hook": damaged({29: rig | (3 << 2)}),
                "reserved rigging bit": damaged({29: wire[29] | 16}),
            })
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
        if not checkpoint:
            print(f"{self.seats}P: {len(cases)} invalid packets rejected on both paths, invalid alpha rejected")


def checkpoint_inputs():
    keys = Inputs()
    for mask in (1, 2, 4, 5, 6):
        keys.submit("mask", mask)
        require(keys.sample() == (0, mask), "initial input lost")
        keys.begin_transition(directions=True)
        keys.submit("mask", mask)
        require(keys.sample() == (0, 0), "stale heartbeat moved a new team")
        keys.submit("mask", 0)
        keys.submit("mask", mask)
        require(keys.sample() == (0, mask), "new input blocked")
        keys.submit("mask", 0)
        keys.sample()


def main():
    checkpoint_inputs()
    rivers = {seats: river_replays(seats) for seats in (2, 6)}
    with room(0) as pair:
        audit = Audit(pair)
        for seats in range(2, 7):
            if seats > 2:
                audit.select(seats)
                audit.support_chain()
                audit.reject_bad_packets()
            if seats in rivers:
                audit.replay(1)
                audit.replay(2)
                for bell, replay in rivers[seats]:
                    audit.replay(3, bell, replay)
                audit.replay(4)
            if seats == 2:
                audit.bridge_failure()
                audit.reject_bad_packets()
        audit.wind_rescues()
        audit.restore_pair()
        print(f"Codec OK: {dict(audit.counts)}")


if __name__ == "__main__":
    main()
