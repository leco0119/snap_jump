#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Replay both cooperative choices over independent, lossy Host connections."""
import argparse

import balance_route
import winch_route
from check_duo import request
from check_duo_codec import at_fork, river_replays
from check_network import require
from check_six_inputs import Live
from duo_snapshot import snapshot_room
from mail_demo import JUMP, LEFT, RIGHT, frames
from relay_route import GOLD


def reconnect(test, name, before):
    test.mark(name, before, {})
    room = test.room
    peer = room.peers[-1]
    generation = peer.network.generation
    request(room.ports[0], "network", cut=True)
    test.masks = (0,) * len(room.ports)
    after = room.step()
    require(peer.network.generation == generation + 1, "no fresh connection")
    require(after["tick"] == before["tick"] + 1, "time advanced during disconnect")
    require(not any(p["keys"] for p in after["players"]), "stale input after reconnect")
    test.mark("after-" + name, after, {})
    return after


def express(test, count):
    # Replay the ordinary route up to the same set of centred, full nets.
    # From this point on, submit the rescue through independent HTTP controls.
    room = test.room
    for keys in frames(count):
        state = room.step(masks=keys)
        mail = state["mail"]
        if mail["express"] and mail["net"][:count] == [12] * count:
            break
    else:
        raise AssertionError("no chance to send the express letter")
    sender, receiver = mail["owners"][2:4]
    after = reconnect(test, "nets", state)["mail"]
    require(not after["bounce"] and not any(after["net"] + after["flight"])
            and after["pos"] == mail["pos"], "a disconnect dispatched the letter")
    keys = [JUMP] * count
    keys[receiver] = 0
    test.inputs(tuple(keys))
    for _ in range(12):
        test.refresh()
        room.step()
    # Let A and E send normally. Only the unguarded letter should fall into the bag.
    idle = (0,) * count
    test.inputs(idle if count == 2 else (JUMP, 0, 0, 0, JUMP, 0))
    state = room.step()
    require(state["mail"]["bounce"] == 168, "missing express drop")
    test.inputs(idle)
    for _ in range(21):
        state = room.step()
    after = reconnect(test, "drop", state)["mail"]
    require(after["bounce"] == 146 and not after["rescuer"] and
            not any(after["flight"]), "interrupted bounce or repeated transfer")
    # P1 at D keeps the two-seat route from swapping. P4 at C moves the
    # original six-seat assignee P6 all the way to B.
    winner = receiver if count == 2 else sender
    keys = list(idle)
    keys[winner] = JUMP | (LEFT if count == 2 else RIGHT)
    test.inputs(tuple(keys))
    for _ in range(20):
        state = room.step()
        if state["mail"]["rescuer"]:
            break
    mail = state["mail"]
    expected = [4, 3] if count == 2 else [3, 1, 5, 4, 6, 2]
    require(mail["rescuer"] == winner + 1 and not mail["bounce"] and
            mail["round"] == 2 and mail["targets"] == expected, "wrong new D owner")
    after = reconnect(test, "caught", state)["mail"]
    require(all(after[k] == mail[k] for k in ("pos", "round", "owners", "rescuer", "targets")),
            "new assignment lost after reconnect")


def river(test, count, bell, replay):
    room = test.room
    request(room.ports[0], "control", code=83)
    state = room.step()
    require(state["level"] == 3 and not state["meadow"]["hook"], "could not restart the river")
    # The local replay also selects a camera focus. Network seats need
    # only the independent directional masks, held until their next edge.
    events = iter(replay["events"])
    edge = next(events)
    keys = [0] * count
    boost = replay.get("boost", False)
    name = "winch" if bell == GOLD else "boost" if boost else "balance"
    team = drive = 0
    live = cut = shoulder_cut = boost_cut = launched = False
    test.masks = tuple(keys)
    for tick in range(replay["frames"]):
        while edge and edge["frame"] == tick:
            code = edge["code"]
            if 32 <= code < 32 + count * 8:
                seat, mask = divmod(code - 32, 8)
                keys[seat] = mask
            edge = next(events, None)
        previous = state["meadow"]
        # From the previews onwards each hat uses its own HTTP controls.
        # Reconnect on a tick that requires no fresh key edge. The old
        # holds must clear, but support and the launch clock must survive.
        if previous["stage"] == 1 and previous["phase"] == 2:
            live = True
        sliding = bell == GOLD and previous["phase"] == winch_route.SLIDE and previous["timer"] == 24
        tilted = bell != GOLD and previous["phase"] == balance_route.STERN and previous["travel"] == 24
        if previous["stage"] == 2 and not cut and (sliding or tilted):
            state = reconnect(test, name, state)
            now = state["meadow"]
            require(now["phase"] == previous["phase"], "route changed on reconnect")
            if sliding:
                passengers = ((1 << count) - 1) ^ team
                require(now["timer"] == 25 and state["plate"] == passengers, "lost a hanging passenger")
            else:
                require(now["travel"] == 25 and now["timer"] < 16, "lost the stern tilt")
            cut = True
        elif (at_fork(state) and not shoulder_cut and not any(keys)
              and any(p["support"] >= 0 for p in state["players"])):
            supports = [p["support"] for p in state["players"]]
            state = reconnect(test, name + "-shoulder", state)
            require(at_fork(state) and supports == [p["support"] for p in state["players"]],
                    "lost the shoulder stack at the fork")
            shoulder_cut = True
        elif at_fork(state) and boost and not boost_cut and state["charge"] > 1 and not any(keys):
            remaining = state["charge"]
            state = reconnect(test, "landing-window", state)
            require(at_fork(state) and state["charge"] == remaining - (state["tick"] & 1),
                    "lost the launch window")
            boost_cut = True
        elif live:
            test.inputs(tuple(keys))
            test.refresh()
            state = room.step()
        else:
            state = room.step(masks=tuple(keys))
        m = state["meadow"]
        if m["hook"] and not team:
            team, drive = m["team"], m["rig"]
            require(team and drive and m["stage"] == 1 and m["phase"] == 3, "late bell")
            test.mark(name + "-bell", state, {})
        if team:
            require((m["hook"], m["team"], m["rig"]) == (bell, team, drive), "lost the crew or route")
        if at_fork(state):
            launched |= bool(m["boost"])
    require(cut, "missing mid-crossing reconnect")
    if bell != GOLD:
        require(shoulder_cut and boost_cut == boost and launched == boost,
                "missing shoulder or wrong launch after reconnect")
    test.mark(name + "-done", state, {"phase": "won", "ready": (1 << count) - 1})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--players", type=int, choices=(2, 6), nargs="+", default=[2, 6])
    parser.add_argument("--levels", type=int, choices=(3, 7), nargs="+", default=[7, 3])
    args = parser.parse_args()
    for count in args.players:
        routes = river_replays(count) if 3 in args.levels else []
        with snapshot_room(0, level=7, players=count, profile="poor") as room:
            test = Live(room, {})
            if 7 in args.levels:
                express(test, count)
            for bell, replay in routes:
                river(test, count, bell, replay)


if __name__ == "__main__":
    main()
