# SPDX-License-Identifier: Apache-2.0
"""Seat inputs for the oversized parcel after the last outbound stamp."""

LEFT, RIGHT, JUMP = 1, 2, 4
# One-based hat numbers, carrier first. Odd teams share the final rider.
TEAMS = {
    2: ((2, 1),),
    3: ((3, 2), (1, 2)),
    4: ((2, 1), (4, 3)),
    5: ((1, 5), (4, 3), (2, 3)),
    6: ((6, 5), (4, 3), (2, 1)),
}


def return_script(count):
    teams = TEAMS[count]
    rows = []

    def hold(ticks, caption, masks=None):
        masks = masks or {}
        keys = tuple(masks.get(i + 1, 0) for i in range(count))
        rows.extend([(keys, caption)] * ticks)

    def mount(top, ticks, caption):
        hold(ticks, caption, {top: LEFT | JUMP})
        hold(65 - ticks, caption)

    hold(35, "大包裹到 F 了！松开跳键，准备搭肩往左送")
    first, rider = teams[0]
    hold(23, "向右跳上搭档的帽子", {top: RIGHT | JUMP for _, top in teams})
    hold(45, f"{rider} 号站上 {first} 号，托起大包裹")

    if count in (2, 6):
        # Miss on purpose. The returning carrier stops against the rider's
        # body so the recovery jump starts a body width from the hat.
        hold(7, f"{rider} 号原地起跳", {rider: JUMP})
        hold(19, f"{first} 号跑早了！", {rider: JUMP, first: LEFT})
        hold(57, "没接住，包裹掉在原地")
        hold(28, f"{first} 号回来接人", {first: RIGHT})
        hold(10, "靠近掉落的包裹")
        mount(rider, 17, f"{rider} 号重新搭肩，捡回包裹")

    # The right wall gives all rosters the same starting line.
    hold(30, "先往右退，留足起跳距离", {first: RIGHT})
    hold(16, "对准横杆，准备一起向左")
    if count == 2:
        hold(39, "2 号驮着搭档靠近横杆", {first: LEFT})
        hold(16, "停稳，准备越杆")

    for leg, (base, top) in enumerate(teams):
        if leg and teams[leg - 1][1] == top:
            mount(top, 10, f"{top} 号向左换肩，搭到 {base} 号头上")
        final = leg == len(teams) - 1
        # The last B-to-A jump is only one pad wide.
        short = leg == 2
        run = 23 if short else 44 if final else 32 if leg else 43
        hold(run, f"{top} 号向左跳过横杆，{base} 号从下面跟上", {top: LEFT | JUMP, base: LEFT})
        hold(56 - run, f"{base} 号接住搭档", {} if short else {base: LEFT})
        if final:
            hold(58, f"{base} 号把大包裹送到 A", {base: LEFT})
        else:
            hold(34, f"靠近 {teams[leg + 1][0]} 号，交接大包裹")

    hold(30, "大包裹送达！")
    return tuple(rows)
