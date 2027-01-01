#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""4-2 with real Host keys. Jump broken tracks in both directions and test falls."""
from pathlib import Path
import os
import tempfile

from check_factory import LEFT, RIGHT, JUMP, KEYS, SEAT, advance, PROJECT, GenericHostRuntime

MANUAL, PRACTICE, MARK = 155, 156, 1 << 13
WAIT, RACE, RETURN, DOCK, SWAP = range(5)


def start_switch(host, n, seat, manual):
    for code in (10+n, MANUAL if manual else PRACTICE, SEAT+seat):
        host.action(code, True)
    s = advance(host, 45)
    assert s['level'] == 14 and s['factory']['timer'] == 0 and s['active'] == seat, s
    return s


def keys(s, i, delay, late=False):
    f, p = s['factory'], s['players'][i]
    if f['stage'] == SWAP:
        return 0
    forward, back = (RIGHT, LEFT) if f['direction'] > 0 else (LEFT, RIGHT)
    lower = bool(f['team'] & 1 << i)
    end = 857 if lower else 993
    x = p['x'] if forward == RIGHT else 1052-p['x']
    if (not lower or f['stage'] not in (WAIT, RETURN)) and x >= end-101:
        crew = [q for j,q in enumerate(s['players']) if bool(f['team'] & 1 << j)==lower]
        ahead = sum((q['x']-p['x'])*f['direction'] > 0 for q in crew)
        stop = end-43+(len(crew)-1)*16-ahead*32
        return forward if x<stop-5 else back if x>stop+6 else 0
    if f['team'] & 1 << i and f['stage'] in (WAIT, RETURN) and f['misses'] and not f['flags'] & 1 << i:
        x = (p['x']-f['target'])*f['direction']
        if x > 72:
            return back
        if x < 0:
            return forward
        behind = any((q['x']-f['target'])*f['direction'] < 0
                     for j,q in enumerate(s['players']) if (1 << j) & f['team'])
        return forward if behind else 0
    jump = bool(f['flags'] & 1 << i) and not (p['keys'] & JUMP)
    if jump and delay == f['direction'] and not f['misses']:
        return 0  # miss the train, safely stopped on the approach
    if late and jump:
        gap = 312 if forward == RIGHT else 384 if x < 384 else 628
        jump = gap-x <= 54
    return forward | (JUMP if jump else 0)


def delivery(host, n, seat=0, manual=False, delay=0, late=False, stall=False, wait_at=0):
    s = start_switch(host, n, seat, manual)
    team = s['factory']['team']
    seen = set()
    reverse_tick = 0
    captures = os.getenv('FACTORY_CAPTURE') if n == 6 and delay==1 else None
    for t in range(1600):
        f = s['factory']
        stage = (f['direction'], f['stage'])
        if captures and stage not in seen:
            (Path(captures)/f'switch-{stage[0]}-{stage[1]}.png').write_bytes(host.frame())
        if captures and f['timer'] == 39:
            (Path(captures)/f'switch-{stage[0]}-{stage[1]}-mid.png').write_bytes(host.frame())
        seen.add(stage)
        if f['direction'] < 0:
            reverse_tick += 1
            assert f['team'] == team ^ ((1 << n)-1)
        if late and t==120:
            host.action(3, True)
            paused = host.metadata()
            frozen = advance(host, 60)
            assert paused['phase'] == 'paused'
            assert all(frozen[k] == paused[k] for k in ('factory','state_hash','players','camera'))
            host.action(3, True)
        if manual:
            for i in range(n):
                host.action(KEYS+8*i+keys(s, i, delay, late), True)
        else:
            stopped = (stall and 80<=t<290) or (wait_at and wait_at<=reverse_tick<wait_at+170)
            mask = 0 if stopped else keys(s, seat, delay, late)
            host.action(KEYS+8*seat+mask, True)
        s = advance(host, 1)
        assert not s['retry'], (n, seat, manual, delay, late, stall, t, s)
        for i,p in enumerate(s['players']):
            assert 16 <= p['x']-s['camera'] <= 464 and 54 <= p['y']-s['factory']['camera_y'] <= 400
            for q in s['players'][:i]:
                assert abs(p['x']-q['x']) >= 30 or abs(p['y']-q['y']) >= 51, (n, seat, t, s)
        if s['phase'] == 'won':
            break
    assert s['phase'] == 'won' and s['ready'] == (1 << n)-1, (n, seat, seen, s)
    for direction in (1, -1):
        if direction < 0 and wait_at:
            assert reverse_tick > wait_at+170
            continue
        assert ((direction, RETURN) in seen) == (direction == delay or (direction == 1 and stall)), (n, seat, seen)
    assert (1, SWAP) in seen and bool(s['cleared'] & MARK) == manual
    return t


