# SPDX-License-Identifier: Apache-2.0
"""Aggregate guest counters and a rolling owner-process workload sample for the preview."""

from collections import deque
import threading
import time


class RoomStats:
    def __init__(self, peers):
        self.peers = peers
        self.samples = deque(maxlen=91)
        self.lock = threading.Lock()

    def configure(self, data):
        if "cut" in data:
            return self.peers[-1].network.configure(data)
        if not all(peer.network.configure(data) for peer in self.peers):
            return False
        with self.lock:
            self.samples.clear()
        return True

    def sample(self):
        # Time in this process includes its HTTP workers and native renderer,
        # but excludes the browser, child processes and wall-clock waits.
        sample = (time.perf_counter(), time.process_time(), sum(p.tx_bytes for p in self.peers))
        with self.lock:
            self.samples.append(sample)

    def snapshot(self):
        peers = [dict(seat=p.seat, **p.network.snapshot()) for p in self.peers]
        data = dict(peers[0], peers=peers)
        for key in ("sent", "dropped", "snapshots", "retries", "smooth", "generation", "reconnects"):
            data[key] = sum(p[key] for p in peers)
        data["ack_seq"] = min(p["ack_seq"] for p in peers)
        data["status"] = next((p["status"] for p in peers if p["status"] != "online"), "online")
        data.update(cpu_pct=0, tx_kib=0)
        with self.lock:
            if self.samples:
                # Absolute counters allow a browser benchmark to measure its own window.
                data["wall_s"], data["cpu_s"], data["tx_bytes"] = self.samples[-1]
            if len(self.samples) > 1 and data["status"] == "online":
                t0, cpu0, sent0 = self.samples[0]
                t1, cpu1, sent1 = self.samples[-1]
                elapsed = max(0.001, t1 - t0)
                data["cpu_pct"] = round((cpu1 - cpu0) * 100 / elapsed, 1)
                data["tx_kib"] = round((sent1 - sent0) / 1024 / elapsed, 1)
            elif data["status"] != "online":
                data["hz"] = 0
        return data

    def reset(self):
        with self.lock:
            self.samples.clear()
