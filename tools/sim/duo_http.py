# SPDX-License-Identifier: Apache-2.0
"""Local HTTP adapter for one simulator. Only the simulation loop owns the C module."""

from __future__ import annotations

import json
import socket
import threading
import time
from collections import deque
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from run_game import _rgb565_png_bytes
from duo_network import LOOPBACK

HOLD_TIMEOUT = 0.6
MAIL_ACTIONS = {5: 87, 6: 88, 7: 89, 8: 90}
MINE_LEVEL, MINE_ACTION = 11, 93
FIRST_LEVEL, FIRST_ACTION = 9, 91
HEAD_LEVEL, RUN_LEVEL = 10, 12
STAGE_ACTIONS = {**MAIL_ACTIONS, FIRST_LEVEL: FIRST_ACTION, HEAD_LEVEL: 92,
                 MINE_LEVEL: MINE_ACTION, RUN_LEVEL: 94}
MAIL_LEVEL, MAIL_ACTION = 7, MAIL_ACTIONS[7]  # Express Mail test fixture
CANCEL = 8  # Explicit system cancellation, never a deliberate mail key-up.
CONTROL_CODES = (3, 4, 81, 82, 83, 84, 85, 86, *STAGE_ACTIONS.values())


class Inputs:
    """Preserve short taps between ticks and expire a disconnected browser's held keys."""

    def __init__(self):
        self.lock = threading.Lock()
        self.pending = deque()
        self.controls = deque()
        self.mask = 0
        self.expires = 0.0
        self.connected = True
        self.wait_up = 0

    def set_connected(self, connected):
        with self.lock:
            self.connected = connected
            self.wait_up = 0
            self.mask = 0
            self.pending.clear()
            self.controls.clear()
            self.expires = 0.0

    def begin_transition(self, *, directions=False):
        """A heartbeat for an old hold must not become a fresh press after the epoch changes."""
        with self.lock:
            latest = self.pending[-1] if self.pending else self.mask
            # A late heartbeat from the flag must not move a player in a
            # new room. The continuous river does not change input epochs.
            self.wait_up = latest & (7 if directions else 4)
            self.pending.clear()
            self.mask = 0

    def submit(self, field, value):
        with self.lock:
            if not self.connected:
                return field == "mask" and value == 0
            if field == "code":
                if len(self.controls) >= 8:
                    return False
                self.controls.append(value)
            else:
                if self.wait_up:
                    if value & self.wait_up and time.monotonic() < self.expires:
                        self.expires = time.monotonic() + HOLD_TIMEOUT
                        return True
                    self.wait_up = 0
                latest = self.pending[-1] if self.pending else self.mask
                if value != latest:
                    if len(self.pending) >= 16:
                        return False
                    self.pending.append(value)
                self.expires = time.monotonic() + HOLD_TIMEOUT
            return True

    def sample(self, control=0):
        with self.lock:
            if self.controls:
                control = self.controls.popleft()
            if control or time.monotonic() >= self.expires:
                cancel = not control and bool(self.mask & 4)
                self.mask = 0
                self.pending.clear()
                if cancel:
                    return 0, CANCEL
            elif self.pending:
                self.mask = self.pending.popleft()
            return control, self.mask


