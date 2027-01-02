// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include <stdlib.h>

enum { PICKUP = 40, REACH = 58 };

/* Seats follow the hats left at F, D and B by the outbound relay.
 * With an odd roster the last two carriers share a rider. */
typedef struct { uint8_t base, top; uint16_t bar; } crew_t;
static const crew_t routes[SJ_MAX+1][3] = {
    [2] = {{1,0,255}},
    [3] = {{2,1,365}, {0,1,190}},
    [4] = {{1,0,365}, {3,2,190}},
    [5] = {{0,4,365}, {3,2,217}, {1,2,110}},
    [6] = {{5,4,365}, {3,2,217}, {1,0,110}},
};

unsigned sj_parcel_legs(const sj_game_t *g)
{
    return (g->count+1)/2;
}

unsigned sj_parcel_base(const sj_game_t *g, unsigned leg)
{
    return leg<sj_parcel_legs(g) ? routes[g->count][leg].base : SJ_MAX;
}

unsigned sj_parcel_top(const sj_game_t *g, unsigned leg)
{
    return leg<sj_parcel_legs(g) ? routes[g->count][leg].top : SJ_MAX;
}

int sj_parcel_bar(const sj_game_t *g, unsigned leg)
{
    return leg<sj_parcel_legs(g) ? routes[g->count][leg].bar : 0;
}

/* The clock survives a snapshot, and stops on pause. The hook waits for
 * a moment at either bumper before it takes the parcel back. */
enum { RAIL_SPEED=4, TURN=12, STRIDE_SPEED=SJ_SUB*3/2 };

#include "reel.inc"

void sj_parcel_init(sj_game_t *g)
{
    sj_parcel_t *b=&g->mail.parcel;
    b->x=SJ_MAIL_FIRST+5*SJ_MAIL_STEP;
    b->mode=SJ_BOX_WAIT;
    if (!sj_reel_enabled(g)) b->clock=g->tick%sj_parcel_period(g);
    if (b->gear) b->clock=b->gear==1 ?
        sj_parcel_period(g)-TURN-(right_reach(g)+left_reach(g,true))/RAIL_SPEED : sj_parcel_period(g)/2;
}

/* Leave room for either throw and a braking step at the left edge. */
static int drift(const sj_game_t *g)
{
    return g->count==2 ? 32 : g->mail.parcel.leg==2 ? 12 : 16;
}

static int fall_steps(int feet, int speed, int target)
{
    int ticks=0;
    while (feet<target) {
        speed+=SJ_GRAVITY;
        feet+=speed;
        ++ticks;
    }
    return ticks;
}

sj_hook_t sj_parcel_hook(const sj_game_t *g)
{
    sj_hook_t h={0};
    const sj_parcel_t *b=&g->mail.parcel;
    if (!g->mail.returning || b->gate || b->leg>=sj_parcel_legs(g)) return h;
    int bar=sj_parcel_bar(g,b->leg);
    h.left=sj_reel_stop(g,b->gear);
    h.right=bar+right_reach(g);
    h.active=true;
    if (sj_reel_enabled(g) && !b->gear) {
        h.x=h.landing=h.left;
        h.dir=1;
        return h;
    }
    int span=sj_parcel_period(g)/2-TURN;
    int t=b->clock;
    h.dir=t<span+TURN ? -1 : 1;
    int d=limit(t%(span+TURN),0,span)*RAIL_SPEED;
    h.x=h.dir<0 ? h.right-d : h.right-span*RAIL_SPEED+d;
    if (b->gear==1 && h.dir<0 && h.x<=h.left) {
        h.x=h.left;
        h.dir=1;
    }
    if (h.x<h.left) h.left=h.x; /* A shortening request mid-return. */
    const sj_player_t *p=&g->players[sj_parcel_top(g,b->leg)];
    int x=b->swing ? p->x : UNIT(h.x);
    int dir=b->swing ? b->swing : h.dir;
    int steps=fall_steps(b->swing ? p->y : UNIT(SJ_HOOK_FEET),b->swing ? p->vy : 0,
                         UNIT(SJ_LOW-SJ_HAT));
    h.landing=b->mode==SJ_BOX_SETTLE ? b->x : (x+dir*steps*drift(g))/SJ_SUB;
    h.clear=x<UNIT(bar) && h.landing<bar;
    if (h.clear && b->mode==SJ_BOX_HOOK) {
        const sj_player_t *base=&g->players[sj_parcel_base(g,b->leg)];
        /* Aim for the middle of the hat. A short rope skips a few
         * projections when it reverses, hence the larger tolerance. */
        int tolerance=b->gear==1 ? 12 : 5;
        h.aligned=base->contact==SJ_GROUND && base->still>=3 && !base->vx &&
                  base->x<UNIT(bar) && abs(base->x-UNIT(h.landing))<=UNIT(tolerance);
        for (unsigned i=0;h.aligned && i<g->count;++i) {
            const sj_player_t *q=&g->players[i];
            if (q==base || q==p) continue;
            /* A waiting stack can intercept the rider several ticks before
             * the projected landing. Check each hat at its own height. */
            if (q->y<UNIT(SJ_HOOK_FEET)) continue;
            int crossing=fall_steps(UNIT(SJ_HOOK_FEET),0,q->y-UNIT(SJ_HAT));
            if (abs(q->x-(x+dir*crossing*drift(g)))<UNIT(SJ_BODY)) h.aligned=false;
        }
    }
    return h;
}

