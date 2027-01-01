# SPDX-License-Identifier: Apache-2.0
"""Cue sheets for the rope crews. Every row is an ordinary set of keys."""

from mail_demo import JUMP, LEFT, RIGHT
from parcel_demo import TEAMS


def script(count, gear=2):
    from mail_demo import script as outward
    rows = list(outward(count, 8, outbound=True))
    teams = TEAMS[count]

    def cue(t, seat, keys, duration, title):
        # Times are one-based ticks. Another crew can work on the same beat.
        for index in range(t-1, t-1+duration):
            while len(rows) <= index:
                rows.append(((0,)*count, title))
            inputs, _ = rows[index]
            masks = list(inputs)
            masks[seat-1] = keys
            rows[index] = tuple(masks), title

    first, top = teams[0]
    middle, rider = teams[1]
    last, helper = teams[-1]
    short = gear == 1
    turn = len(rows)-13
    if count == 6:
        cue(411, helper, RIGHT | JUMP, 23, "末棒先搭肩，准备第一根绳")
    if count >= 4:
        cue(562 if count==6 else turn+7, rider, RIGHT | JUMP, 23, "下一棒先在 D 搭肩")
    press = turn+(52 if count==6 else 85)
    cue(474 if count==6 else press-21, last, RIGHT if short else LEFT, 6, "短绳早回" if short else "长绳送远")
    # Line up as soon as the last envelope clears B, but send the hook
    # when its passenger is ready. Otherwise it makes a whole empty run.
    cue(press, last if count%2 else helper, JUMP, 10, "首棒已上肩，跳起扣绳送空钩")
    cue(press+(106 if count>=5 else 54), last, LEFT if short else RIGHT, 6, "交出绞盘，给下一棒留空位")
    cue(turn+1, top, 0, 6, "盖戳后松开旧网")
    cue(turn+7, top, RIGHT | JUMP, 23, "首棒取件")
    start = press+(10 if short else 28)
    cue(start, top, JUMP, 8, "空钩到了，跳上去")
    departure = start+36
    if short:
        cue(departure, first, LEFT, 34, "跑到影子左边，等钩子回头")
        cue(departure+37, top, JUMP, 3, "近处折返，向右迎接")
        cue(departure+37, first, RIGHT, 10, "近处折返，向右迎接")
        cue(departure+70, first, LEFT, 6, "再走几步交包")
    else:
        cue(departure+7, middle, LEFT, 10, "下一组往左让开落点")
        cue(departure+9, first, LEFT, 42, "看好远端的影子，向左追接")
        cue(departure+29, top, JUMP, 3, "下一组让开了，脱钩")
    # After the first handover the former carrier takes the E winch.
    cue(departure+86, first, RIGHT, 14 if short else 13, "交完包，去 E 控绳")
    if count==3:
        cue(departure+82, top, LEFT | JUMP, 16, "上层换到新搭档肩上")
    if not short:
        cue(departure+(147 if count==3 else 90), middle, RIGHT, 10, "往右回到 D，迎接空钩")
    press = departure+(170 if count==3 else 112)
    cue(press, first if count==3 else top, JUMP, 10, "上一组扣住第二根绳")
    depart = press+(56 if short else 74)
    cue(depart-23, rider, JUMP, 8, "第二棒跳起挂钩")
    if count<=4:
        if short:
            cue(depart, middle, LEFT, 42, "提前迎接")
            cue(depart+47, rider, JUMP, 3, "回程松手")
            cue(depart+47, middle, RIGHT, 10, "向右迎接")
        else:
            cue(depart+14, middle, LEFT, 40, "追到左侧")
            cue(depart+31, rider, JUMP, 3, "过杆放手")
        cue(depart+80, middle, LEFT, 72, "收稳再送到 A")
        return tuple(rows)
    if short:
        cue(depart+1, middle, LEFT, 34, "先过影子，回身迎接")
        cue(depart+41, rider, JUMP, 3, "等近端折返")
        cue(depart+41, middle, RIGHT, 10, "往右迎接")
        cue(depart+74, middle, LEFT, 6, "靠近下一组")
    else:
        cue(depart+21, middle, LEFT, 31, "追到下一组旁边")
        cue(depart+31, rider, JUMP, 3, "脱钩，跑进影子")
    if short:
        cue(depart+88, middle, RIGHT, 13, "走到 C 的短绳一侧")
    if count==5:
        cue(depart+82, rider, LEFT | JUMP, 16, "上层换到末棒的肩上")
    press = depart+(157 if count==5 else 112)
    cue(press, middle if count==5 else rider, JUMP, 10, "第二棒接手绳扣")
    end = press+(54 if short else 63)
    cue(end-8, helper, JUMP, 6, "末棒上钩")
    if short:
        cue(end+12, last, LEFT, 20, "到终点附近接人")
        cue(end+38, helper, JUMP, 3, "等它折回来")
        cue(end+38, last, RIGHT, 9, "从左边迎上去")
    else:
        cue(end+32, helper, JUMP, 3, "过了杆再跳下来")
        cue(end+32, last, LEFT, 21, "向左追，在终点收脚")
    cue(end+70, last, LEFT, 38, "把包裹送进 A")
    cue(end+108, last, 0, 30, "全员送达")
    return tuple(rows)
