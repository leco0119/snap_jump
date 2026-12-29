#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Drive two independent simulators through their own HTTP inputs on a shared test clock."""

import argparse
import io
import json
import socket
import time
from concurrent.futures import ThreadPoolExecutor
from http.client import HTTPConnection
from pathlib import Path

from PIL import Image

from duo import room
from duo_http import HOLD_TIMEOUT, Preview

HERE = Path(__file__).resolve().parent
OUTPUT = HERE.parents[1] / ".codex-runs" / "duo-check"
RIGHT, JUMP = 2, 4
AIR, SHOULDER, BRIDGE = 0, 2, 5


def request(port, route, status=200, **payload):
    conn = HTTPConnection("127.0.0.1", port, timeout=5)
    try:
        body = json.dumps(payload) if payload else None
        conn.request("POST" if payload else "GET", "/api/v1/" + route, body, {"Content-Type": "application/json"})
        response = conn.getresponse()
        data = response.read()
        if response.status != status:
            raise AssertionError(f"{port}/{route}: {response.status} {data[:200]}")
        return data, response.getheader("X-Mosaico-State")
    finally:
        conn.close()


class Run:
    def __init__(self, pair):
        self.pair = pair
        self.ports = pair.ports
        self.steps = self.checkpoints = 0
        self.held = [0, 0]
        self.sent = [0.0, 0.0]
        self.state = None
        self.mark("spawn", level=3, count=2, tick=0, phase="playing")

    def check(self, ok, message):
        if not ok:
            raise AssertionError(f"step {self.steps}: {message}")

    def mark(self, name, picture=False, **expected):
        states = [json.loads(request(port, "state")[0]) for port in self.ports]
        a, b = states
        self.check(a["pid"] != b["pid"] and (a["seat"], b["seat"]) == (0, 1), "wrong processes or seats")
        mismatch = [k for k in (a.keys() | b.keys()) - {"pid", "seat"} if k not in a or k not in b or a[k] != b[k]]
        self.check(not mismatch, f"{name}: differing fields {mismatch}")
        self.check(a["synced"] and a["seq"] == self.steps, f"{name}: stale or unsynced state")
        if self.state is not None:
            self.check(a["state_hash"] == self.state["state_hash"], f"{name}: stale HTTP hash")
        for key, value in expected.items():
            self.check(a[key] == value, f"{name}: expected {key}={value}, got {a[key]}")
        self.state = a
        self.checkpoints += 1
        if picture:
            frames = []
            for i, port in enumerate(self.ports):
                data, header = request(port, "frame")
                self.check(json.loads(header) == states[i], f"{name}: frame metadata mismatch for P{i + 1}")
                with Image.open(io.BytesIO(data)) as image:
                    self.check(image.format == "PNG" and image.size == (480, 480), "invalid game frame")
                    frames.append(image.convert("RGB").tobytes())
                (OUTPUT / f"{name}-p{i + 1}.png").write_bytes(data)
            if not (a["falling"] or a["retry"] or a["phase"] == "won"):
                self.check(frames[0] != frames[1], f"{name}: missing local seat indicators")
        print(f"{name:16} seq={self.steps:4} tick={a['tick']:4} hash={a['state_hash']} OK", flush=True)

    def keys(self, seat, mask):
        request(self.ports[seat], "input", mask=mask)
        self.held[seat] = mask
        self.sent[seat] = time.monotonic()

    def advance(self, count=1):
        for _ in range(count):
            # Keep long holds alive even on slow machines, without timing the game by wall clock.
            for seat, mask in enumerate(self.held):
                if mask and time.monotonic() - self.sent[seat] >= 0.2:
                    self.keys(seat, mask)
            self.state = self.pair.step()
            self.steps += 1
            self.check(self.state["seq"] == self.steps and self.state["synced"], "lost a synchronized step")

    def move(self, seat, mask, ticks, settle=8):
        self.keys(seat, mask)
        self.advance(ticks)
        self.keys(seat, 0)
        self.advance(settle)

    def control(self, code):
        request(self.ports[0], "control", code=code)
        self.held = [0, 0]
        self.advance()