/* Holding the boarding jump cannot release a rider. While suspended,
 * only the moving support controls the rider, then gravity takes over. */
bool sj_parcel_motion(sj_game_t *g, unsigned i)
{
    sj_parcel_t *b=&g->mail.parcel;
    if ((b->mode!=SJ_BOX_HOOK && !b->swing) || i!=sj_parcel_top(g,b->leg)) return false;
    sj_player_t *p=&g->players[i];
    if (b->mode==SJ_BOX_HOOK) {
        sj_hook_t h=sj_parcel_hook(g);
        p->x=UNIT(h.x);
        p->face=h.dir;
        if (!p->queued) return true;
        /* A red trajectory is locked. Consume an early tap without
         * dropping the parcel or scheduling a surprise release. */
        if (!h.clear) {
            p->queued=0;
            return true;
        }
        b->mode=SJ_BOX_AIR;
        b->swing=h.dir;
    }
    p->queued=0;
    p->vx=b->swing*drift(g);
    return false;
}

static bool stacked(const sj_game_t *g, crew_t crew)
{
    return g->players[crew.base].contact==SJ_GROUND &&
           g->players[crew.top].support==crew.base;
}

/* Relax a stationary passenger toward the middle of their own hat. A few
 * frames of input skew should not leave adjacent stacks leaning together. */
static void center_rider(sj_game_t *g, crew_t crew)
{
    sj_player_t *p=&g->players[crew.top];
    if (!stacked(g,crew) || p->vx || (p->keys&(SJ_LEFT|SJ_RIGHT))) return;
    int dx=limit(g->players[crew.base].x-p->x,-UNIT(2),UNIT(2));
    if (!dx) return;
    for (unsigned i=0; i<g->count; ++i) {
        const sj_player_t *q=&g->players[i];
        if (i!=crew.top && abs(q->y-p->y)<UNIT(SJ_HAT) && abs(q->x-p->x-dx)<UNIT(SJ_BODY)) return;
    }
    p->x+=dx;
}

static void drop(sj_parcel_t *box, int bar)
{
    /* A missed catch must leave room to launch again on this leg. */
    int retry=bar+SJ_MAIL_STEP/2;
    if (!box->gate && box->x<retry) box->x=retry;
    box->mode=SJ_BOX_DROP;
    box->swing=0;
    box->run=0;
    if (box->drops<UINT8_MAX) ++box->drops;
}

static void handoff(sj_game_t *g, const crew_t *crew)
{
    sj_parcel_t *box=&g->mail.parcel;
    const sj_player_t *base=&g->players[crew->base];
    if (box->leg+1u==sj_parcel_legs(g)) {
        if (base->x>UNIT(SJ_MAIL_FIRST+SJ_MAIL_RADIUS)) return;
        box->mode=SJ_BOX_DONE;
        box->x=SJ_MAIL_FIRST;
        g->lift=SJ_LIFT;
        g->ready=squad(g);
        g->charge=SJ_CHARGE;
        g->won=true;
        for (unsigned i=0; i<g->count; ++i) sj_mail_cancel(g,i);
        return;
    }
    const crew_t *next=crew+1;
    const sj_player_t *receiver=&g->players[next->base];
    int gap=base->x-receiver->x;
    if (receiver->contact!=SJ_GROUND || gap<=0 || gap>UNIT(REACH)) return;
    /* A waiting crew can wander. Never strand the new pickup on the far
     * side of its own bar, where a remount could not start a legal jump. */
    if (receiver->x<=UNIT(next->bar)) return;
    if (next->top==crew->top) {
        /* Set down the load on the waiting carrier for the rider to remount. */
        box->mode=SJ_BOX_WAIT;
        box->x=receiver->x/SJ_SUB;
    } else {
        if (!stacked(g,*next) || g->players[next->top].x<=UNIT(next->bar)) return;
        box->x=g->players[next->top].x/SJ_SUB;
    }
    ++box->leg;
    box->gate=0;
    box->gear=box->clock=0;
}

