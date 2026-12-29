#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Play 1-3 through both real HTTP input endpoints under mixed latency and loss."""

from concurrent.futures import ThreadPoolExecutor
from datetime import datetime
import json
import socket
import time
from unittest.mock import patch

from check_duo import AIR, BRIDGE, JUMP, RIGHT, SHOULDER, Run, request
from check_snapshots import OUTPUT
from duo_snapshot import snapshot_room


class Live(Run):
    def __init__(self, pair):
        self.marks = {}
        super().__init__(pair)

    def mark(self, name, **expected):
        # Briefly stop the test clock at a checkpoint. The link keeps running.
        self.pair.pump(0.2)
        a, b = [json.loads(request(port, "state")[0]) for port in self.ports]
        self.check((a["pid"], b["pid"]) == self.pair.pids, "process replaced")
        self.check(a["seq"] == b["seq"] == self.steps, "viewer did not catch up")
        self.check(a["synced"] and b["synced"], "offline")
        for field in (set(a) | set(b)) - {"render_alpha"}:
            if field not in ("seat", "pid"):
                self.check(a.get(field) == b.get(field), f"{name}: different {field}")
        for field, value in expected.items():
            self.check(a[field] == value, f"{name}: {field}={a[field]}, expected {value}")
        self.check(self.pair.verified.get(self.steps) == a["state_hash"], "missing viewer receipt")
        self.marks[name] = {k: a[k] for k in ("seq", "state_hash", "tick", "plate", "bridge", "falling", "wet")}
        self.state = a
        print(f"{name:14} step={self.steps} hash={a['state_hash']} OK", flush=True)

    def jump_tap(self):
        # Queue press AND release before the next physics update, drop one uplink message.
        self.pair.network.force(self.pair.ack_input + 1, "input", "drop")
        self.keys(1, JUMP)
        self.keys(1, 0)
        for _ in range(10):
            self.advance()
            if self.state["players"][1]["vy"] < 0:
                self.check(self.state["players"][1]["floor"] == AIR, "invalid takeoff")
                self.check(not self.pair.network.forced, "uplink fault not exercised")
                return
        self.check(False, "lost tap")

    def cut(self):
        before = self.state
        old = self.pair.link.sock.getsockname()
        self.keys(1, JUMP)
        request(self.ports[0], "network", cut=True)

        def observe():
            time.sleep(0.25)
            for delay in (0.5, 0):
                for port in self.ports:
                    s = json.loads(request(port, "state")[0])
                    self.check(not s["synced"] and s["seq"] == before["seq"], "world advanced offline")
                    self.check(s["state_hash"] == before["state_hash"], "world changed offline")
                    request(port, "input", status=429, mask=RIGHT)
                request(self.ports[0], "control", status=429, code=4)
                time.sleep(delay)

        with ThreadPoolExecutor(max_workers=1) as pool:
            check = pool.submit(observe)
            self.held = [0, 0]
            self.advance()
            check.result()
        self.check(old != self.pair.link.sock.getsockname(), "expected a new socket")
        self.advance(6)
        self.mark("resume", plate=3, bridge=21)
        self.check(not any(p["keys"] for p in self.state["players"]), "stale input survived cut")

    def one_way_loss(self):
        # Keep the browser's held direction alive while the uplink goes silent.
        self.control(4)
        self.advance(8)
        self.keys(1, RIGHT)
        self.advance(10)
        self.check(self.state["players"][1]["keys"] == RIGHT, "direction not registered")
        with patch.object(self.pair.network, "plan", side_effect=self.blackout("input")):
            self.advance(48)
            self.check(not self.state["players"][1]["keys"], "direction did not expire")
        self.advance(10)
        self.check(self.state["players"][1]["keys"] == RIGHT, "held direction was not restored")
        self.keys(1, 0)
        self.advance(8)
        self.mark("uplink-back")

        # Stale guest heartbeats alone must not keep a frozen viewer online.
        generation = self.pair.network.generation
        with patch.object(self.pair.network, "plan", side_effect=self.blackout("snapshot")):
            for _ in range(270):
                self.advance()
                if self.pair.network.generation > generation:
                    break
            self.check(self.pair.network.generation == generation + 1, "no recovery after downlink timeout")
        self.advance(6)
        self.mark("downlink-back")

    def blackout(self, direction):
        network = self.pair.network
        plan = network.plan

        def drop(seq, kind):
            if kind == direction:
                network.force(seq, kind, "drop")
            return plan(seq, kind)

        return drop

    def play(self):
        initial = self.state
        self.keys(1, JUMP)
        self.advance(12)
        self.move(1, JUMP | RIGHT, 10, 46)
        self.mark("shoulder", plate=0)
        base, rider = self.state["players"]
        self.check(rider["floor"] == SHOULDER and rider["support"] == 0, f"missed shoulder: {base}, {rider}")
        self.move(0, RIGHT, 37)
        self.mark("carried", plate=3, bridge=21)
        a, b = self.state["players"]
        dx = a["x"] - base["x"]
        self.check(dx > 100 and abs(b["x"] - rider["x"] - dx) <= 1, "rider slipped")
        self.cut()
        self.jump_tap()
        self.mark("unloaded", plate=1, bridge=21)
        self.advance(55)
        self.mark("reloaded", plate=3, bridge=21)
        self.check(self.state["players"][1]["support"] == 0, "did not return to shoulder")

        self.control(4)
        self.move(0, RIGHT, 49)
        self.move(1, RIGHT, 51)
        self.move(0, RIGHT, 20)
        self.mark("crossing", plate=2, bridge=21)
        self.check(self.state["players"][0]["floor"] == BRIDGE, "owner not on bridge")
        self.jump_tap()
        self.mark("broken", plate=0, bridge=0, falling=1)
        self.check(self.state["players"][0]["floor"] == AIR, "owner floating on missing bridge")
        self.advance(16)
        self.mark("water", phase="retry", wet=1, retry=48)
        self.advance(48)
        self.mark("team-reset", state_hash=initial["state_hash"], tick=0)

        self.pair.link.sock.shutdown(socket.SHUT_RDWR)
        self.advance()
        self.mark("socket-resume", tick=1)
        self.jump_tap()
        self.advance(5)
        self.mark("fresh-jump")
        self.check(self.state["players"][1]["vy"] < 0, "viewer input stopped after reconnect")


def main():
    with snapshot_room(0, profile="poor") as pair:
        live = Live(pair)
        live.play()
        live.one_way_loss()
        net = pair.network.snapshot()
        live.check(net["reconnects"] == 3 and net["smooth"] > 0, "no reconnect or no interpolated frames")
        directory = OUTPUT / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
        directory.mkdir(parents=True)
        path = directory / "http-inputs.json"
        report = dict(pids=pair.pids, milestones=live.marks, network=net)
        path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        print(path)


if __name__ == "__main__":
    main()
