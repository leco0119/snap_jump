# SPDX-License-Identifier: Apache-2.0
"""Both choices at the middle spring. Seat masks only, no world edits."""

LEFT, RIGHT, JUMP = 1, 2, 4


def script(count, high=1, miss=False):
    """Mirror the team: 1 sends red over the top, 2 sends blue."""
    if high not in (1, 2) or count not in (4, 5, 6):
        raise ValueError((count, high))
    if count < 6:
        return small(count, high, miss)
    rows = []
    forward, back = (RIGHT, LEFT) if high == 1 else (LEFT, RIGHT)
    color = "红" if high == 1 else "蓝"

    def hold(ticks, title, *keys):
        masks = keys if high == 1 else keys[::-1]
        assert len(masks) == count
        rows.extend([(masks, title)] * ticks)

    mount = "两头同时搭肩，向中间送信"
    hold(23, mount, JUMP, JUMP | back, 0, 0, JUMP | forward, JUMP)
    hold(38, mount, JUMP, 0, 0, 0, 0, JUMP)
    hold(82, "同时弹起，点亮外侧两盏灯", 0, 0, 0, 0, 0, 0)
    hold(20, "两边重新张网", JUMP, JUMP, JUMP, JUMP, JUMP, JUMP)
    hold(24, "接到第一棒", 0, JUMP, JUMP, JUMP, JUMP, 0)
    hold(24, "两封信向中间交汇", 0, 0, JUMP, JUMP, 0, 0)
    hold(6, "中间换手", 0, 0, 0, 0, 0, 0)
    prepare = color+"信走空中，另一端分开接"
    hold(23, prepare, JUMP, JUMP, forward | JUMP, JUMP, forward | JUMP, JUMP)
    hold(40, prepare, JUMP, JUMP, 0, JUMP, 0, JUMP)
    hold(32, "中间弹起，碰灯发出"+color+"信", JUMP, JUMP, 0, 0, 0, JUMP)
    hold(19, "低信沿地面送出", JUMP, JUMP, 0, JUMP, 0, 0 if miss else JUMP)
    hold(32, "高网接稳，地面传信", JUMP, JUMP, 0, 0, 0, 0 if miss else JUMP)
    if miss:
        hold(24, "高网没接住，回中间补发", JUMP, 0, JUMP, 0, 0, JUMP)
        hold(36, "只重发漏接的信", 0, 0, 0, 0, 0, JUMP)
    else:
        hold(25, "最后一棒交给邮筒旁的队友", JUMP, 0, 0, 0, 0, JUMP)
    hold(24, "松手盖戳", 0, 0, 0, 0, 0, 0)
    hold(23, "从高网跳回空垫", 0, 0, 0, 0, JUMP | back, 0)
    hold(60, "两封信都到了！", 0, 0, 0, 0, 0, 0)
    return tuple(rows)


def small(count, high, miss):
    """Inner couriers follow their own envelopes. Five adds a roaming hat."""
    rows = []
    right, left = (RIGHT, LEFT) if high==1 else (LEFT, RIGHT)

    def hold(ticks, title, a=0, b=0, e=0, f=0, helper=0):
        keys = (a, b, helper, e, f) if count==5 else (a, b, e, f)
        rows.extend([(keys if high==1 else keys[::-1], title)] * ticks)

    hold(23, "两边的乘客先搭肩", JUMP, left | JUMP, right | JUMP, JUMP)
    hold(38, "底座蓄满再放手", JUMP, f=JUMP)
    hold(82, "点亮两端的灯")
    hold(20, "两边张网", JUMP, JUMP, JUMP, JUMP, right | JUMP)
    hold(15, "收信，准备接力", b=JUMP, e=JUMP, helper=right | JUMP)
    hold(11, "让信先飞到中间", b=JUMP, e=JUMP)
    hold(20, "松手，寄往 C 和 D")
    hold(23, "内侧两人跟到中间，外侧准备高网", b=right, e=left,
         f=right if count==4 else 0, helper=right | JUMP)
    hold(37, "先看谁准备好高网", JUMP, f=JUMP)
    hold(23, "高信的主人上肩", JUMP, right | JUMP, JUMP, JUMP)
    hold(38, "按站位决定方向", JUMP, 0, JUMP, JUMP)
    hold(32, "碰灯发高信", JUMP, f=JUMP)
    hold(19, "低信贴地送往另一边", JUMP, e=JUMP, f=0 if miss else JUMP)
    hold(32, "接住再盖戳", JUMP, f=0 if miss else JUMP)
    if miss:
        hold(22, "高信回到中间，接好再重发", b=JUMP, f=JUMP)
        hold(36, "地面一侧已盖好戳", f=JUMP)
    hold(22, "两边投箱")
    hold(11, "高台回垫，帮手下肩", f=left if count==4 else 0, helper=left | JUMP)
    hold(12, "空垫落稳", helper=left | JUMP)
    hold(65, "两封信都到了")
    return tuple(rows)
