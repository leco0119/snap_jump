# SPDX-License-Identifier: Apache-2.0
"""Cloud Post Office. Ordinary player input at 60 Hz, with no world-state edits."""

LEFT, RIGHT, JUMP = 1, 2, 4

# Each row releases all senders on the same tick. A single pad means "stamp".
SHORT = (("AB",), ("BC",), ("CD",), ("D",), ("CD",), ("DE",), ("EF",), ("F",))
FULL = ("AB", "BC", "CD", "DE", "EF", "F")
GROUPS = {2: ("AB",), 3: ("ABC",), 4: ("AB", "CD"), 5: ("ABC", "DE"), 6: ("AB", "CD", "EF")}

# After these beats, a sender's final letter has left its current station.
RELAY = {
    2: {1: "AC", 2: "BD", 5: "CE", 6: "DF"},
    3: {1: "AD", 2: "BE", 5: "CF"},
    4: {3: "AE", 4: "BF"},
    5: {3: "AF"},
    6: {},
}

# The middle crossing changes partners. The last one brings the pairs
# together around E before the final handoff. Positions refer to pads.
MIDDLE = {2: ("CD",), 3: ("CD",), 4: ("DE",), 5: ("BC", "DE"), 6: ("BC", "DE")}
FINAL = {2: ("DE",), 3: ("EF",), 4: ("CD", "EF"), 5: ("CD", "EF"), 6: ("AB", "CD", "EF")}


