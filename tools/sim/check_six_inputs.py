#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Play 1-3 through six HTTP inputs with jitter, message loss and a P6 disconnect."""

from concurrent.futures import ThreadPoolExecutor
from datetime import datetime
import json
import time

from check_duo import AIR, HERE, JUMP, RIGHT, request
from check_network import require
from duo_snapshot import snapshot_room
from six_demo import DEMO, IDLE, MARKS, check_route

OUTPUT = HERE.parents[1] / ".codex-runs" / "six-check"
CUT_AT = 320  # All players are stationary, with P6 on P4 on P3.
SEED = 20261229


class Live:
    def __init__(self, room, report):
        self.room = room
        self.report = report
        count = len(room.ports)
        self.masks = (0,) * count
        self.refreshed = time.monotonic()
        self.posts = [0] * count
        self.marks = {}
        self.ports = tuple(room.ports)
        self.pids = tuple(room.pids)
        report.update(ports=self.ports, pids=self.pids, input_posts=self.posts, milestones=self.marks)
        require(len(set(self.ports)) == len(set(self.pids)) == count, "expected independent endpoints and processes")
        require([p.seat for p in room.peers] == list(range(1, count)), "wrong guest order")

    def post(self, seat, mask):
        request(self.ports[seat], "input", mask=mask)
        self.posts[seat] += 1

    def refresh(self):
        now = time.monotonic()
        if now - self.refreshed >= 0.15:
            for seat, mask in enumerate(self.masks):
                if mask:
                    self.post(seat, mask)
            self.refreshed = now

    def wait(self, ready, message):
        # Pause only the test clock. Keep the simulated links and held inputs alive.
        end = time.monotonic() + 1.5
        while not ready():
            require(time.monotonic() < end, f"step {self.room.seq}: {message}")
            self.refresh()
            self.room.pump(0.01)

    def inputs(self, *changes):
        # Wait for the remote edges to reach the owner before its next update.
        # A press and release can both be submitted here without an intervening tick.
        targets = {}
        for masks in changes:
            for seat, (old, new) in enumerate(zip(self.masks, masks)):
                if old == new:
                    continue
                if seat:
                    peer = self.room.peers[seat - 1]
                    targets[seat] = targets.get(seat, peer.ack_input) + 1
                self.post(seat, new)
            self.masks = masks
        if targets:
            self.wait(
                lambda: all(self.room.peers[i - 1].ack_input >= n for i, n in targets.items()),
                f"unacknowledged input transitions {targets}",
            )

    def states(self):
        return [json.loads(request(port, "state")[0]) for port in self.ports]

    def mark(self, name, owner, expected):
        seq = owner["seq"]
        self.wait(lambda: all(seq in p.verified for p in self.room.peers), f"{name}: missing guest receipt")
        states = self.states()
        require(not owner["demo"], "input test entered scripted playback")
        for seat, s in enumerate(states):
            require(s["seat"] == seat and s["pid"] == self.pids[seat], f"{name}: wrong endpoint P{seat + 1}")
            require(s["synced"] and s["seq"] == seq, f"{name}: P{seat + 1} offline or stale")
            fields = (s.keys() | owner.keys()) - {"render_alpha", "seat", "pid"}
            diff = [key for key in fields if s.get(key) != owner.get(key)]
            require(not diff, f"{name}: P{seat + 1} differs at {diff}")
            if seat:
                require(self.room.peers[seat - 1].verified[seq] == owner["state_hash"], f"{name}: receipt mismatch")
        for key, value in expected.items():
            require(owner[key] == value, f"{name}: expected {key}={value}, got {owner[key]}")
        mark = self.marks[name] = {k: owner[k] for k in ("seq", "tick", "plate", "bridge", "falling", "wet", "retry")}
        mark["hashes"] = [s["state_hash"] for s in states]
        mark["support"] = [p["support"] for p in owner["players"]]
        print(f"{name:15} seq={seq:3} hash={owner['state_hash']} all {len(states)} OK", flush=True)

    def cut(self, before):
        self.mark("before-cut", before, {"plate": 47, "bridge": 21})
        peers = self.room.peers
        sockets = [p.link.sock for p in peers]
        generations = [p.network.generation for p in peers]
        # Queue actions at the host, a healthy peer and the affected peer. All must
        # be discarded by the reconnect barrier before the next physics step.
        self.inputs((RIGHT, 0, 0, JUMP, 0, JUMP))
        request(self.ports[0], "network", cut=True)
        self.masks = IDLE

        def observe():
            end = time.monotonic() + 1.2
            while any(s["synced"] for s in self.states()):
                require(time.monotonic() < end, "not all six views froze")
                time.sleep(0.02)
            for delay in (0.55, 0):
                for seat, state in enumerate(self.states()):
                    require(not state["synced"] and state["seq"] == before["seq"], "advanced while disconnected")
                    require(state["state_hash"] == before["state_hash"], "world changed during outage")
                    request(self.ports[seat], "input", status=429, mask=RIGHT)
                time.sleep(delay)

        with ThreadPoolExecutor(max_workers=1) as pool:
            observer = pool.submit(observe)
            start = time.monotonic()
            after = self.room.step()
            elapsed = time.monotonic() - start
            observer.result()
        replaced = [p.seat + 1 for p, sock in zip(peers, sockets) if p.link.sock is not sock]
        new_generations = [p.network.generation for p in peers]
        self.report["cut"] = dict(
            elapsed_s=round(elapsed, 3), replaced=replaced, before=generations, after=new_generations
        )
        require(elapsed >= 1.95, "two-second outage ended early")
        require(replaced == [6] and sockets[-1].fileno() == -1, "wrong TCP connection replaced")
        require(new_generations == [*generations[:-1], generations[-1] + 1], "wrong connection generation")
        require(after["seq"] == before["seq"] + 1 and after["tick"] == before["tick"] + 1, "jumped after cut")
        require(after["players"] == before["players"], "stale inputs escaped the outage")
        self.mark("resumed", after, {"plate": 47, "bridge": 21})
        return after

    def tap(self):
        # A full press/release arrives between two updates. Lose the first P6
        # input message deliberately. Only its retry should deliver the jump.
        peer = self.room.peers[-1]
        edge = peer.ack_input + 1
        peer.network.force(edge, "input", "drop")
        self.inputs((0, 0, 0, 0, 0, JUMP), IDLE)
        require((edge, "input") not in peer.network.forced, "did not drop P6's tap")
        landed = False
        for i in range(60):
            state = self.room.step()
            p = state["players"][5]
            require(p["keys"] == (JUMP if i == 0 else 0), "lost or repeated tap edge")
            if i == 0:
                require(p["floor"] == AIR and p["vy"] < 0, "tap did not jump")
                self.mark("tap-press", state, {})
            elif i == 1:
                self.mark("tap-release", state, {})
            if p["floor"] != AIR:
                landed = True
            require(not landed or p["floor"] != AIR, "tap caused a second jump")
        require(landed, "P6 did not return to the bank")
        self.mark("tap-landed", state, {"wet": 0, "falling": 0})

    def play(self):
        trace = {}
        for seq, (masks, _) in enumerate(DEMO, 1):
            if masks != self.masks:
                self.inputs(masks)
            self.refresh()
            state = trace[seq] = self.cut(trace[CUT_AT]) if seq == CUT_AT + 1 else self.room.step()
            require(state["seq"] == seq, f"unexpected step {state['seq']}")
            actual = tuple(p["keys"] for p in state["players"])
            require(actual == masks, f"step {seq}: expected {masks}, got {actual}")
            if seq in MARKS:
                name, expected = MARKS[seq]
                self.mark(name, state, expected)
        check_route(trace)
        self.report["route_steps"] = len(trace)
        self.tap()
        net = self.report["network"] = self.room.network.snapshot()
        require([p["reconnects"] for p in net["peers"]] == [0, 0, 0, 0, 1], "unexpected reconnects")
        require(all(p["profile"] == "poor" and p["dropped"] for p in net["peers"]), "missing poor-link coverage")


def main():
    directory = OUTPUT / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    path = directory / "http-inputs.json"
    report = dict(seed=SEED, profile="poor", passed=False, scope="HTTP input edges with waits between physics steps")
    try:
        with snapshot_room(0, players=6, profile="poor", seed=SEED) as room:
            Live(room, report).play()
        report["passed"] = True
    except Exception as exc:
        report["error"] = f"{type(exc).__name__}: {exc}"
        raise
    finally:
        path.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(path, flush=True)


if __name__ == "__main__":
    main()