def missing(host, n, idle):
    """All lower shoes must press at launch. All upper shoes must switch."""
    s = start_switch(host, n, idle, True)
    for _ in range(410):
        s = advance(host, 1, *(keys(s,i,0) if i!=idle else 0 for i in range(n)))
        assert not s['retry'], (n, idle, s)
    f = s['factory']
    assert f['direction'] == 1 and s['phase'] == 'playing'
    if f['team'] & 1 << idle:
        assert f['stage'] == WAIT and f['travel'] == 0
    else:
        assert f['misses'] and f['stage'] in (RETURN, WAIT), (n,idle,f)


def dispatch(host, n, wait, interrupt=False):
    """On each leg, either rush the launch or let every upper hat cross first."""
    s = start_switch(host, n, 0, True)
    launches, lifted, seen = {}, set(), set()
    shots = os.getenv('FACTORY_CAPTURE') if wait and n in (2, 6) else None
    for tick in range(1500):
        f = s['factory']
        d, cleared = f['direction'], f['cleared']
        upper = ((1 << n)-1) ^ f['team']
        assert not f['misses'] and not (cleared & f['team'])
        along = [p['x'] if d > 0 else 1052-p['x'] for p in s['players']]
        if f['stage'] == WAIT:
            # Metadata rounds x to whole pixels. Compare either side of
            # the far lip, allowing a subpixel on the mirrored return.
            lip = 347 if d > 0 else 419
            for i, x in enumerate(along):
                if (upper & (1 << i)) and x != lip:
                    assert bool(cleared & (1 << i)) == (x > lip), (d, i, x, f)
            if shots and (d, cleared) not in seen:
                (Path(shots)/f'report-{n}-{d}-{cleared}.png').write_bytes(host.frame())
            seen.add((d, cleared))
        if f['stage'] == RACE and not f['timer']:
            assert (cleared == upper) == wait, (n, wait, d, cleared)
            launches[d] = tick
        row = [keys(s, i, 0) for i in range(n)]
        if wait and f['stage'] == WAIT:
            if cleared != upper:
                # On the return one loader may already be on the board.
                for i, x in enumerate(along):
                    if f['team'] & (1 << i):
                        row[i] = (LEFT if d > 0 else RIGHT) if x > 94 else 0
            elif interrupt and s['charge'] == 12 and d not in lifted:
                row[0 if d > 0 else 1] = JUMP
                lifted.add(d)
        # If the loaders held back, the second landing may still be off
        # screen. Leave space for the third runner behind the front pair.
        if wait and d < 0 and min(x for i, x in enumerate(along) if f['team'] & (1 << i)) < 300:
            for i, x in enumerate(along):
                if (upper & (1 << i)) and x >= 496:
                    row[i] = 0
        s = advance(host, 1, *row)
        if JUMP in row:
            assert not s['charge'] and not s['factory']['held'], s
        if s['phase'] != 'playing':
            break
    assert s['phase'] == 'won' and set(launches) == {1, -1}, (n, wait, tick, s)
    if interrupt:
        assert lifted == {1, -1}
    if wait and n == 6:
        for d in (1, -1):
            assert {mask.bit_count() for direction, mask in seen if direction == d} == {0, 1, 2, 3}
    return tick


def shoulder_at_launch(host, n):
    """A rear loader can reach the front hat without pressing a second pad."""
    start_switch(host, n, 0, True)
    loaders = n // 2
    front = [RIGHT] * (loaders-1)
    advance(host, 28, *front, RIGHT)
    advance(host, 31, *front, RIGHT | JUMP)
    stacked = advance(host, 50, *front, RIGHT)
    f = stacked['factory']
    assert stacked['players'][loaders-1]['support'] == 0
    assert f['held'] == (1 << (loaders-1))-1 and f['stage'] == WAIT and not stacked['charge']
    if os.getenv('FACTORY_CAPTURE'):
        (Path(os.environ['FACTORY_CAPTURE'])/f'stack-{n}.png').write_bytes(host.frame())
    advance(host, 38, *front, LEFT)
    launched = advance(host, 60, *front, RIGHT)
    assert launched['factory']['stage'] == RACE and not launched['factory']['cleared']