static void ride(sj_game_t *g, const crew_t *crew, sj_hook_t h)
{
    sj_parcel_t *b=&g->mail.parcel;
    sj_player_t *p=&g->players[crew->top];
    const sj_player_t *base=&g->players[crew->base];
    int bar=crew->bar;
    /* The shadow stays at the landing point while the load settles. A
     * runner can brake on either side of contact, but cannot run through
     * the shadow, walk back through the bar, or hand off a sliding load. */
    if (b->mode==SJ_BOX_SETTLE) {
        if (!stacked(g,*crew) || base->x>=UNIT(bar) || p->x>=UNIT(bar) ||
            abs(base->x-UNIT(b->x))>=UNIT(SJ_BODY)) {
            drop(b,bar);
        } else if (base->still>=3 && !base->vx && !p->vx &&
                   !(base->keys&(SJ_LEFT|SJ_RIGHT))) {
            b->mode=SJ_BOX_CARRY;
            b->gate=1;
            b->x=p->x/SJ_SUB;
        }
        return;
    }
    b->x=p->x/SJ_SUB;
    if (base->contact!=SJ_GROUND) { drop(b,bar); return; }
    if (b->mode==SJ_BOX_HOOK) return;
    if (b->swing) {
        if (b->x>=bar) { drop(b,bar); return; }
        /* Stride marks are visual feedback. The actual landing, not an
         * invisible minimum speed, decides whether the catch succeeds. */
        int speed=base->vx*b->swing;
        if (speed<0) b->run=0;
        else if (b->run<SJ_CATCH_RUN)
            b->run=speed>=STRIDE_SPEED ? b->run+1 : 0;
        if (p->contact==SJ_AIR) return;
        if (!stacked(g,*crew) || base->x>=UNIT(bar)) {
            drop(b,bar);
            return;
        }
        b->mode=SJ_BOX_SETTLE;
        b->swing=0;
        b->run=0;
        return;
    }
    if (b->x<=bar) { drop(b,bar); return; }
    if (stacked(g,*crew)) {
        b->mode=SJ_BOX_CARRY;
        return;
    }
    if (p->contact!=SJ_AIR || (b->mode!=SJ_BOX_BOARD && p->vy>=0)) {
        drop(b,bar);
        return;
    }
    b->mode=SJ_BOX_BOARD;
    if ((!sj_reel_enabled(g) || b->gear) && h.x>bar &&
        abs(h.x-(int)b->x)<=24 && p->y<=UNIT(SJ_HOOK_FEET+14)) {
        b->mode=SJ_BOX_HOOK;
        b->x=h.x;
        p->x=UNIT(h.x);
        p->y=UNIT(SJ_HOOK_FEET);
        p->vx=p->vy=p->queued=p->grace=p->landing=0;
        p->face=h.dir;
    }
}

void sj_parcel_step(sj_game_t *g)
{
    sj_parcel_t *box=&g->mail.parcel;
    const crew_t *crew=&routes[g->count][box->leg];
    const sj_player_t *base=&g->players[crew->base], *top=&g->players[crew->top];
    for (unsigned i=0; i<sj_parcel_legs(g); ++i) center_rider(g,routes[g->count][i]);
    if (box->mode==SJ_BOX_WAIT || box->mode==SJ_BOX_DROP) {
        if (!stacked(g,*crew) || abs(base->x-UNIT(box->x))>UNIT(PICKUP)) return;
        /* A tower walking into a bar must actually remount to recover. */
        if (box->mode==SJ_BOX_DROP && !top->landing) return;
        if (!box->gate && (top->x<=UNIT(crew->bar) || base->x<=UNIT(crew->bar))) return;
        box->mode=SJ_BOX_CARRY;
    }
    sj_hook_t h=sj_parcel_hook(g);
    if (h.active) { ride(g,crew,h); return; }
    /* After the latch the same pair can carry or jump on their way to
     * the handoff. Dropping it here preserves the cleared rail. */
    box->x=top->x/SJ_SUB;
    if (stacked(g,*crew)) {
        box->mode=SJ_BOX_CARRY;
        handoff(g,crew);
    } else if (base->contact==SJ_GROUND && top->contact==SJ_AIR &&
               (box->mode==SJ_BOX_AIR || top->vy<0)) box->mode=SJ_BOX_AIR;
    else drop(box,crew->bar);
}
