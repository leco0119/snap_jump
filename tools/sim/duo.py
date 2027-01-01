# SPDX-License-Identifier: Apache-2.0
"""Run independent local Raylib Lite Hosts with a private TCP stream per guest."""

from __future__ import annotations

import argparse
import multiprocessing
import os
from pathlib import Path
import signal
import socket
import sys
import tempfile
import time
import webbrowser
import uuid
from contextlib import contextmanager

from duo_demo import DEMO

PROJECT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(PROJECT.parents[1] / "submodule/raylib-lite-engine/host"))
from run_game import GenericHostRuntime  # noqa: E402
from mine_demo import first_script, fixed_script, script as mine_script  # noqa: E402
from duo_http import (CANCEL, FIRST_LEVEL, HEAD_LEVEL, MAIL_ACTIONS, MINE_LEVEL, RUN_LEVEL,  # noqa: E402
                      STAGE_ACTIONS, Preview)
from mail_demo import script as mail_script  # noqa: E402
from duo_network import LOOPBACK, PROFILES, RETRY_DELAY, STEP_TIMEOUT, Link, Network, local_sockets  # noqa: E402

PROTOCOL = 2
DEFAULT_PORT = 8491


def demo_script(count):
    if count == 6:
        from six_demo import DEMO as six

        return six
    return [(row[:2], row[2]) for row in DEMO]


class Simulator:
    """Called by one thread. Only immutable completed frames go to the HTTP workers."""

    def __init__(self, runtime, preview, level, count=2):
        self.runtime = runtime
        self.preview = preview
        self.seat = preview.seat
        self.pid = os.getpid()
        self.count = count
        self.script = demo_script(count)
        self.stage_scripts = {stage: mail_script(count, stage) for stage in MAIL_ACTIONS}
        self.stage_scripts[MINE_LEVEL] = mine_script(count)
        self.stage_scripts[FIRST_LEVEL] = first_script(count)
        for stage in (HEAD_LEVEL, RUN_LEVEL):
            self.stage_scripts[stage] = fixed_script(count, stage)
        self.state = {}
        runtime.action(10 + count, True)
        runtime.action(STAGE_ACTIONS.get(level, 80 + level), True)
        runtime.action(112 + self.seat, True)
        self.capture(0, -1)

    def capture(self, seq, demo):
        data = self.runtime.metadata()
        if data.get("game_id") != "snap_jump" or data.get("count") != self.count:
            raise RuntimeError(f"Invalid {self.count}-player module state: {data}")
        mail, old = data.get("mail", {}), self.state.get("mail", {})
        mine, previous = data.get("mine"), self.state.get("mine")
        meadow_changed = (data["level"] != 3 and data["level"] == self.state.get("level") and
                          data.get("meadow", {}).get("stage") != self.state.get("meadow", {}).get("stage"))
        self.changed_task = (meadow_changed or
                             (mine is not None and previous is not None and
                              (mine["section"] != previous["section"] or
                               (mine["hung"] and not previous["hung"]) or
                              (mine.get("transfer") and not previous.get("transfer")) or
                               bool(data["retry"]) != bool(self.state["retry"]))) or
                             (mail.get("returning") and not old.get("returning")) or
                             (mail.get("swap") == 1 and old.get("swap") != 1))
        if self.changed_task:
            self.preview.inputs.begin_transition(directions=meadow_changed)
        self.state = {k: v for k, v in data.items() if k != "raster" and not k.startswith("host_")}
        script = self.stage_scripts.get(data["level"], self.script)
        self.state.update(seq=seq, seat=self.seat, pid=self.pid, demo=script[demo][1] if demo >= 0 else "")
        self.pixels = self.runtime.snapshot_rgb565()

    def demonstration(self):
        level = self.state["level"]
        if level in STAGE_ACTIONS:
            return STAGE_ACTIONS[level], self.stage_scripts[level]
        return 83, self.script

    @property
    def signature(self):
        # The game's replay hash deliberately excludes the chapter's completion bits.
        return [self.state["state_hash"], self.state["cleared"]]

    def confirm(self, other):
        if self.signature != other:
            raise RuntimeError(f"Mismatch at step {self.state['seq']}: local {self.signature}, remote {other}")
        self.state.update(synced=True, error="")
        self.preview.publish(self.state, self.pixels)

    def apply(self, seq, code, masks, demo):
        if code:
            self.runtime.action(code, True)
        for seat, mask in enumerate(masks):
            self.runtime.action(120 + seat if mask == CANCEL else 32 + 8 * seat + mask, True)
        self.runtime.step(False, False, False)
        self.capture(seq, demo)


@contextmanager
def simulator(port, seat, level, count=2):
    with Preview(port, seat) as preview, tempfile.TemporaryDirectory(prefix=f"jump-p{seat + 1}-") as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            yield Simulator(runtime, preview, level, count)
        finally:
            runtime.close()


