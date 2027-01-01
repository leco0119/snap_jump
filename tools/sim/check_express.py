#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Fork the ordinary 2-3 route using only live Host input, including both rescue outcomes."""

import tempfile
from contextlib import closing
from pathlib import Path

from duo import PROJECT, GenericHostRuntime
from mail_demo import JUMP, LEFT, RIGHT, frames

BOUNCE, PAUSE, CANCEL = 168, 3, 120


def verify(host, n):
    def action(code):
        host.action(code, True)

    def step(masks, ticks=1):
        for seat, mask in enumerate(masks):
            action(32 + 8 * seat + mask)
        for _ in range(ticks):
            host.step(False, False, False)
        return host.metadata()["mail"]

    def idle(ticks):
        return step([0] * n, ticks)

    action(10 + n)
    action(89)
    route = frames(n)
    waiting = set(range(3, 3 + n) if n <= 3 else range(7 - n, 7))
    fork = resume = None
    for tick, masks in enumerate(route, 1):
        m = step(masks)
        assert not m["bounce"] and not m["rescuer"]
        if not fork and m["express"] and not any(m["flight"]) and set(m["pad"]) == waiting:
            fork = tick
        if m["round"] == 2 and m["swap"] == 2:
            settled, resume = m, tick
            break
    assert fork and resume and settled["round"] == 2
    for masks in route[resume:]:
        step(masks)
    assert host.metadata()["phase"] == "won"

    def approach():
        action(89)
        for masks in route[:fork]:
            step(masks)
        for seat in range(n):
            action(CANCEL + seat)
        return idle(30)

    entry = approach()
    c, d = entry["owners"][2:4]
    charge = [0 if seat == d else JUMP for seat in range(n)]
    outgoing = [0 if pad in (1, 3, 5) else charge[i] for i, pad in enumerate(entry["pad"])]
    assert entry["express"] and entry["pad"][c] == 3 and entry["pad"][d] == 4

    # An incomplete charge, a cancellation after key-up, and a direction edge
    # must all leave C alone, even if the D operator never opens a net.
    step(charge, 11)
    assert not idle(1)["bounce"]
    step(charge, 12)
    action(32 + 8 * c)
    action(CANCEL + c)
    assert not idle(1)["bounce"]
    step(charge, 12)
    step([RIGHT | JUMP if i == c else 0 for i in range(n)])
    assert not idle(60)["bounce"]

    def launch():
        current = step(charge, 15)
        start = step(outgoing)
        assert start["bounce"] == BOUNCE and start["pos"] == current["pos"]
        assert not start["armed"] & ((1 << c) | (1 << d))
        return start

    approach()
    launch()
    flying = idle(27)
    action(PAUSE)
    assert idle(30)["bounce"] == flying["bounce"]
    action(PAUSE)
    assert idle(BOUNCE - 28)["bounce"] == 1
    missed = idle(1)
    assert not missed["bounce"] and not missed["rescuer"] and missed["express"]
    assert missed["pos"] == ([3, 0, 0] if n <= 3 else [6, 3, 2 if n == 6 else 0])
    assert missed["owners"] == entry["owners"] and missed["round"] == 1
    if n >= 4:
        # The E operator physically passes through the envelope on the way down.
        launch()
        step([LEFT | JUMP if p == 5 else 0 for p in entry["pad"]], 37)
        stranger = host.metadata()["players"][entry["owners"][4]]
        assert abs(stranger["x"] - 240) < 30 and stranger["floor"] == 0
        assert not idle(BOUNCE)["rescuer"]

        # Rescue before the other envelopes arrive. No hat changes until the
        # whole round is ready, even though the rescued letter is parked on D.
        approach()
        step(charge, 15)
        held = charge.copy()
        held[c] = 0
        assert step(held, 25)["bounce"]
        held[c] = RIGHT | JUMP
        step(held, 6)
        held[c] = 0
        parked = step(held, 30)
        assert parked["round"] == 1 and parked["owners"] == entry["owners"]
        assert parked["rescuer"] == c + 1 and parked["pos"][1] == 4
        assert step(outgoing, 18)["round"] == 1
        assert idle(1)["owners"][3] == c

    for divers, winner, delay in [((c,), c, 24), ((d,), d, 96), ((c, d), d, 24)]:
        approach()
        launch()
        assert idle(delay)["bounce"] == BOUNCE - delay
        # A short diagonal jump, then reverse and land on the original spot.
        step([0 if i not in divers else JUMP | (RIGHT if i == c else LEFT) for i in range(n)], 6)
        claimed = idle(26)
        assert claimed["rescuer"] == winner + 1 and not claimed["bounce"]
        assert claimed["pos"] == settled["pos"] and claimed["round"] == 2
        assert claimed["owners"][3] == winner and not any(claimed["flight"])
        step([0 if i not in divers else LEFT if i == c else RIGHT for i in range(n)], 6)
        m = idle(28)
        replaced = settled["owners"][3]
        order = list(range(n))
        order[winner], order[replaced] = order[replaced], order[winner]
        targets = [settled["pad"][i] for i in order]
        assert m["owners"] == [order[i] for i in settled["owners"]]

        # Cross adjacent neighbours one pair at a time. In six-player play,
        # the original E runner must reach B when the C courier takes D.
        line = sorted(range(n), key=entry["pad"].__getitem__)
        for index, wanted in enumerate(sorted(range(n), key=targets.__getitem__)):
            while line[index] != wanted:
                at = line.index(wanted)
                a, b = line[at - 1:at + 1]
                keys = [0] * n
                keys[b] = JUMP
                step(keys, 12)
                keys[a], keys[b] = RIGHT, JUMP | LEFT
                step(keys, 23)
                m = idle(29)
                line[at - 1:at + 1] = [b, a]
        assert m["swap"] == 2 and m["pad"] == targets, (n, divers, m, targets)

        # Resume the unchanged route, swapping controller identities only.
        for masks in route[resume:]:
            final = step([masks[i] for i in order])
        assert final["rescuer"] == winner + 1 and final["round"] == 3
        assert final["pos"] == ([7, 7, 7] if n == 6 else [7, 7, 0])
        assert host.metadata()["phase"] == "won"
        action(89)
        fresh = idle(1)
        assert not fresh["bounce"] and not fresh["rescuer"]
    print(f"PASS 2-3 {n}P direct, cancel, pause, miss, C, D, simultaneous catch, reassignment and finish")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O so input checks are enabled")
    with tempfile.TemporaryDirectory() as tmp, closing(GenericHostRuntime(PROJECT, Path(tmp))) as runtime:
        for count in range(2, 7):
            verify(runtime, count)