def riding(t):
    t.keys(1, JUMP)
    t.advance(12)
    t.move(1, JUMP | RIGHT, 10, 46)
    t.mark("shoulder", plate=0)
    base, rider = t.state["players"]
    t.check(
        rider["support"] == 0 and rider["floor"] == SHOULDER and base["y"] - rider["y"] == 51,
        "guest missed host's shoulder",
    )
    t.move(0, RIGHT, 37)
    t.mark("carried", picture=True, plate=3, bridge=21)
    a, b = t.state["players"]
    dx = a["x"] - base["x"]
    t.check(b["support"] == 0 and dx > 100 and abs(b["x"] - rider["x"] - dx) <= 1, "rider slipped")
    t.keys(1, JUMP)
    t.advance()
    # One person still supports the bridge in a two-player room.
    t.mark("unloaded", plate=1, bridge=21)
    t.check(t.state["players"][1]["floor"] == AIR, "guest did not jump")
    t.keys(1, 0)
    t.advance(55)
    t.mark("reloaded", plate=3, bridge=21)
    t.check(t.state["players"][1]["support"] == 0, "guest did not land back on host")
    t.control(3)
    frozen = t.state["state_hash"]
    t.advance(8)
    t.mark("paused", phase="paused", state_hash=frozen)
    t.control(3)
    t.mark("resumed", phase="playing", plate=3)


def broken_bridge(t, initial):
    t.control(4)
    t.mark("restart", level=3, phase="playing", tick=1, plate=0, bridge=0)
    t.move(0, RIGHT, 49)
    t.move(1, RIGHT, 51)
    t.move(0, RIGHT, 20)
    t.mark("crossing", picture=True, plate=2, far=0, bridge=21)
    crossing = t.steps
    runner = t.state["players"][0]
    t.check(210 < runner["x"] < 336 and runner["floor"] == BRIDGE, "host not on bridge")
    t.keys(1, JUMP)
    t.advance()
    t.mark("broken", picture=True, plate=0, bridge=0, falling=1)
    # The preview may sample the guest just after a bridge disappears.
    frame, header = request(t.ports[1], f"frame?seq={crossing}")
    previous = json.loads(header)
    t.check(previous["seq"] == crossing and previous["bridge"] == 21, "wrong buffered step")
    t.check(frame == (OUTPUT / "crossing-p2.png").read_bytes(), "buffered frame changed")
    t.check(t.state["players"][0]["floor"] == AIR, "host stayed on missing bridge")
    t.keys(1, 0)
    for _ in range(50):
        t.advance()
        if t.state["retry"]:
            break
    t.mark("water", picture=True, phase="retry", wet=1, retry=48)
    t.advance(48)
    request(t.ports[1], f"frame?seq={crossing}", status=409)
    t.mark(
        "team-reset",
        phase="playing",
        level=3,
        tick=0,
        state_hash=initial["state_hash"],
        cleared=initial["cleared"],
        players=initial["players"],
    )


def replays(t):
    for level in range(1, 5):
        data = json.loads((HERE / f"replays/1-{level}-2p.json").read_text(encoding="utf-8"))
        t.control(80 + level)
        # The recordings include single-keyboard seat selection and room setup.
        # Only the per-player key masks are sent through the two network endpoints.
        cursor = 0
        for event in data["events"]:
            code = event["code"]
            if 32 <= code < 48:
                t.advance(event["frame"] - cursor)
                cursor = event["frame"]
                t.keys(*divmod(code - 32, 8))
        t.advance(data["frames"] - cursor)
        t.mark(f"1-{level} won", phase="won", level=level, ready=3, cleared=(1 << level) - 1)


def demonstration(t):
    t.control(86)
    seen = []
    for _ in range(900):
        s = t.state
        if not s["demo"]:
            break
        events = (
            s["players"][1]["support"] == 0 and s["plate"] == 3,
            s["plate"] == 1 and s["players"][1]["floor"] == AIR and s["bridge"] == 21,
            s["plate"] == 3 and s["players"][1]["support"] == 0,
            s["plate"] == 2 and s["players"][0]["floor"] == BRIDGE,
            s["falling"] == 1 and not s["bridge"] and not s["plate"],
            s["wet"] == 1 and s["phase"] == "retry",
            s["tick"] == 0 and s["phase"] == "playing",
        )
        if len(seen) < len(events) and events[len(seen)]:
            seen.append(s["seq"])
        t.advance()
    t.check(len(seen) == 7, f"incomplete demonstration, matched steps {seen}")
    t.mark("demo-end", demo="", level=3, phase="playing", plate=0, bridge=0)
    t.control(86)
    t.advance(50)
    t.control(4)
    t.mark("demo-cancel", demo="", level=3, tick=1)
    t.check(not any(p["keys"] for p in t.state["players"]), "script keys survived cancellation")