def beats(count, level=7):
    if level == 5:
        groups = GROUPS[count]
        return tuple(
            tuple(g[t:t+2] for g in groups if t < len(g)) for t in range(max(map(len, groups)))
        )
    if level == 7 and count <= 3:
        return SHORT
    starts = (0,) if level == 6 else range(0, count // 2 * 2, 2)
    return tuple(
        tuple(FULL[t - start] for start in starts if 0 <= t - start < len(FULL))
        for t in range(len(FULL) + starts[-1])
    )


def line_moves(count, pads):
    """On a single-letter line, the next station for each sender is count pads away."""
    return {i + 1: pads[i] + pads[i + count] for i in range(len(pads) - count)}


def script(count, level=7, *, outbound=False, skip=0):
    """Return immutable (seat masks, caption) frames for the simulator's demo."""
    if count not in RELAY or level not in (5, 6, 7, 8):
        raise ValueError("Choose two to six players and a Post Office level (5–8)")
    if level == 6 and count >= 4:
        import cross_demo
        return cross_demo.script(count)
    rows = []
    keys = [0] * count
    owners = list(range(count))
    duration = 30 if level == 7 else 32

    def slot(pad):
        return (ord(pad) - ord("A")) % count

    def seat(pad):
        return owners[slot(pad)]

    def hold(ticks, caption):
        rows.extend([(tuple(keys), caption)] * ticks)

    def jump(pads, direction, ticks, settle, caption):
        for pad in pads:
            keys[seat(pad)] = direction | JUMP
        hold(ticks, caption)
        for pad in pads:
            keys[seat(pad)] = 0
        hold(settle, caption)

    def run_ahead(route, direction=RIGHT):
        pad, target = route
        runner = seat(pad) + 1
        if count == 2:
            jump(pad, direction, 46, 19, f"{runner} 号跳过队友，去 {target} 补位")
            return
        # The first leap lands on the second neighbour's hat. Release the
        # direction there so the next jump starts with zero relative speed.
        jump(pad, direction, 40, 19, f"{runner} 号先落到队友帽子上")
        run = {3: 30, 4: 53, 5: 76}[count]
        jump(pad, direction, run, max(70 - run, 15), f"{runner} 号借肩起跳，赶去 {target} 补位")

    def transfer(routes, prefix=""):
        for route in routes:
            for pad in route:
                keys[seat(pad)] = JUMP
        caption = prefix + "，".join(" → ".join(r) if len(r) == 2 else r + " 投箱" for r in routes)
        hold(duration, "张网　" + caption)
        for route in routes:
            keys[seat(route[0])] = 0
        hold(duration, caption)

    def spring(route):
        pad, target = route
        base, rider = seat(pad), seat(target)
        if pad == "A" and count in (2, 6):
            keys[base] = keys[rider] = JUMP
            hold(28, "先试着直接传信，看看上方的开关")
            keys[base] = 0
            hold(12, "松早了，开关还没亮")
            keys[rider] = 0
            hold(16, "先让 2 号站上 1 号的肩膀")
        keys[base] = JUMP
        jump(target, LEFT, 23, 41, f"{base + 1} 号蓄力，{rider + 1} 号跳上肩")
        keys[base] = 0
        hold(42, f"{base + 1} 号松手，把 {rider + 1} 号弹上去点亮开关")
        hold(48, f"落回 {target} 垫，再张网接信")

    def exchange():
        pairs = range(0, count - 1, 2)
        keys[:] = [0] * count
        hold(24, "信到 B，相邻两人交换邮垫")
        # Show the collision with the first pair. Everyone else can still
        # cross from their own pad centres once they have seen the example.
        keys[1] = LEFT
        hold(2, "迎面走会顶住，让一人跳过去")
        keys[0] = RIGHT
        hold(26, "迎面走会顶住，让一人跳过去")
        keys[:] = [0] * count
        hold(12, "先停住，再一起动")
        # Leave room for independent input arrivals before either seat moves.
        for i in pairs:
            keys[i] = JUMP
        hold(12, "左边的人先起跳")
        for i in pairs:
            keys[i:i+2] = [RIGHT | JUMP, LEFT]
            owners[i:i+2] = [i + 1, i]
        crossing = "空中向右，地面向左，交叉换位"
        hold(16, crossing)
        keys[0] = 0
        hold(1, crossing)
        keys[1] = 0
        hold(6, crossing)
        keys[:] = [0] * count
        hold(32, "按新帽号站稳，从 B 重新张网")

    def cross_again(pairs, right_jumps):
        # Start from the current positions. In smaller teams a later pad
        # reuses an earlier one, even across a pair boundary (e.g. D and E).
        keys[:] = [0] * count
        title = "第二次换位" if right_jumps else "最后一次换位"
        hold(16, title + "　" + "、".join(a + " ↔ " + b for a, b in pairs))
        for left, right in pairs:
            keys[seat(right if right_jumps else left)] = JUMP
        hold(12, "这次右边先跳" if right_jumps else "左边先跳，给搭档让路")
        for left, right in pairs:
            keys[seat(left)] |= RIGHT
            keys[seat(right)] |= LEFT
            a, b = slot(left), slot(right)
            owners[a], owners[b] = owners[b], owners[a]
        hold(23, "右边跳过去，左边从下方穿过" if right_jumps else "左边跳过去，右边从下方穿过")
        keys[:] = [0] * count
        hold(29, "站稳新邮垫，重新张网")

    if level == 5:
        hold(48, "各组接力，最后一人松手投箱　" + "、".join(GROUPS[count]))
    else:
        hold(30, "站在自己的邮垫上，按住跳键张网")
    if count == 2 and level in (5, 7):
        keys[0] = JUMP
        hold(25, "1 号张网，2 号还没准备好")
        keys[0] = 0
        hold(30, "松早了，信留在 A。等 2 号张网再试")

    # A single full-length letter frees each sender immediately. With several
    # letters the runner waits for the last dispatch from their pad.
    if level == 5:
        moves = {}
    elif level == 6 or (level == 8 and count <= 3):
        moves = line_moves(count, "ABCDEF")
    else:
        moves = RELAY[count]
    outward = beats(count, level)
    for beat, routes in enumerate(outward, 1):
        if level == 6 and beat in (1, 3, 5):
            if count == 3 and beat == 5 and skip & 2:
                # D was bypassed. Give the sender a lift directly onto
                # E's shoulder instead of running to F and jumping back.
                jump("C", RIGHT, 23, 35, "D 没接信，改接从 C 跳来的队友")
                keys[seat("D")] = RIGHT
                hold(12, "把队友托到 E 旁边")
                keys[seat("D")] = 0
                hold(6, "站稳，准备换肩")
                jump("C", RIGHT, 11, 51, "3 号换到 2 号的帽子上")
                keys[seat("D")] = LEFT
                hold(12, "1 号回 D 站稳")
                keys[seat("D")] = 0
                keys[seat("E")] = 0
                hold(88, "最后一跳，直接弹向 F")
            else:
                spring(routes[0])
        if level == 8 and beat == len(outward):
            # Hold E over the reversal to check cancellation of the old net.
            keys[seat("E")] = JUMP
        if level == 6 and count == 3 and beat <= 4 and skip & (1 << ((beat-1)//2)):
            if beat % 2:
                transfer(("AC" if beat == 1 else "CE",), "前方已架好网，越站直送　")
        else:
            transfer(routes, "三对同时交接　" if count == 6 and len(routes) == 3 and beat == 5 else "")

        if level == 7 and beat == 1:
            exchange()
        if level == 7 and beat == (3 if count <= 3 else 5):
            cross_again(MIDDLE[count], right_jumps=True)
        if level == 7 and beat == len(outward) - 2:
            cross_again(FINAL[count], right_jumps=False)
        if beat in moves and not (level == 6 and count == 3 and beat == 3 and skip & 2):
            run_ahead(moves[beat])
        if level == 7 and count == 6 and beat == 4:
            # A and E try an early release. Keep C's net up for the safe
            # route: releasing the winged letter here would start a rescue.
            keys[seat("A")] = JUMP
            jump("BDF", LEFT, 23, 38, "1、3、5 号跳上搭档的帽子，暂时离开邮垫")
            keys[seat("A")] = keys[seat("E")] = 0
            hold(30, "A、E 早松，普通信留下。C 先兜住急件")
            jump("BDF", RIGHT, 23, 45, "1、3、5 号借肩跳回 B、D、F，再张网")

    if level == 8:
        if outbound:
            return tuple(rows)
        if count >= 3:
            import reel_demo
            return reel_demo.script(count)
        from parcel_demo import return_script

        rows.extend(return_script(count, len(rows)))
    else:
        hold(30, "全员站稳，邮件全部送达")
    return tuple(rows)


def frames(count, level=7):
    """One input tuple per step, ordered by seat, without captions."""
    return tuple(masks for masks, _ in script(count, level))
