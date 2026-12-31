# SPDX-License-Identifier: Apache-2.0
"""All three stretches of 3-3. Each frame is a tuple of ordinary seat inputs at 60 Hz."""

LEFT, RIGHT, JUMP = 1, 2, 4
# Match the arrow prompts on the lead car. Every following car sees the
# same track one beat later. Other successful pedal assignments are legal.
TRACKS = {1: "←小→高←", 2: "→高←小→高←", 3: "←小→高←小→高←"}
KEY = {"→": RIGHT, "←": LEFT, "高": JUMP, "小": JUMP, "·": 0}
APPROACH, PITCH = 144, 54


def first_stretch(count, section):
    """Ordinary jump taps for the 3-1 tutorial. The two logs are two car lengths apart."""
    tiles = (0, 2) if section == 2 else (0,)
    end = APPROACH + (count - 1 + tiles[-1]) * PITCH + 24
    intro = ("每辆车轮到自己再跳", "双石之间隔一节车", "等最后一辆车跳过短沟")[section - 1]
    for step in range(1, end + 1):
        masks = [0] * count
        if section == 1 and step <= 5:
            masks[0] = JUMP
        beat = (step - APPROACH + 42) // PITCH
        due = APPROACH + beat * PITCH - step
        seats = [i for i in range(count) if beat - i in tiles]
        if 9 <= due <= 15:
            for i in seats:
                masks[i] = JUMP
        caption = "、".join(str(i+1) for i in seats) + " 号跳，其他人等一拍" if seats else intro
        yield tuple(masks), caption


def first_script(count):
    steps = tuple(row for section in range(1, 4) for row in first_stretch(count, section))
    return steps + (((0,) * count, "全员到站！"),) * 30


def order(count, section):
    """Return the zero-based controller seats, from the lead car to the tail."""
    return tuple((pos + section - 1) % count for pos in range(count))


def _run(count, section, wrong):
    if count not in range(2, 7) or section not in TRACKS:
        raise ValueError("Choose two to six players and a section from 1 to 3")
    track = TRACKS[section]
    total = len(track) + count - 1
    seats = order(count, section)
    hats = [seat + 1 for seat in seats]
    # Faults follow positions on the track. Inputs and captions follow the rider.
    fault, pos, crash = {
        1: (2, 1, f"{hats[0]} 号撞棚了"),
        2: (6, 1, f"{hats[0]} 号撞石" + (f"，{hats[2]} 号撞棚" if count > 2 else "")),
        3: (total - 1, count - 2, f"车尾 {hats[-1]} 号撞石了"),
    }[section]
    rows = []
    idle = (0,) * count

    def until(step, caption, keys=idle):
        rows.extend([(keys, caption)] * (step - len(rows)))

    intro = {1: "先别帮忙，棚下只要小跳", 2: "夹在中间，看清邻车要跳多高",
             3: "最后一个，别忘了回身帮车尾"}[section]
    until(8, intro, tuple(KEY[track[0]] if i == seats[0] else 0 for i in range(count)))
    until(APPROACH - 29, intro)
    for beat in range(total):
        center = APPROACH + beat * PITCH
        need = "".join(track[beat-i] if 0 <= beat-i < len(track) else "·" for i in range(count))
        keys = list(idle)
        for seat, tile in zip(seats, need):
            keys[seat] = KEY[tile]
        jumps = "，".join(f"{hat} 号{tile}跳" for hat, tile in zip(hats, need) if tile in "高小")
        caption = f"第 {beat+1} 拍　{jumps or '低头过梁'}"
        failed = wrong and beat+1 == fault
        if failed:
            seat = seats[pos]
            keys[seat] = LEFT + RIGHT - keys[seat]
            caption = f"{hats[pos]} 号压反了！"
        elif section == 2 and beat == 5:
            caption = f"这次 {hats[1]} 号向右压，帮 {hats[0]} 号高跳"
        elif section == 3 and beat+1 == total-1:
            caption = f"{hats[-2]} 号向左压，帮车尾 {hats[-1]} 号高跳"
        # Hold the pedals from -28 through +14. Tap jump from -15 through -9.
        pedals = tuple(key if key != JUMP else 0 for key in keys)
        until(center - 16, caption, pedals)
        until(center - 9, caption, tuple(keys))
        if failed:
            until(center - 1, caption, pedals)
            until(center + 14, crash, pedals)
            until(center + 30, crash)
            break
        until(center + 14, caption, pedals)
        until(center + (24 if beat+1 == total else PITCH-29), caption)
    return tuple(rows)


def frames(count, section, wrong=False):
    """One section, through the exit or 30 ticks after the deliberate collision."""
    return tuple(masks for masks, _ in _run(count, section, wrong))


def script(count):
    """Play through, deliberately missing the middle handoff and retrying there."""
    wait = (((0,) * count, "回到矿灯，再来一次"),) * 84
    end = (((0,) * count, "车尾也过了，全员到站！"),) * 30
    return (_run(count, 1, False) + _run(count, 2, True) + wait +
            _run(count, 2, False) + _run(count, 3, False) + end)


# Fixed seats for the lesson and finale. One symbol is one *car length*,
# including on the fast track where it takes only 48 moving ticks.
COURSES = {10: ("灯··→", "→高←", "←小→"), 12: ("←小→高←", "→高←小→高←", "→断←小→断←")}
MOVES = {**KEY, "灯": RIGHT, "断": JUMP}
LESSONS = {
    10: ("先低头过灯，再钻过实心梁", "压向双箭头，让同伴借力跳高", "棚下小跳，把重量挪开"),
    12: ("进洞前先换一次手", "下坡后每拍 0.8 秒", "两处断轨之间只能小跳"),
}


def fixed_stretch(count, level, section, rescue=False):
    track = COURSES[level][section-1]
    pitch = 48 if level == 12 and section > 1 else PITCH
    end = APPROACH + (count+len(track)-2)*pitch + 24
    tail = APPROACH + (count-1+5)*pitch
    save_tail = rescue and level == 12 and section == 3
    idle = (0,)*count
    for t in range(1, end+1):
        beat = (t-APPROACH+pitch-9)//pitch
        due = APPROACH+beat*pitch-t
        keys = [0]*count
        caption = LESSONS[level][section-1]
        if section == 1 and t <= 5:
            keys[0] = RIGHT
        for i in range(count):
            if not 0 <= beat-i < len(track):
                continue
            key = MOVES[track[beat-i]]
            if key == JUMP:
                keys[i] = JUMP if pitch-23 <= due <= pitch-16 else 0
            elif -8 <= due <= pitch-10:
                keys[i] = key
        if save_tail and tail-(pitch-10) <= t <= tail:
            keys[-2] = RIGHT
            caption = f"{count-1} 号压反了，车尾没借到力！"
        yield tuple(keys), caption
        if save_tail and t == tail:
            yield from [(idle, "保险钩接住车尾！全列刹停")] * 24
            help_tail = idle[:-2]+(LEFT, 0)
            yield from [(help_tail, f"{count-1} 号按住左，拉住车尾")] * 30
            yield help_tail[:-1]+(JUMP,), f"{count} 号再点跳，回到轨道"
            yield from [(help_tail, "脱险！继续按住左，三盏灯后发车")] * 72


def fixed_script(count, level):
    route = tuple(row for s in range(1, 4) for row in fixed_stretch(count, level, s, rescue=True))
    return route + (((0,)*count, "全列到站！"),) * 30
