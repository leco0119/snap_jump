# SPDX-License-Identifier: Apache-2.0
"""Real controller input. Check both sides of the pole and an unhurried catch."""
import os
import tempfile
from pathlib import Path

from check_factory import GenericHostRuntime, PROJECT, JUMP, LEFT, RIGHT, advance
from duo_codec import Codec
import mail_demo
import reel_demo


def check(h, n, gear, pad=None):
    h.action(90, True)
    h.action(10+n, True)
    h.action(163, True)
    codec = Codec(h)
    rows = mail_demo.script(n, 8) if n == 2 else reel_demo.script(n, gear)
    for keys, _ in rows:
        s = advance(h, 1, *keys)
        b = s["mail"].get("box", {})
        if b.get("mode") == 5:
            break
    assert b["mode"] == 5 and b["x"] >= b["bar"]
    top, base = b["top"], b["base"]

    def move(ticks, rider=0, runner=0):
        keys = [0]*n
        keys[top], keys[base] = rider, runner
        s = advance(h, ticks, *keys)
        return s["mail"]["box"]

    def shot(name):
        if folder := os.environ.get("CREW_SHOTS"):
            dest = Path(folder)
            dest.mkdir(exist_ok=True, parents=True)
            (dest / f"{n}p-{gear}-{pad or 'relay'}-{name}.png").write_bytes(h.frame())

    move(1)
    b = move(1, JUMP)
    assert b["mode"] == 5 and not b["drops"], b
    shot("red")
    # No dependence on the hook phase. Park between the pole and the other crew.
    target = {"B": 129, "C": 203}.get(pad, b["bar"] - 18)
    for _ in range(120):
        if h.metadata()["players"][base]["x"] <= target + 6:
            break
        b = move(1, runner=LEFT)
    b = move(250)
    assert abs(h.metadata()["players"][base]["x"] - target) <= 5
    assert b["aligned"] and b["mode"] == 5 and b["landing"] < b["bar"], (n, b)
    saved = codec.pack_bytes()
    shot("ready")
    assert move(600) == b
    assert not move(12, runner=RIGHT)["aligned"]
    codec.load(saved)
    assert move(1) == b
    assert move(1, JUMP)["mode"] == 2
    shot("fall")
    b = move(40)
    assert (b["gate"] or b["leg"] == 1) and not b["drops"], (b, h.metadata()["players"])
    shot("gate")
    if n == 2:
        assert move(90, runner=LEFT)["mode"] == 4
    print(f"PASS {n}P {pad or gear}: red guard, wait, reposition, restore, land and brake")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            host.action(163, True)
            for pad in ("B", "C"):
                check(host, 2, 0, pad)
            for n in range(3, 7):
                for gear in (1, 2):
                    check(host, n, gear)
        finally:
            host.close()
