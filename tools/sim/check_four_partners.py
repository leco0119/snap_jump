#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Paired controls for the fourth review. Every run uses normal manual inputs."""
import tempfile
from pathlib import Path

from check import GROUND, HILL, JUMP, LEFT, RIGHT, SHOULDER, Run, PROJECT, GenericHostRuntime
from check_mine_routes import HEAD, RUN, Train, miss, route
from check_factory import advance


def landing(host, n, offer_hat):
    """Same second jumper, with an open bank or a partner at the edge."""
    t = Run(host, n, 1)
    for i in range(n):
        t.approach(i, 171)
        t.leap(i, GROUND)
        t.approach(i, 455-30*i)
        t.stop(i)
    assert t.s["crossed"] == (1 << n)-1 and not t.s["bells"]
    for i in range(n):
        t.approach(i, 470 if i == 0 else 485)
        t.keys(i, RIGHT | JUMP)
        t.tick(13)
        t.keys(i, RIGHT)
        t.until(lambda: t.s["bells"] & (1 << i), "personal bell", 60)
        assert t.s["bells"] == (2 << i)-1 and not t.s["retry"]
        if i == 1:
            assert t.actors[i]["floor"] == (SHOULDER if offer_hat else HILL)
            assert t.actors[i]["support"] == (0 if offer_hat else -1)
        t.stop(i)
        if not i and offer_hat:
            continue
        if i == 1 and offer_hat:
            # Walk off the front, leaving room for the next jumper.
            t.keys(i, RIGHT)
            t.tick(15)
            t.stop(i)
            t.tick(12)
            t.go(i)
            t.go(0)
        else:
            if t.actors[i]["floor"] == SHOULDER:
                for j in range(i):
                    t.go(j)
            t.go(i)
    t.finish(list(range(n))*3)


def delayed_net(host, n):
    """An early release in one group must not cancel simultaneous mail elsewhere."""
    host.action(10+n, True)
    host.action(87, True)
    mail = host.metadata()["mail"]
    groups = [(start-1, end) for start, end in zip(mail["start"], mail["end"]) if start]
    first, end = groups[-1]
    keys = [JUMP]*n
    keys[first+1] = 0
    advance(host, 12, *keys)
    for sender, _ in groups:
        keys[sender] = 0
    after = advance(host, 19, *keys)["mail"]
    assert after["pos"][len(groups)-1] == first+1
    assert all(after["pos"][j] == a+2 for j, (a, _) in enumerate(groups[:-1]))
    # Complete all other letters while the late partner gets ready.
    keys[first+1] = JUMP
    for step in (1, 2):
        for a, b in groups[:-1]:
            if a+step < b:
                keys[a+step] = 0
        s = advance(host, 19, *keys)
    expected = [7]*(len(groups)-1)+[first+1]
    assert s["mail"]["pos"][:len(groups)] == expected and s["phase"] == "playing"
    keys[first:end] = [JUMP]*(end-first)
    advance(host, 12, *keys)
    for seat in range(first, end):
        keys[seat] = 0
        s = advance(host, 19, *keys)
        assert s["mail"]["pos"][:len(groups)-1] == expected[:-1]
    assert advance(host, 12, *keys)["phase"] == "won"


def canopy(host, n):
    """The boost that just worked at the high rock causes a real canopy hit."""
    t = Train(host, n, HEAD, 3)
    wrong = t.replay(route(n, HEAD, 2)[:198])
    assert wrong["retry"] and wrong["mine"]["roof"] == 1 and wrong["mine"]["blame"] == 2
    retry = t.advance((0,)*n, wrong["retry"])
    assert not retry["mine"]["step"] and retry["mine"]["section"] == 3
    # A checkpoint waits for a fresh input, unlike an uninterrupted run.
    t.advance((LEFT,)+(0,)*(n-1))
    assert t.replay(route(n, HEAD, 3)[1:])["phase"] == "won"


def last_hook(host, n):
    """Delay the only available tail helper and rescue close to timeout."""
    t = Train(host, n, RUN, 3)
    stop = 144+48*(n+4)
    m = t.replay(miss(n, n+4, [n-1]))["mine"]
    assert m["hung"] == n and m["hold"] == 240
    idle = (0,)*n
    pull = idle[:-2]+(LEFT, 0)
    assert not t.advance(idle[:-1]+(JUMP,))["mine"]["resuming"]
    t.advance(idle, 220)
    # An earlier jump cannot auto-trigger once the helper finally arrives.
    m = t.advance(pull, 6)["mine"]
    assert not m["resuming"] and m["hold"] == 13
    saved = t.advance(pull[:-1]+(JUMP,))["mine"]
    assert saved["resuming"] and saved["source"][-1] == 1 << (n-2)
    t.advance(pull, 72)
    won = t.replay(route(n, RUN, 3)[stop:])
    assert won["phase"] == "won" and won["mine"]["used"]


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run with assertions enabled")
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for size in range(2, 7):
                landing(host, size, True)
                landing(host, size, False)
                delayed_net(host, size)
                canopy(host, size)
                last_hook(host, size)
                print(f"{size}P two landings, late net, reversed boost, late tail rescue OK")
        finally:
            host.close()
