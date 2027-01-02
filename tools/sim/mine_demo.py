# SPDX-License-Identifier: Apache-2.0
"""Chapter 3 playthroughs. Each frame is a tuple of ordinary seat inputs at 60 Hz."""

LEFT, RIGHT, JUMP = 1, 2, 4
# Match the arrow prompts on the lead car. Every following car sees the
# same track one beat later. Other successful pedal assignments are legal.
TRACKS = {1: "←小→", 2: "→高←", 3: "←小→···→高←"}
KEY = {"→": RIGHT, "←": LEFT, "高": JUMP, "小": JUMP, "·": 0}
APPROACH, PITCH = 144, 54


def interval(count, level, section):
    if level < 11:
        return PITCH
    return 102 + 6*(count - 2) - (6*(section - 1) if level == 12 else 0)


def centre(count, level, section, index=0):
    """Tick of a zero-based track position under the leading cart."""
    return APPROACH - PITCH + (index+1)*interval(count, level, section)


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
    return tuple((pos - (section - 1)) % count for pos in range(count))


def _run(count, section, wrong):
    if count not in range(2, 7) or section not in TRACKS:
        raise ValueError("Choose two to six players and a section from 1 to 3")
    track = TRACKS[section]
    pitch = interval(count, 11, section)
    total = len(track) + count - 1
    seats = order(count, section)
    hats = [seat + 1 for seat in seats]
    # Faults follow positions on the track. Inputs and captions follow the rider.
    fault, pos, crash = {
        1: (2, 1, f"{hats[0]} 号撞棚了"),
        2: (2, 1, f"{hats[0]} 号撞石"),
        3: (total - 1, count - 2, f"车尾 {hats[-1]} 号撞石了"),
    }[section]
    rows = []
    idle = (0,) * count

    def until(step, caption, keys=idle):
        rows.extend([(keys, caption)] * (step - len(rows)))

    intro = {1: "先别帮忙，棚下只要小跳", 2: "换了领车，这次要帮忙跳高",
             3: "最后一个，别忘了回身帮车尾"}[section]
    until(8, intro, tuple(KEY[track[0]] if i == seats[0] else 0 for i in range(count)))
    until(centre(count, 11, section) - 29, intro)
    for beat in range(total):
        center = centre(count, 11, section, beat)
        need = "".join(track[beat-i] if 0 <= beat-i < len(track) else "·" for i in range(count))
        keys = list(idle)
        for seat, tile in zip(seats, need):
            keys[seat] = KEY[tile]
        jumps = "，".join(f"{hat} 号{tile}跳" for hat, tile in zip(hats, need) if tile in "高小")
        caption = f"第 {beat+1} 拍　{jumps or '低头过梁'}" if any(keys) else "空轨，松手看看下一组"
        failed = wrong and beat+1 == fault
        if failed:
            seat = seats[pos]
            keys[seat] = LEFT + RIGHT - keys[seat]
            caption = f"{hats[pos]} 号压反了！"
        elif section == 2 and beat == 1:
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
        until(center + (24 if beat+1 == total else pitch-29), caption)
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


# One symbol is a car length. Three open slots separate call-and-response groups.
COURSES = {10: ("灯··→", "→高←", "←小→"), 12: ("←小→", "→高←···←小→", "←小→···→断←")}
MOVES = {**KEY, "灯": RIGHT, "断": JUMP}
LESSONS = {
    10: ("先低头过灯，再钻过实心梁", "压向双箭头，让同伴借力跳高", "棚下小跳，把重量挪开"),
    12: ("进洞前先换一次手", "先帮队友跳高，空轨后松开", "棚下小跳，过断轨再借力"),
}


def hook_groups(count):
    """Positions from front to back. The last group takes an odd rider."""
    return tuple(tuple(range(i, count if i+3 == count else i+2)) for i in range(0, count-1, 2))


def runaway_order(count, section, flips=0):
    """First catcher finishes at the back of each group before the tail takes the lead."""
    seats = list(range(count))
    if section >= 2:
        for group in hook_groups(count):
            if flips & (1 << group[0]):
                seats[group[0]:group[-1]+1] = reversed(group)
    for _ in range(section-1):
        seats.insert(0, seats.pop())
    return tuple(seats)


def hook_stretch(count, section, flips=0):
    """Each halt starts with the next input after the last moving tick."""
    seats = runaway_order(count, section, flips)
    groups = hook_groups(count)
    for turn in range(max(map(len, groups))):
        keys = [0]*count
        riders = []
        for group in groups:
            if turn >= len(group):
                continue
            front_first = section == 1 and flips & (1 << group[0])
            pos = group[turn] if front_first else group[-1-turn]
            riders.append(seats[pos])
            if pos > group[0]:
                keys[seats[pos-1]] = LEFT
            if pos < group[-1]:
                keys[seats[pos+1]] = RIGHT
        hats = "、".join(str(seat+1) for seat in riders)
        yield from [((0,)*count, "先松开，商量谁接钩" if not turn else "换手，回压给搭档")] * 10
        yield from [(tuple(keys), f"向 {hats} 号压稳")] * 20
        for seat in riders:
            keys[seat] = JUMP
        yield tuple(keys), f"{hats} 号点跳接钩"


def fixed_stretch(count, level, section, rescue=False, flips=0):
    track = COURSES[level][section-1]
    seats = runaway_order(count, section, flips) if level == 12 else tuple(range(count))
    pitch = interval(count, level, section)
    approach = centre(count, level, section)
    end = approach + (count+len(track)-2)*pitch + 24
    tail = approach + (count+len(track)-3)*pitch
    save_tail = rescue and level == 12 and section == 3
    idle = (0,)*count
    for t in range(1, end+1):
        beat = (t-approach+pitch-9)//pitch
        due = approach+beat*pitch-t
        keys = [0]*count
        caption = LESSONS[level][section-1]
        if section == 1 and t <= 5:
            keys[0] = RIGHT
        for pos, i in enumerate(seats):
            if not 0 <= beat-pos < len(track):
                continue
            key = MOVES[track[beat-pos]]
            if key == JUMP:
                keys[i] = JUMP if pitch-23 <= due <= pitch-16 else 0
            elif -8 <= due <= pitch-10:
                keys[i] = key
        if save_tail and tail-(pitch-10) <= t <= tail:
            keys[seats[-2]] = RIGHT
            caption = f"{seats[-2]+1} 号压反了，车尾没借到力！"
        yield tuple(keys), caption
        if save_tail and t == tail:
            yield from [(idle, "保险钩接住车尾！全列刹停")] * 24
            help_tail = tuple(LEFT if i == seats[-2] else 0 for i in range(count))
            yield from [(help_tail, f"{seats[-2]+1} 号按住左，拉住车尾")] * 30
            yield tuple(JUMP if i == seats[-1] else k for i, k in enumerate(help_tail)), f"{seats[-1]+1} 号再点跳，回到轨道"
            yield from [(help_tail, "脱险！继续按住左，三盏灯后发车")] * 72
    if level == 12 and section < 3:
        yield from hook_stretch(count, section, flips)


def fixed_script(count, level):
    route = tuple(row for s in range(1, 4) for row in fixed_stretch(count, level, s, rescue=True))
    return route + (((0,)*count, "全列到站！"),) * 30
