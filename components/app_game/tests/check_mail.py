# SPDX-License-Identifier: Apache-2.0
"""Probe post office input edges using the native Host without a running room."""

from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/sim"))
from duo import host_simulator  # noqa: E402

LEFT, RIGHT, JUMP, PAUSE, CANCEL = 1, 2, 4, 3, 120
FIRST, LINE, MAIL, RETURN = 87, 88, 89, 90
OPEN, FLIGHT = 12, 18
GROUPS = {
    2: ([1, 0, 0], [2, 0, 0]),
    3: ([1, 0, 0], [3, 0, 0]),
    4: ([1, 3, 0], [2, 4, 0]),
    5: ([1, 4, 0], [3, 5, 0]),
    6: ([1, 3, 5], [2, 4, 6]),
}


def check(runtime, count):
    def action(code):
        runtime.action(code, True)

    def keys(*masks):
        for seat, mask in enumerate(masks):
            action(32 + 8 * seat + mask)

    def step(ticks=1):
        for _ in range(ticks):
            runtime.step(False, False, False)
        return runtime.metadata()["mail"]

    action(10 + count)
    action(FIRST)
    groups = step(0)
    starts, ends = GROUPS[count]
    assert groups["start"] == groups["pos"] == starts and groups["end"] == ends
    # Finish one group while the others wait. The last sender must stamp
    # even when the next group has a net open.
    keys(*([JUMP] * count))
    step(OPEN)
    for pad in range(1, ends[0] + 1):
        action(32 + 8 * (pad - 1))
        assert step()["flight"] == [FLIGHT, 0, 0]
        delivered = step(FLIGHT)
    assert delivered["pos"] == [7, *starts[1:]]
    assert runtime.metadata()["unlocked"] == (count <= 3)
    if count == 2:
        # C belongs to seat zero in 2-2, but is covered in 2-1.
        action(FIRST)
        keys(RIGHT | JUMP)
        step(46)
        keys(0)
        assert step(19)["pad"][0] == 0
        assert abs(runtime.metadata()["players"][0]["x"] - 203) <= 14
        keys(JUMP)
        assert not step()["armed"]

    action(LINE)
    line = step(0)
    crossing = count >= 4
    start = [1, 6 if crossing else 0, 0]
    assert line["end"] == [6, 1 if crossing else 0, 0] and line["pos"] == start
    assert line["spring"] == (0 if crossing else 1)
    if crossing:
        assert line["cross"] and not (line["high"] or line["high_net"] or line["soft"])
        assert line["dest"] == [2, 5, 0]
    keys(JUMP, JUMP)
    step(OPEN)
    keys(0)
    blocked = step()
    assert not blocked["launched"] and not any(blocked["flight"]) and blocked["net"][1] == OPEN
    if count == 2:
        # A nearby miss cannot become a valid landing by standing still.
        for ticks, expected in ((41, 0), (45, 3)):
            action(LINE)
            keys(RIGHT | JUMP)
            step(ticks)
            keys(0)
            step(49 - ticks)
            before = runtime.metadata()["players"][0]["x"]
            assert step(20)["pad"][0] == expected
            x = runtime.metadata()["players"][0]["x"]
            assert x == (203 if expected else before)
    else:
        # P3 can reach P1's hat, but only P2 can fly to B.
        action(LINE)
        if count in (4, 5):
            # P3 starts at E or between C and D. Walk back to C first.
            keys(0, 0, LEFT)
            step(46 if count == 4 else 11)
            keys(0, 0, 0)
            step(20)
        keys(JUMP, 0, LEFT | JUMP)
        step(40)
        keys(JUMP, 0, 0)
        step(25)
        assert runtime.metadata()["players"][2]["support"] == 0
        keys(0)
        assert not step()["launched"]

    def mount():
        action(LINE)
        keys(0, LEFT | JUMP)
        step(23)
        keys(0, 0)
        step(41)
        assert runtime.metadata()["players"][1]["support"] == 0

    mount()
    keys(JUMP)
    step(OPEN - 1)
    keys(0)
    assert not step()["launched"]
    keys(JUMP)
    step(OPEN)
    keys(0)
    action(CANCEL)
    assert not step()["launched"]
    # Steer away from the switch. Launch alone must not unlock the route.
    keys(JUMP)
    step(OPEN)
    keys(0)
    assert step()["launched"] == 2
    keys(0, LEFT)
    missed = step(82)
    assert not missed["seals"] and not missed["launched"]
    assert missed["spring"] == line["spring"] and missed["pos"] == start
    mount()
    keys(JUMP)
    step(OPEN)
    keys(0)
    assert step()["launched"] == 2
    rider = runtime.metadata()["players"][1]
    assert rider["support"] == -1 and rider["vy"] == -180
    assert not step(21)["seals"]
    hit = step()
    assert hit["seals"] == 1 and not hit["spring"] and hit["pos"] == start
    landed = step(65)
    assert not landed["launched"] and landed["pad"][1] == 2
    if count >= 3:
        # Unlike Express Mail, reaching C must leave A empty.
        keys(JUMP, JUMP, JUMP)
        step(OPEN)
        keys(0)
        step(FLIGHT + 1)
        keys(0, 0)
        arrival = step(FLIGHT + 1)
        assert arrival["pos"] == [3, start[1], 0]
        if crossing:
            assert not arrival["high"] and arrival["dest"] == [0, 5, 0]

    action(RETURN)
    outgoing = step(0)
    assert not outgoing["returning"] and outgoing["pos"] == [1, 0, 0]
    assert outgoing["end"] == [6 if i < count // 2 else 0 for i in range(3)]
    if count == 6:
        # Keep E and F held across the last outbound stamp. Repeated masks
        # and a subsequent stale key-up must leave the parcel at F.
        for letter in range(3):
            keys(*([JUMP] * count))
            step(OPEN)
            for seat in range(count):
                action(32 + 8 * seat)
                assert step()["flight"][letter] == FLIGHT
                action(32 + 8 * seat + JUMP)
                assert not step(FLIGHT - 1)["returning"]
                if letter == 2 and seat == 5:
                    keys(0)  # A releases on the exact tick that flips the route.
                    assert step(0)["release"] == 1
                mail = step()
        assert mail["returning"] and mail["pos"] == mail["start"] == mail["end"] == [0, 0, 0]
        assert not any(mail["net"]) and not any(mail["flight"]) and not mail["release"]
        assert mail["box"]["mode"] == 0 and mail["box"]["x"] == 425
        keys(0, JUMP, JUMP, JUMP, JUMP, JUMP)
        assert step(OPEN)["armed"] == 0
        assert all(p["floor"] == 1 for p in runtime.metadata()["players"])
        keys(*([0] * count))
        assert not any(step()["flight"])
        keys(0, 0, 0, 0, JUMP, JUMP)
        assert not step()["armed"]
        assert all(p["vy"] < 0 for p in runtime.metadata()["players"][4:])
        keys(*([0] * count))
        # Until the relief crew hits a knot, stale inputs cannot move
        # the empty hook, start the clock or count as a boarding jump.
        waiting = step(60)
        assert not waiting["reel"]["gear"] and not waiting["box"]["clock"]
        assert waiting["box"] == mail["box"]
        action(RETURN)
        assert step(0) == outgoing

    action(MAIL)
    initial = step(0)
    assert initial["pos"] == [1, 0, 0]
    assert initial["pad"] == list(range(1, count + 1))
    assert initial["start"] == [1, 3 if count <= 3 else 1, 1 if count == 6 else 0]
    assert initial["end"] == [4 if count <= 3 else 6, 6, 6 if count == 6 else 0]

    # An early release or a missing target never arms an automatic retry.
    keys(JUMP, JUMP)
    assert step(OPEN - 1)["net"][:2] == [OPEN - 1] * 2
    keys(0)
    assert not step()["flight"][0]
    keys(JUMP, 0)
    step(OPEN)
    keys(0)
    assert not step()["flight"][0]
    keys(0, JUMP)
    assert not step(OPEN)["flight"][0]

    # Simultaneous releases close the receiver before accepting departures.
    keys(JUMP, JUMP)
    step(OPEN)
    keys(0, 0)
    assert not step()["flight"][0]
    keys(JUMP, JUMP)
    step(OPEN)
    keys(0)
    action(CANCEL)
    assert not step()["flight"][0]
    keys(JUMP)
    step(OPEN)
    keys(RIGHT | JUMP)
    assert step()["armed"] == 2
    keys(0)
    assert not step()["flight"][0]

    # A neutral press still on the pad must not convert braking into a leap.
    action(MAIL)
    keys(RIGHT)
    step(3)
    keys(JUMP)
    assert step()["net"][0] == 0
    assert step(OPEN + 2)["net"][0] == OPEN

    # Cancel the receiver in mid-flight, pause and resume. The letter must
    # still reach B exactly once, without carrying an input through pause.
    action(MAIL)
    keys(JUMP, JUMP)
    step(OPEN)
    keys(0)
    assert step()["flight"][0] == FLIGHT
    action(CANCEL + 1)
    action(PAUSE)
    frozen = step(25)
    assert not frozen["armed"] and frozen["flight"][0] == FLIGHT
    action(PAUSE)
    assert step(FLIGHT - 1)["pos"][0] == 1
    swap = step()
    assert swap["pos"] == [2, 0, 0] and swap["swap"] == 1 and not swap["armed"]
    order = [i ^ 1 if (i ^ 1) < count else i for i in range(count)]
    assert swap["owners"] == [order[i % count] for i in range(6)]
    keys(*([JUMP] * count))
    assert not step()["armed"] and all(p["vy"] < 0 for p in runtime.metadata()["players"])
    keys(*([0] * count))
    assert step(60)["pos"] == [2, 0, 0]

    # Exchange one pair at a time. The first pair can already be in place
    # while the other couriers have yet to move.
    for pair in range(0, count - 1, 2):
        assert step(0)["swap"] == 1
        keys(*([0] * pair), JUMP)
        step(12)
        keys(*([0] * pair), RIGHT | JUMP, LEFT)
        step(23)
        keys(*([0] * count))
        settled = step(35)
        assert settled["pos"] == [2, 0, 0] and not settled["armed"]
    assert settled["swap"] == 2 and settled["pad"] == [p + 1 for p in order]

    if count >= 4:
        # B cannot pass to C on the same step that C vacates its slot.
        keys(JUMP, JUMP, JUMP, JUMP)
        step(OPEN)
        keys(0, JUMP)
        assert step(FLIGHT + 1)["pos"] == [3, 1, 0]
        keys(JUMP, JUMP)
        step(OPEN)
        keys(JUMP, 0)
        assert step(FLIGHT + 1)["pos"] == [3, 2, 0]
        keys(0, 0, JUMP, 0)
        assert step()["flight"] == [FLIGHT, 0, 0]
        keys(JUMP, 0, JUMP, JUMP)
        step(OPEN)
        keys(0, 0)
        assert step()["flight"][1] == FLIGHT

    # A running jump remains a jump even when held through the landing.
    action(MAIL)
    keys(RIGHT | JUMP)
    step(46)
    keys(JUMP)
    assert not step(25)["armed"]
    action(MAIL)
    assert step(0) == initial
    print(f"PASS Post Office {count}P groups, springs, exchange, parcel, cancellation, pause and restart")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("Run without -O so model assertions are enabled")
    with host_simulator(0, 1) as host:
        for size in range(2, 7):
            check(host.runtime, size)
