// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include <stdlib.h>

enum { PICKUP = 40, REACH = 58, BAR_TOP = 248 };

/* Seats follow the hats left at F, D and B by the outbound relay.
 * With an odd roster the last two carriers share a rider. */
typedef struct { uint8_t base, top; uint16_t bar; } crew_t;
static const crew_t routes[SJ_MAX+1][3] = {
    [2] = {{1,0,255}},
    [3] = {{2,1,365}, {0,1,190}},
    [4] = {{1,0,365}, {3,2,190}},
    [5] = {{0,4,365}, {3,2,217}, {1,2,92}},
    [6] = {{5,4,365}, {3,2,217}, {1,0,92}},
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

void sj_parcel_init(sj_game_t *g)
{
    g->mail.parcel=(sj_parcel_t){.x=SJ_MAIL_FIRST+5*SJ_MAIL_STEP, .mode=SJ_BOX_WAIT};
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

static void drop(sj_parcel_t *box)
{
    box->mode=SJ_BOX_DROP;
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
        if (!box->gate && top->x<=UNIT(crew->bar)) return;
        box->mode=SJ_BOX_CARRY;
    }
    box->x=top->x/SJ_SUB;
    if (stacked(g,*crew)) box->mode=SJ_BOX_CARRY;
    else if (base->contact==SJ_GROUND && top->contact==SJ_AIR &&
             (box->mode==SJ_BOX_AIR || top->vy<0)) box->mode=SJ_BOX_AIR;
    else {
        drop(box);
        return;
    }
    if (!box->gate && top->x<=UNIT(crew->bar)) {
        if (box->mode!=SJ_BOX_AIR || top->y>UNIT(BAR_TOP)) {
            drop(box);
            return;
        }
        box->gate=1;
    }
    if (box->mode==SJ_BOX_CARRY && box->gate) handoff(g,crew);
}
