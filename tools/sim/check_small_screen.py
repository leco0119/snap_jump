#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Collect native 480x480 frames from one non-practice campaign for visual review.

Use --pads to outline the active touch controls on chapter sheets only. The individual
PNGs remain unmodified. The guide checks space, not physical display legibility.
"""

import argparse
import json
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

from check_campaign import FACTORY, NEXT, PROJECT, GenericHostRuntime, drive


def cues(s):
    """Return meaningful moments. Sample the first occurrence of each."""
    level, count = s["level"], s["count"]
    all_seats = (1 << count) - 1
    m = s.get("meadow") or s.get("mail") or s.get("mine") or s.get("factory")
    if level == 1:
        return {"brook": s["crossed"], "bell": s["bells"], "gate": s["unlocked"]}
    if level == 2:
        return {
            "shoulder": s["bases"] and s["plate"],
            "steps": s["unlocked"],
            "bells": m["phase"] == 1,
            "together": m["phase"] == 2,
        }
    if level == 3:
        return {
            "bridge": s["far"] and s["bridge"],
            "cable": s["unlocked"],
            "bells": m["stage"] == 1 and m["phase"] == 2,
            "boat": m["stage"] == 2 and m["phase"] == 2,
        }
    if level == 4:
        return {
            "bridge": s["deck"],
            "basket": m["stage"] == 1 and m["phase"] == 1,
            "lift": m["stage"] == 1 and m["phase"] == 3,
            "wind": m.get("carrier"),
        }
    if level == 5:
        return {"net": max(m["net"]) == m["net_ticks"], "flight": any(m["flight"]), "delivery": 7 in m["pos"]}
    if level == 6:
        return {
            "spring": m["launched"],
            "seal": m["seals"],
            "flight": any(m["flight"]),
            "handoff": m["seals"] and not m["launched"],
        }
    if level == 7:
        return {"mail": any(m["flight"]), "swap": m["round"] == 1, "second": m["round"] == 2, "last": m["round"] == 3}
    if level == 8:
        box = m.get("box", {})
        return {
            "out": any(m["flight"]),
            "return": box.get("mode") == 1,
            "bar": box.get("mode") == 6,
            "catch": box.get("mode") == 2,
        }
    if level <= 12:
        section = m["section"]
        center = m["due"] == 0
        transition = "hoist" if level in (11, 12) else "lamp"
        transfer = level == 12 and m["transfer"]
        return {
            "first": section == 1 and center,
            "choice": transfer and section == 1 and not m["linked"],
            "pull": transfer and section == 1 and not m["linked"] and 6 in m["press"],
            "return": transfer and section == 1 and any(m["linked"] & (1<<pos) and m["press"][seat] == 6
                                                         for pos, seat in enumerate(m["order"])),
            transition: section == 2 and m["step"] == 36,
            "middle": section == 2 and center and m["beat"] == min(6, m["total"]),
            "new-pairs": transfer and section == 2 and not m["linked"],
            "last": section == 3 and center and m["beat"] == min(3, m["total"]),
            "ramp": level == 12 and section == 3 and center and m["beat"] == 8,
        }
    if level == 13:
        return {
            "slope": m["box"] >= 430,
            "slot": m["box"] == m["slot"],
            "split": m["phase"] == 1,
            "haul": m["haul"] >= 35,
        }
    stage, done, held = m["stage"], m["done"], m["held"]
    if level == 14:
        return {
            "dispatch": stage == 0 and held.bit_count() >= count // 2,
            "belt": stage == 1 and m["x"] > 650 and 235 <= m["x"] - s["camera"] <= 245,
            "catch": stage == 1 and done and held,
            "swap": stage == 4,
            "back": m["direction"] < 0 and stage == 1 and done and held,
        }
    if level == 15:
        return {
            "landing": stage == 0 and done.bit_count() == count - 1,
            "shaft": stage == 1 and done.bit_count() == count - 1,
            "together": stage == 3 and done == all_seats,
            "middle": stage == 4 and m["middle"],
            "transfer": stage == 5 and done == all_seats,
            "roof": stage == 8 and done,
        }
    return {
        "slot": stage == 1 and done == all_seats,
        "guard": stage == 2 and held,
        "lift": stage == 3 and m["travel"] > 60,
        "return": stage == 4,
        "pickup": stage == 5 and done,
        "roof": stage == 6 and done,
    }


class Observer:
    """Observe normal gameplay. Optionally use the native Next button after each win."""

    def __init__(self, host, level, folder, console):
        self.host = host
        self.step = host.step
        self.console = console
        self.level = level
        self.label = f"{1 + (level - 1) // 4}-{1 + (level - 1) % 4}"
        self.folder = folder
        self.samples = {}

    def action(self, code, pressed):
        if self.console and pressed and code in (FACTORY, NEXT) and "won" in self.samples:
            assert self.host.metadata()["ui"]["page"] == 7
            self.host.pointer(0, 340, 424, True)
            self.host.pointer(0, 340, 424, False)
            assert self.host.metadata()["ui"]["page"] == 0
            return
        self.host.action(code, pressed)

    def metadata(self):
        s = self.host.metadata()
        if s["level"] != self.level or "won" in self.samples:
            return s
        if not s["tick"]:
            point = "start"
        elif s["phase"] == "won":
            point = "won"
        else:
            point = next((name for name, show in cues(s).items() if show and name not in self.samples), None)
        if point and point not in self.samples:
            filename = f"{self.label}-{point}.png"
            (self.folder / filename).write_bytes(self.host.frame())
            self.samples[point] = {"file": filename, "state": s}
        return s


def outline_pads(draw, x, y, side, level):
    # Centres and sizes mirror the .controls CSS in tools/sim/play.html.
    pads = [(52 / 480, 50 / 480, 98 / 480), (428 / 480, 50 / 480, 98 / 480)]
    if level != 9:
        pads.extend(((0.13, 0.895, 0.19), (0.87, 0.895, 0.19)))
    for cx, cy, diameter in pads:
        px, py, r = x + cx * side, y + cy * side, diameter * side / 2
        draw.ellipse((px - r, py - r, px + r, py + r), outline="#FF4282", width=max(1, side // 240))


def chapter_sheet(folder, rows, chapter, side, pads):
    columns = max(len(row) for row in rows)
    pitch = side + 8
    sheet = Image.new("RGB", (columns * pitch, len(rows) * (pitch + 16)), "#15233B")
    draw = ImageDraw.Draw(sheet)
    for line, row in enumerate(rows):
        for col, sample in enumerate(row.values()):
            x, y = col * pitch + 4, line * (pitch + 16) + 20
            source = folder / sample["file"]
            with Image.open(source) as image:
                assert image.size == (480, 480)
                sheet.paste(image.resize((side, side), Image.Resampling.LANCZOS), (x, y))
            if pads and sample["state"]["phase"] == "playing":
                outline_pads(draw, x, y, side, sample["state"]["level"])
            draw.text((x, y - 16), f"{source.stem}   #{sample['state']['tick']}", fill="white")
    sheet.save(folder / f"chapter-{chapter}.png")


def review(host, players, output, pads, side, console=False):
    output.mkdir(parents=True, exist_ok=True)
    if console:
        host.action(163, True)
    host.action(10 + players, True)
    rooms, rows = {}, []
    for level in range(1, 17):
        observer = Observer(host, level, output, console)
        route, _, digest = drive(observer, players, level)
        frames = observer.samples
        assert "start" in frames and "won" in frames and len(frames) >= 3, observer.label
        rooms[observer.label] = dict(steps=len(route), state_hash=digest, frames=frames)
        rows.append(frames)
        print(f"{players}P {observer.label} {len(route)} steps: {', '.join(frames)}", flush=True)
        if level % 4 == 0:
            chapter_sheet(output, rows, level // 4, side, pads)
            rows.clear()
    assert "bells" in rooms["1-3"]["frames"] and "together" in rooms["4-3"]["frames"]
    assert "slot" in rooms["4-4"]["frames"] and host.metadata()["cleared"] == 0xFFFF
    assert {"choice", "pull", "return", "new-pairs", "ramp"} <= rooms["3-4"]["frames"].keys()
    report = dict(players=players, pad_outlines=pads, console=console, rooms=rooms)
    (output / "index.json").write_text(json.dumps(report, indent=2), encoding="utf-8")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O to enable campaign checks")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--players", type=int, choices=range(2, 7), default=6)
    parser.add_argument("--output", type=Path, help="Defaults to .codex-runs/small-screen/<players>p")
    parser.add_argument("--pads", action="store_true", help="Outline corner controls on review sheets")
    parser.add_argument("--console", action="store_true", help="Render native controls and tap Next after wins")
    parser.add_argument("--thumb", type=int, choices=(120, 160, 200, 240, 320, 480), default=200)
    args = parser.parse_args()
    folder = args.output or PROJECT / ".codex-runs" / "small-screen" / f"{args.players}p"
    with tempfile.TemporaryDirectory() as tmp:
        runtime = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            review(runtime, args.players, folder, args.pads, args.thumb, args.console)
        finally:
            runtime.close()
