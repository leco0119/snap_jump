# SPDX-License-Identifier: Apache-2.0
"""One continuous 1-3 demonstration. The snapshot owner replays both seats."""

RIGHT, LEFT, JUMP = 2, 1, 4
# Duration in simulation steps, P1 input, P2 input, caption.
MOVES = (
    (35, 0, 0, "先让 2 号跳上 1 号的帽子"),
    (12, 0, JUMP, "2 号起跳"),
    (10, 0, JUMP | RIGHT, "2 号向右落到帽子上"),
    (64, 0, 0, "搭肩后松开方向键"),
    (37, RIGHT, 0, "1 号驮着 2 号走上左板"),
    (65, 0, 0, "两人叠在一起，左板计两份重量"),
    (12, 0, JUMP, "2 号起跳，左板只剩一份重量"),
    (37, 0, 0, "1 号仍在守板，桥还在"),
    (52, 0, 0, "2 号落回，左板恢复两份重量"),
    (20, 0, LEFT, "2 号向左走下肩膀"),
    (12, 0, 0, "准备换人守板"),
    (25, 0, RIGHT, "2 号走回左板"),
    (30, 0, 0, "2 号留在板上，1 号上桥"),
    (30, RIGHT, 0, "1 号走到桥中央"),
    (57, 0, 0, "只剩 2 号撑着桥"),
    (1, 0, JUMP, "2 号起跳，桥断了"),
    (19, 0, 0, "左板失去重量，1 号失足"),
    (46, 0, 0, "1 号落水，全队重来"),
    (38, 0, 0, "两人回到起点，轮到你们了"),
)
DEMO = [(a, b, title) for ticks, a, b, title in MOVES for _ in range(ticks)]