class Peer:
    """Cache both replies for the current step across retries and TCP reconnects."""

    def __init__(self, node):
        self.node = node
        self.poll = self.step = None
        self.mask = 0

    def reply(self, message):
        node = self.node
        kind, seq, *fields = message
        if kind == "poll":
            if message != self.poll:
                if seq != node.state["seq"] + 1 or (self.poll and self.poll[1] == seq):
                    raise RuntimeError("Unexpected or conflicting input request")
                self.poll = message
                control, demo, cancel = fields
                _, self.mask = node.preview.inputs.sample(control or demo >= 0)
                if demo >= 0:
                    self.mask = node.demonstration()[1][demo][0][1]
                elif cancel:
                    self.mask = CANCEL
            return "keys", seq, self.mask
        if kind != "step" or not self.poll or self.poll[1] != seq:
            raise RuntimeError("Step without a corresponding poll")
        if message != self.step:
            if seq != node.state["seq"] + 1:
                raise RuntimeError("Conflicting step retry")
            self.step = message
            owner_mask, expected = fields
            _, _, code, demo, _ = self.poll
            node.apply(seq, code, (owner_mask, self.mask), demo)
            if node.signature != expected:
                return "mismatch", seq, expected, node.signature
            node.confirm(expected)
        if not node.preview.connected:
            node.preview.set_connected(True)
        return "ok", seq, node.signature


def guest(sock, port, level, rendezvous):
    signal.signal(signal.SIGINT, signal.SIG_IGN)
    link = Link(sock)
    try:
        with simulator(port, 1, level) as node:
            peer = Peer(node)
            link.send("join", PROTOCOL, node.preview.server_port, node.pid, node.signature)
            ports, initial, room_id = link.receive("start", PROTOCOL)
            sock.settimeout(STEP_TIMEOUT)
            node.confirm(initial)
            with node.preview.serving(ports):
                link.send("ready", 0)
                while True:
                    try:
                        response = peer.reply(link.read())
                        link.send(*response)
                        if response[0] != "ok" and response[0] != "keys":
                            return
                    except OSError:
                        node.preview.set_connected(False)
                        link.close()
                        # The local launcher pipe carries only a fresh loopback port.
                        # All inputs, hashes and recovery checks use the TCP stream.
                        if not rendezvous.poll(15):
                            return
                        try:
                            new_port = rendezvous.recv()
                        except EOFError:
                            return
                        if new_port is None:
                            return
                        new_sock = socket.create_connection((LOOPBACK, new_port), timeout=STEP_TIMEOUT)
                        link = Link(new_sock, link.generation + 1)
                        link.send("resume", PROTOCOL, room_id, node.pid, node.state["seq"], node.signature)
                        link.receive("accepted", PROTOCOL)
    except (ConnectionError, TimeoutError):
        return
    finally:
        link.close()
        rendezvous.close()


class Pair:
    """One request for one seat sample, then one authoritative step and one receipt."""

    def __init__(self, owner, link, rendezvous, network):
        self.owner = owner
        self.link = link
        self.rendezvous = rendezvous
        self.network = network
        self.room_id = uuid.uuid4().hex
        self.seq = 0
        self.demo = -1
        self.cancel_after_cut = False
        port, pid, signature = link.receive("join", PROTOCOL)
        self.ports = (owner.preview.server_port, port)
        self.pids = (owner.pid, pid)
        owner.confirm(signature)
        self.confirmed = signature
        owner.preview.network = network
        link.send("start", PROTOCOL, self.ports, owner.signature, self.room_id)
        link.receive("ready", 0)
        link.sock.settimeout(STEP_TIMEOUT)

    def reconnect(self, downtime):
        self.owner.preview.set_connected(False)
        self.cancel_after_cut = True
        generation = self.network.disconnect()
        self.link.close()
        time.sleep(downtime)
        self.network.recovering()
        with socket.create_server((LOOPBACK, 0)) as listener:
            listener.settimeout(STEP_TIMEOUT)
            self.rendezvous.send(listener.getsockname()[1])
            sock, _ = listener.accept()
        self.link = Link(sock, generation)
        room_id, pid, seq, signature = self.link.receive("resume", PROTOCOL)
        # The only possible gap is the one unacknowledged step. Replay the
        # cached transaction, never fast-forward an unknown world or new peer.
        valid = {self.seq: self.confirmed, self.owner.state["seq"]: self.owner.signature}
        if (room_id, pid) != (self.room_id, self.pids[1]) or valid.get(seq) != signature:
            raise RuntimeError(f"Cannot resume mismatched room at step {seq}")
        self.link.send("accepted", PROTOCOL)

    def exchange(self, kind, reply, *args):
        seq = self.seq + 1
        for attempt in range(10):
            if attempt:
                self.network.retry()
            try:
                if self.network.deliver(seq, kind):
                    self.link.send(kind, seq, *args)
                    values = self.link.receive(reply, seq)
                    if self.network.deliver(seq, reply):
                        return values
                # A simulated missing request or reply costs a retransmission
                # interval. The same numbered operation must be idempotent.
                time.sleep(RETRY_DELAY)
            except OSError:
                self.reconnect(0.75)
        raise ConnectionError(f"No confirmed {reply} for step {seq} after 10 attempts")

    def step(self):
        if self.network.take_cut():
            self.reconnect(2.0)
        code, mask = self.owner.preview.inputs.sample()
        demo_code, script = self.owner.demonstration()
        if code:
            self.demo = 0 if code == 86 else -1
            if code == 86:
                code = demo_code
        # Always retry an outstanding poll unchanged. Cancel on the next fresh poll.
        cancel = self.cancel_after_cut and self.owner.state["level"] in STAGE_ACTIONS
        self.cancel_after_cut = False
        if self.demo >= 0:
            mask = script[self.demo][0][0]
        elif cancel:
            mask = CANCEL
        (peer_mask,) = self.exchange("poll", "keys", code, self.demo, cancel)
        self.owner.apply(self.seq + 1, code, (mask, peer_mask), self.demo)
        (peer_signature,) = self.exchange("step", "ok", mask, self.owner.signature)
        self.owner.confirm(peer_signature)
        self.confirmed = peer_signature
        self.seq += 1  # Independent of game tick, which freezes on retry.
        if not self.owner.preview.connected:
            self.owner.preview.set_connected(True)
        self.network.confirmed()
        if self.demo >= 0:
            self.demo += 1
            if self.demo == len(script):
                self.demo = -1
        return self.owner.state


