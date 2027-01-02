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


def return_script(count, start):
    """Plan key edges against the same round-trip clock as the physical rail."""
    teams = TEAMS[count]
    rows = []

    def hold(ticks, caption, masks=None):
        assert ticks >= 0, (count, caption, ticks)
        masks = masks or {}
        keys = tuple(masks.get(i + 1, 0) for i in range(count))
        rows.extend([(keys, caption)] * ticks)

    def until(tick, caption, masks=None):
        hold(tick - start - len(rows), caption, masks)

    def board(leg, period, lead):
        base, top = teams[leg]
        # Step zero of each trip is the right bumper leaving for the left.
        departure = ((start + len(rows) + lead + period - 1) // period) * period
        until(departure-lead, f"{base} 号把搭档托在轨道下，等吊钩靠近")
        hold(8, f"{top} 号跳起挂住包裹", {top: JUMP})
        hold(24, "松开跳键，先商量在哪里接人")
        return departure

    def catch(leg, direction, ticks):
        base, top = teams[leg]
        side = "向左追" if direction == LEFT else "向右迎"
        caption = f"{top} 号再点跳脱钩，{base} 号{side}"
        hold(4, caption, {top: JUMP, base: direction})
        hold(ticks-4, caption, {base: direction})
        hold(36, f"{base} 号在影子里收脚，等搭档坐稳")

    hold(35, "大包裹到 F 了！松开跳键，准备搭肩往左送")
    hold(23, "向右跳上搭档的帽子", {top: RIGHT | JUMP for _, top in teams})
    hold(45, "上层带包，后面的人先给落点让出空间")

    if count == 2:
        launch = board(0, 188, 37)
        until(launch+9, "1 号松开跳键，让吊钩继续走")
        until(launch+80, "2 号走到杆左的 C 垫附近", {2: LEFT})
        until(launch+154, "2 号站稳等影子，顶牌变绿时吊钩会停住")
        hold(4, "1 号再点跳，落回 2 号肩上", {1: JUMP})
        hold(36, "等红白杆打勾，再往左走")
    else:
        first, rider = teams[0]
        launch = board(0, 114, 36)
        until(launch+10, "看下面的队友，准备去程追接")
        until(launch+21, f"{first} 号起跑", {first: LEFT})
        catch(0, LEFT, 22)

        base, top = teams[1]
        if top == rider:
            hold(14, "包裹换肩，上层向左跳到新底座", {top: LEFT | JUMP})
            hold(53, "新底座接稳")
        launch = board(1, 134, 23)
        until(launch+12, "下一棒先让吊钩通过")
        hold(50 if count >= 5 else 49, f"{base} 号跑到吊钩左边", {base: LEFT})
        until(launch+79, "回程迎接，准备反向跑")
        catch(1, RIGHT, 9 if count >= 5 else 10)

        if count >= 5:
            # The handoff is proximity-based. Let a late stack close the gap.
            hold(9, "靠近最后一组交货", {base: LEFT})
            hold(12, "最后一棒接货")
            if count == 5:
                hold(14, "3 号换到 2 号肩上", {top: LEFT | JUMP})
                hold(56, "末棒先站稳")
            launch = board(2, 112, 8)
            until(launch+29, "最后一段很短，准备向左追")
            catch(2, LEFT, 21)

    hold(73, "锁扣合上，把包裹送到 A", {teams[-1][0]: LEFT})
    hold(30, "大包裹送达！")
    return tuple(rows)