def fail(host, n, seat, direction, early=False, manual=False):
    s = start_switch(host,n,seat,manual)
    jumped = False
    for t in range(1400):
        f = s['factory']
        mask = [keys(s,i,0) for i in range(n)]
        if f['direction'] == direction and f['stage'] != SWAP:
            mask[seat] = RIGHT if direction>0 else LEFT
            if early and not jumped and s['players'][seat]['x'] >= 164:
                jumped = True
                mask[seat] |= JUMP
        for i in (range(n) if manual else [seat]):
            host.action(KEYS+8*i+mask[i], True)
        s = advance(host,1)
        if s['retry']:
            break
    assert jumped == early
    assert s['phase']=='retry' and s['wet'] & (1<<seat), (n,seat,t,s)
    assert s['factory']['direction'] == direction and s['ready'] != (1<<n)-1
    assert s['players'][seat]['y'] >= (470 if s['factory']['team'] & 1<<seat else 272)+36
    if os.getenv('FACTORY_CAPTURE'):
        (Path(os.environ['FACTORY_CAPTURE'])/f'short-{n}-{seat}.png').write_bytes(host.frame())
    s = advance(host,s['retry'])
    assert s['phase']=='playing' and s['active']==seat and s['count']==n and s['level']==14
    assert s['factory']['direction']==1 and s['factory']['practice']!=manual
    assert not (s['retry'] or s['wet'] or s['ready'] or s['factory']['misses'] or s['tick'])


def edge_fall(host,n,seat,direction,swap=0,manual=False):
    """Walk through a pennant, or off either end of a moving car."""
    s = start_switch(host,n,seat,manual)
    walking = airborne = False
    for t in range(1100):
        f = s['factory']
        masks = [keys(s,i,0) for i in range(n)]
        if f['direction']==direction and (f['stage']==SWAP if swap else
                f['stage'] in (RACE,DOCK) and f['edge']<=94):
            walking = True
        if walking:
            masks[seat] = RIGHT if (swap or direction)>0 else LEFT
        for i in (range(n) if manual else [seat]):
            host.action(KEYS+8*i+masks[i],True)
        s = advance(host,1)
        f = s['factory']
        if walking and (f['edge']>106 if swap<0 else f['edge']<-20):
            airborne |= not (s['ready'] & 1<<seat) and s['players'][seat]['vy']>0
        if s['retry'] or s['phase']=='won':
            break
    assert airborne and s['phase']=='retry' and s['wet']==1<<seat, (n,seat,direction,swap,t,s)
    assert f['direction']==direction and (not swap or f['stage']==SWAP)
    if os.getenv('FACTORY_CAPTURE') and n==2:
        (Path(os.environ['FACTORY_CAPTURE'])/f'edge-{direction}-{seat}-{swap}.png').write_bytes(host.frame())
    s = advance(host,s['retry'])
    assert (s['level'],s['active'],s['count'],s['factory']['practice'])==(14,seat,n,not manual)
    assert s['factory']['direction']==1 and s['factory']['stage']==WAIT
    assert not (s['ready'] or s['charge'] or s['wet'] or s['tick'] or s['factory']['misses'])


def recover_on_car(host,seat,jump_at):
    """Cross the contact line, brake on the lip, then jump on the moving lift."""
    s = start_switch(host,2,seat,False)
    past = jumped = False
    for _ in range(800):
        f = s['factory']
        if f['direction']<0:
            break
        mask = keys(s,seat,0)
        if f['stage']==RACE and f['edge']<=80 and not past:
            past = f['edge']<0
            if past:
                assert not s['ready'] & 1<<seat and not s['charge']
            else:
                mask = RIGHT
        if f['stage']==SWAP and f['timer']>=jump_at and not jumped:
            mask = JUMP
            jumped = True
        host.action(KEYS+8*seat+mask,True)
        s = advance(host,1)
        assert not s['retry'], (seat,jump_at,s)
    assert past and jumped and s['factory']['direction']==-1 and not s['factory']['misses'], s
    assert [p['y'] for p in s['players']]==[272,470]


