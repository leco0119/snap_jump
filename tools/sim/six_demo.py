# SPDX-License-Identifier: Apache-2.0
"""Six-seat 1-3 replay. Every movement comes from the players' ordinary key masks."""

R, J = 2, 4
RJ = R | J
IDLE = (0, 0, 0, 0, 0, 0)
PAIRS = "4 号跳上 3 号，6 号跳上 5 号"
TOWER = "6 号从 5 号肩上跳到 4 号头顶"
FIRST_JUMP = "6 号起跳，左板还有四份重量，桥还在"
LAST_JUMP = "6 号再跳，左板只剩两份重量，桥断了"

# Duration in 60 Hz steps, controls for P1 through P6, caption.
MOVES = (
    (30, IDLE, "左板需要三份重量才能架桥"),
    (11, (R, R, 0, 0, 0, 0), "1、2 号走到岸边，给队友让位"),
    (29, IDLE, "1、2 号走到岸边，给队友让位"),
    (12, (0, 0, 0, J, 0, J), PAIRS),
    (10, (0, 0, 0, RJ, 0, RJ), PAIRS),
    (58, IDLE, PAIRS),
    (12, (0, 0, 0, 0, R, 0), "5 号驮着 6 号靠过来"),
    (30, IDLE, "5 号驮着 6 号靠过来"),
    (12, (0, 0, 0, 0, 0, J), TOWER),
    (10, (0, 0, 0, 0, 0, RJ), TOWER),
    (64, IDLE, TOWER),
    (12, (0, 0, R, 0, 0, 0), "3 号驮着两人踩上左板"),
    (55, IDLE, "整座人塔都算重量，左板共五人"),
    (12, (0, 0, 0, 0, 0, J), FIRST_JUMP),
    (36, IDLE, FIRST_JUMP),
    (39, IDLE, "6 号落回，左板又有五份重量"),
    (21, (R, R, 0, 0, 0, 0), "1、2 号一起走上桥"),
    (55, IDLE, "现在只靠三层人塔撑桥"),
    (12, (0, 0, 0, 0, 0, J), LAST_JUMP),
    (4, IDLE, LAST_JUMP),
    (48, IDLE, "1、2 号同时落水，六人一起重来"),
    (28, IDLE, "全队回到起点，轮到你们了"),
)
DEMO = [(masks, caption) for ticks, masks, caption in MOVES for _ in range(ticks)]

# One-based steps. Plate, falling and wet are membership bit sets, bit 0 = P1.
MARKS = {
    112: ("pairs", {"plate": 3, "bridge": 0}),
    192: ("carried", {"plate": 3, "bridge": 0}),
    234: ("tower", {"plate": 3, "bridge": 0}),
    280: ("opened", {"plate": 47, "bridge": 21}),
    346: ("unloaded", {"plate": 15, "bridge": 21}),
    394: ("reloaded", {"plate": 47, "bridge": 21}),
    508: ("crossing", {"plate": 44, "bridge": 21, "falling": 0}),
    509: ("broken", {"plate": 12, "bridge": 0, "falling": 3, "wet": 0}),
    525: ("water", {"phase": "retry", "wet": 3, "retry": 48}),
    573: ("team-reset", {"phase": "playing", "tick": 0, "plate": 0, "falling": 0, "wet": 0, "retry": 0}),
}


def check_route(trace):
    """Validate the host's full trajectory, including all transitions between MARKS."""
    if not all(frame in trace for frame in range(1, len(DEMO) + 1)):
        raise AssertionError("Incomplete six-player replay")

    def require(ok, what):
        if not ok:
            raise AssertionError(f"Six-player replay step {frame}: {what}")

    for frame, (masks, _) in enumerate(DEMO, 1):
        s = trace[frame]
        p = s["players"]
        require(s["level"] == 3 and s["count"] == len(p) == 6, "wrong room")
        require(tuple(actor["keys"] for actor in p) == masks, "unexpected seat input")
        require(not s["far"] and not s["unlocked"] and s["cleared"] == trace[1]["cleared"], "unexpected progress")
        require(s["bridge"] == (21 if s["plate"].bit_count() >= 3 else 0), "bridge threshold")
        require(s["falling"] == (3 if 509 <= frame < 573 else 0), "wrong fall or timing")
        require(s["wet"] == (3 if 525 <= frame < 573 else 0), "wrong water contact")
        require(s["retry"] == (573 - frame if 525 <= frame < 573 else 0), "wrong retry countdown")
        if frame in MARKS:
            name, expected = MARKS[frame]
            for key, value in expected.items():
                require(s[key] == value, f"{name}: expected {key}={value}, got {s[key]}")
        if 112 <= frame < 573:
            require(p[3]["support"] == 2, "P4 lost P3")
        if 112 <= frame < 193:
            require(p[5]["support"] == 4, "P6 lost P5")
        if 234 <= frame < 346 or 394 <= frame < 509:
            require(p[5]["support"] == 3 and p[2]["y"] - p[5]["y"] == 102, "broken three-person tower")
        if 346 <= frame < 394 or 509 <= frame < 525:
            require(p[5]["floor"] == 0 and not s["plate"] & 32, "airborne P6 counted on the plate")
        if 445 <= frame < 509:
            require(s["plate"] == 44 and all(a["floor"] == 5 for a in p[:2]), "tower did not support both runners")
        if 509 <= frame < 525:
            require(all(a["floor"] == 0 for a in p[:2]), "runner stayed on missing bridge")
        if frame >= 573:
            require(p == trace[1]["players"], "team did not return to spawn")

    for start, end, seats in ((150, 192, (4, 5)), (278, 345, (2, 3, 5))):
        dx = [trace[end]["players"][i]["x"] - trace[start]["players"][i]["x"] for i in seats]
        if min(dx) < 29 or max(dx) - min(dx) > 1:
            raise AssertionError(f"Passenger slipped between steps {start} and {end}: {dx}")