class Preview(ThreadingHTTPServer):
    # HTTPServer enables SO_REUSEADDR, which on Windows can admit a second
    # room on an already occupied port.
    allow_reuse_address = not hasattr(socket, "SO_EXCLUSIVEADDRUSE")

    def server_bind(self):
        if hasattr(socket, "SO_EXCLUSIVEADDRUSE"):
            self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        super().server_bind()

    def __init__(self, port, seat):
        self.seat = seat
        self.network = None
        self.connected = True
        self.inputs = Inputs()
        self.lock = threading.Lock()
        # The guest publishes before acknowledging. Keep a short window so the
        # browser can ask for the exact frame it just sampled from the owner.
        self.frames = deque(maxlen=16 if seat else 1)
        super().__init__((LOOPBACK, port), Handler)

    def set_connected(self, connected):
        self.inputs.set_connected(connected)
        with self.lock:
            self.connected = connected

    def publish(self, state, pixels):
        # Publish atomically, so each PNG carries the metadata for exactly its own step.
        with self.lock:
            self.frames.append((state, pixels))

    def page(self):
        # The single-player Host serves only play.html. Share its input adapter
        # without extending the engine or exposing a static file directory.
        solo = Path(__file__).with_name("play.html").read_text(encoding="utf-8")
        start = solo.index("<!-- touch-pad:start -->")
        pad = solo[start:solo.index("<!-- touch-pad:end -->", start)]
        template = Path(__file__).with_name("duo.html").read_text(encoding="utf-8")
        return template.replace("__TOUCH_PAD__", pad).replace("__DUO_PORTS__", json.dumps(self.ports)).encode()

    @contextmanager
    def serving(self, ports):
        self.ports = ports
        self.origins = {f"http://{LOOPBACK}:{p}" for p in ports}
        thread = threading.Thread(target=self.serve_forever, args=(0.05,), daemon=True)
        thread.start()
        try:
            yield
        finally:
            self.shutdown()
            thread.join()


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    timeout = 4
    server: Preview

    def log_message(self, *args):
        pass

    def handle_one_request(self):
        # Reloading a multi-view page cancels in-flight frame requests and
        # idle keep-alives. Windows reports either a reset or an abort.
        try:
            super().handle_one_request()
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            self.close_connection = True

    def allowed(self):
        origin = self.headers.get("Origin")
        if self.headers.get("Host") != f"{LOOPBACK}:{self.server.server_port}" or (
            origin and origin not in self.server.origins
        ):
            self.send_error(403)
            return False
        return True

    def respond(self, body=b"", content_type="application/json", state=None):
        self.send_response(200 if body else 204)
        origin = self.headers.get("Origin")
        if origin:
            self.send_header("Access-Control-Allow-Origin", origin)
            self.send_header("Vary", "Origin")
            self.send_header("Access-Control-Expose-Headers", "X-Mosaico-State")
            self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
            self.send_header("Access-Control-Allow-Headers", "Content-Type")
            self.send_header("Access-Control-Max-Age", "600")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Type", content_type)
        if body:
            self.send_header("Content-Length", str(len(body)))
        if state is not None:
            self.send_header("X-Mosaico-State", json.dumps(state, separators=(",", ":")))
        self.end_headers()
        if body:
            self.wfile.write(body)

    def do_OPTIONS(self):
        if self.allowed():
            self.respond()

    def do_GET(self):
        if not self.allowed():
            return
        url = urlsplit(self.path)
        path = url.path
        if path == "/":
            self.respond(self.server.page(), "text/html; charset=utf-8")
        elif path == "/favicon.ico":
            self.respond()
        elif path == "/api/v1/network" and self.server.network is not None:
            self.respond(json.dumps(self.server.network.snapshot()).encode())
        elif path in ("/api/v1/frame", "/api/v1/state"):
            requested = parse_qs(url.query).get("seq", [None])[0]
            with self.server.lock:
                connected = self.server.connected
                frames = self.server.frames
                frame = (
                    frames[-1]
                    if requested is None
                    else next((f for f in reversed(frames) if str(f[0]["seq"]) == requested), None)
                )
            if frame is None:
                self.send_error(409, "Step outside frame history")
                return
            state, pixels = frame
            if not connected:
                state = {**state, "synced": False}
            if path.endswith("/frame"):
                self.respond(_rgb565_png_bytes(*pixels), "image/png", state)
            else:
                self.respond(json.dumps(state).encode())
        else:
            self.send_error(404)

    def do_POST(self):
        if not self.allowed():
            return
        if self.path == "/api/v1/input":
            field, valid = "mask", range(8)
        elif self.path in ("/api/v1/control", "/api/v1/network"):
            if self.server.seat != 0:
                self.send_error(403)
                return
            field, valid = "code", CONTROL_CODES
        else:
            self.send_error(404)
            return
        try:
            length = int(self.headers.get("Content-Length", 0))
            if not 0 < length <= 128 or self.headers.get_content_type() != "application/json":
                raise ValueError
            data = json.loads(self.rfile.read(length))
            if not isinstance(data, dict):
                raise ValueError
            if self.path == "/api/v1/network":
                if not self.server.network.configure(data):
                    raise ValueError
                self.respond(b'{"ok":true}')
                return
            if field == "mask" and list(data) == ["cancel"] and data["cancel"] is True:
                value = CANCEL
            elif list(data) == [field] and type(data[field]) is int and data[field] in valid:
                value = data[field]
            else:
                raise ValueError
        except (ValueError, RecursionError):
            self.send_error(400)
            return
        if not self.server.inputs.submit(field, value):
            self.send_error(429)
            return
        self.respond(b'{"ok":true}')
