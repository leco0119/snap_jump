# SPDX-License-Identifier: Apache-2.0
"""All three stretches of 3-3. Each frame is a tuple of ordinary seat inputs at 60 Hz."""

LEFT, RIGHT, JUMP = 1, 2, 4
# Match the arrow prompts on the lead car. Every following car sees the
# same track one beat later. Other successful pedal assignments are legal.
TRACKS = {1: "←小→高←", 2: "→高←小→高←", 3: "←小→高←小→高←"}
KEY = {"→": RIGHT, "←": LEFT, "高": JUMP, "小": JUMP, "·": 0}
APPROACH, PITCH = 144, 54


def _run(count, section, wrong):
    if count not in range(2, 7) or section not in TRACKS:
        raise ValueError("Choose two to six players and a section from 1 to 3")
    track = TRACKS[section]
    total = len(track) + count - 1
    # Wrong pedal, with both beat and hat numbers one-based.
    fault, hat, crash = {
        1: (2, 2, "1 号撞棚了"),
        2: (6, 2, "1 号撞石了" if count == 2 else "1 号撞石，3 号撞棚"),
        3: (total - 1, count - 1, f"车尾 {count} 号撞石了"),
    }[section]
    rows = []
    idle = (0,) * count

    def until(step, caption, keys=idle):
        rows.extend([(keys, caption)] * (step - len(rows)))

    intro = {1: "先别帮忙，棚下只要小跳", 2: "夹在中间，看清邻车要跳多高",
             3: "最后一个，别忘了回身帮车尾"}[section]
    until(8, intro, (KEY[track[0]],) + idle[1:])
    until(APPROACH - 29, intro)
    for beat in range(total):
        center = APPROACH + beat * PITCH
        need = "".join(track[beat-i] if 0 <= beat-i < len(track) else "·" for i in range(count))
        keys = [KEY[tile] for tile in need]
        jumps = "，".join(f"{i+1} 号{tile}跳" for i, tile in enumerate(need) if tile in "高小")
        caption = f"第 {beat+1} 拍　{jumps or '低头过梁'}"
        failed = wrong and beat+1 == fault
        if failed:
            keys[hat-1] = LEFT + RIGHT - keys[hat-1]
            caption = f"{hat} 号压反了！"
        elif section == 2 and beat == 5:
            caption = "这次 2 号向右压，帮 1 号高跳"
        elif section == 3 and beat+1 == total-1:
            caption = f"{count-1} 号向左压，帮车尾高跳"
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