@contextmanager
def room(port=DEFAULT_PORT, level=3, *, profile="normal", seed=20261229):
    """Legacy lockstep, driven by the caller's clock."""
    with host_simulator(port, level) as owner, child(guest, port, level, 1) as (link, sender):
        pair = Pair(owner, link, sender, Network(profile, seed))
        try:
            with owner.preview.serving(pair.ports):
                yield pair
        finally:
            pair.link.close()


def host_simulator(port, level, count=2):
    if os.name == "nt" and (PROJECT / ".venv/Lib/site-packages/ziglang/zig.exe").exists():
        compiler = str(PROJECT / "tools/sim/win") + os.pathsep
        if not os.environ["PATH"].startswith(compiler):
            os.environ["PATH"] = compiler + os.environ["PATH"]
        (PROJECT / ".codex-runs").mkdir(exist_ok=True)
        for name in ("LOCAL", "GLOBAL"):
            os.environ[f"ZIG_{name}_CACHE_DIR"] = str(PROJECT / ".codex-runs" / f"zig-{name.lower()}")
    return simulator(port, 0, level, count)


@contextmanager
def child(target, port, level, seat, *extra):
    """Each child owns its native module, local HTTP port and TCP endpoint."""
    server, client = local_sockets()
    link = Link(server)
    ctx = multiprocessing.get_context("spawn")
    receiver, sender = ctx.Pipe(duplex=False)
    args = (client, port + seat if port else 0, level, receiver, *extra)
    process = ctx.Process(target=target, args=args, name=f"snap-jump-p{seat + 1}")
    try:
        process.start()
        client.close()
        receiver.close()
        yield link, sender
    finally:
        client.close()
        receiver.close()
        sender.close()
        link.close()
        if process.pid is not None:
            process.join(timeout=5)
            if process.is_alive():
                process.terminate()
                process.join()
            process.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=DEFAULT_PORT, help="first of consecutive loopback ports")
    parser.add_argument("--players", type=int, choices=(2, 6), default=2)
    parser.add_argument("--level", type=int, choices=(*range(1, 5), *STAGE_ACTIONS), default=3,
                        help="1-4 Grassland, 5-8 Cloud Post Office, 9-12 Crazy Mine (3-1 through 3-4)")
    parser.add_argument("--no-browser", action="store_true")
    parser.add_argument("--profile", choices=PROFILES, default="normal")
    parser.add_argument("--seed", type=int, default=20261229)
    parser.add_argument("--full-snapshots", action="store_true", help="use the original JSON snapshot bundles")
    parser.add_argument("--lockstep", action="store_true", help="use the original two-round-trip protocol")
    args = parser.parse_args()
    options = dict(profile=args.profile, seed=args.seed)
    if args.lockstep and args.players != 2:
        parser.error("--lockstep supports two players only")
    if args.lockstep:
        launch = room
    else:
        from duo_snapshot import snapshot_room as launch

        options.update(players=args.players, compact=not args.full_snapshots)
    if not 1024 <= args.port <= 65536 - args.players:
        parser.error(f"--port must be between 1024 and {65536 - args.players}")
    print(f"Starting {args.players} native simulators...", flush=True)
    try:
        with launch(args.port, args.level, **options) as pair:
            url = f"http://{LOOPBACK}:{args.port}/"
            print(f"{url}  ports={pair.ports}  PIDs={pair.pids}  Ctrl+C to stop", flush=True)
            if not args.no_browser:
                webbrowser.open(url)
            interval = 1 / pair.owner.state["tick_hz"]
            deadline = time.monotonic()
            while True:
                pair.step()
                if not args.lockstep:
                    continue
                deadline += interval
                now = time.monotonic()
                if now - deadline > 4 * interval:
                    deadline = now  # Avoid burst playback after Windows sleep or a debugger stop.
                time.sleep(max(0.0, deadline - now))
    except KeyboardInterrupt:
        return 0
    except (OSError, RuntimeError) as exc:
        print(f"Room stopped: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