def boundaries(t):
    for seat, port in enumerate(t.ports):
        try:
            duplicate = Preview(port, seat)
        except OSError:
            pass
        else:
            duplicate.server_close()
            raise AssertionError(f"Duplicate listener on port {port}")
        request(port, "input", status=400, mask=8)
        request(port, "input", status=400, mask=RIGHT, seat=1 - seat)
    request(t.ports[1], "control", status=403, code=4)
    # Simulate a browser vanishing before it can deliver keyup.
    request(t.ports[0], "input", mask=RIGHT)
    request(t.ports[1], "input", mask=JUMP)
    t.advance()
    t.check([p["keys"] for p in t.state["players"]] == [RIGHT, JUMP], "simultaneous inputs lost")
    time.sleep(HOLD_TIMEOUT + 0.05)
    t.advance()
    t.mark("expired")
    t.check(not any(p["keys"] for p in t.state["players"]), "expired input survived")
    # A real unexpected socket failure must use the same path as the network controls.
    old = t.pair.link.sock.getsockname()
    t.pair.link.sock.shutdown(socket.SHUT_RDWR)
    t.advance()
    t.mark("socket-resume", cleared=15)
    t.check(t.pair.link.sock.getsockname() != old, "TCP connection was not replaced")


def reconnect(t):
    request(t.ports[1], "network", status=403, cut=True)
    request(t.ports[0], "network", status=400, profile="invalid")
    t.control(83)
    t.keys(0, RIGHT)
    t.advance(4)
    before = t.state
    request(t.ports[1], "input", mask=JUMP)  # Pending, not yet sampled.
    request(t.ports[0], "network", cut=True)

    def observe():
        end = time.monotonic() + 1
        while time.monotonic() < end:
            states = [json.loads(request(p, "state")[0]) for p in t.ports]
            if all(not s["synced"] for s in states):
                break
            time.sleep(0.02)
        else:
            raise AssertionError("Both views must signal the outage")
        for port in t.ports:
            request(port, "input", status=429, mask=RIGHT)
        request(t.ports[0], "control", status=429, code=81)
        time.sleep(0.7)
        for port in t.ports:
            state = json.loads(request(port, "state")[0])
            for key in ("seq", "state_hash", "tick", "cleared"):
                t.check(state[key] == before[key], f"changed {key} during outage")
        net = json.loads(request(t.ports[0], "network")[0])
        t.check(net["status"] == "offline", "unexpected recovery during outage")

    with ThreadPoolExecutor(max_workers=1) as pool:
        pending = pool.submit(observe)
        t.advance()
        pending.result()
    t.held = [0, 0]
    t.mark("resume-2s", tick=before["tick"] + 1, level=3, cleared=15)
    t.check(not any(p["keys"] for p in t.state["players"]), "stale input after reconnect")
    t.check(t.state["players"][1]["floor"] != AIR, "queued jump escaped the outage")
    t.keys(1, JUMP)
    t.advance()
    t.mark("new-input")
    t.check(t.state["players"][1]["vy"] < 0, "new guest jump ignored")
    net = json.loads(request(t.ports[0], "network")[0])
    t.check(net["status"] == "online" and net["reconnects"] == 2, "missing resume confirmation")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--quick", action="store_true", help="skip the four full two-player replays")
    args = parser.parse_args()
    OUTPUT.mkdir(parents=True, exist_ok=True)
    with room(0, level=3) as pair:
        t = Run(pair)
        initial = t.state
        riding(t)
        broken_bridge(t, initial)
        if not args.quick:
            replays(t)
            demonstration(t)
            boundaries(t)
            reconnect(t)
        print(f"{t.steps} synchronized steps, {t.checkpoints} paired HTTP checks. Frames: {OUTPUT}")


if __name__ == "__main__":
    main()