def break_latch(host,direction):
    """Once both pads light up, lift the yellow foot right before the fork."""
    seat = 0 if direction>0 else 1
    s = start_switch(host,2,seat,False)
    jumped = lost = False
    for _ in range(1400):
        f = s['factory']
        mask = keys(s,seat,0)
        if f['direction']==direction and f['stage']==RACE and f['travel']>=97 and not jumped:
            assert s['charge']==f['hold'] and s['ready']==3, s
            mask = JUMP
            jumped = True
        host.action(KEYS+8*seat+mask,True)
        s = advance(host,1)
        assert not s['retry'], s
        if jumped and not lost:
            assert not s['charge'] and s['factory']['done']==3^(1<<seat), s
            lost = s['factory']['stage']==RETURN
        if s['phase']=='won':
            break
    assert lost and s['phase']=='won', s


def parked_recovery(host, direction):
    """The old x=806 parking spot must no longer relaunch a missed parcel."""
    s = start_switch(host, 2, 0, True)
    waiting = 0
    for _ in range(1800):
        f = s['factory']
        row = [keys(s, i, 0) for i in range(2)]
        if f['direction'] == direction and f['stage'] != SWAP and waiting < 60:
            lower = 0 if direction > 0 else 1
            x = [p['x'] if direction > 0 else 1052-p['x'] for p in s['players']]
            if x[lower] >= 799:
                row[lower] = 0
            if not f['misses'] and x[1-lower] >= 820:
                row[1-lower] = 0
            if f['misses'] and f['stage'] == WAIT:
                assert 799 <= x[lower] <= 810 and not f['held'] and not s['charge'], s
                waiting += 1
        s = advance(host, 1, *row)
        assert not s['retry'], s
        if s['phase'] == 'won':
            break
    assert waiting == 60 and s['phase'] == 'won', s


def main():
    with tempfile.TemporaryDirectory() as tmp:
        host = GenericHostRuntime(PROJECT, Path(tmp))
        try:
            for seat in (0,1):
                for tick in (3,47,94):
                    recover_on_car(host,seat,tick)
                for d in (1,-1):
                    edge_fall(host,2,seat,d)
                    edge_fall(host,2,seat,1,swap=d)
            edge_fall(host,6,0,1)
            edge_fall(host,6,5,-1,manual=True)
            for d in (1,-1):
                break_latch(host,d)
            print('Both car edges, moving cars, broken contact and redelivery OK')
            fail(host,2,1,1,early=True)
            fail(host,6,3,1)
            fail(host,6,0,-1)
            fail(host,6,3,-1,manual=True)
            print('Early, late and return falls reset the team')
            for n in range(2, 7):
                times = [delivery(host, n, i) for i in range(n)]
                # Stall each human on the upper lane before their first gap.
                retries = [delivery(host,n,i,delay=1 if i>=n//2 else -1) for i in range(n)]
                print(f'4-2 {n}P all seats {times}, retry {retries} ticks')
            for seat in range(3):
                delivery(host,6,seat,stall=True)
            # A late lower runner holds the shared camera. An upper runner
            # may hesitate at the takeoff strip. Helpers must wait in both cases.
            for seat, tick in ((3, 11), (5, 35), (1, 25), (2, 17), (5, 145)):
                delivery(host,6,seat,wait_at=tick)
            print('4-2 6P helpers wait for the camera and the next safe landing')
            for d in (1,-1):
                parked_recovery(host,d)
            dispatch(host, 2, wait=True, interrupt=True)
            for n in (5, 6):
                shoulder_at_launch(host, n)
            for n in range(2, 7):
                early, waited = dispatch(host, n, False), dispatch(host, n, True)
                assert early < waited
                print(f'4-2 {n}P early vs waiting for the upper crew: {early} / {waited} ticks')
                for direction in (1, -1):
                    delivery(host, n, manual=True, delay=direction)
                for i in range(n):
                    missing(host, n, i)
                print(f'4-2 {n}P every seat required, manual {delivery(host,n,manual=True,late=True)} ticks')
        finally:
            host.close()


if __name__ == '__main__':
    main()
