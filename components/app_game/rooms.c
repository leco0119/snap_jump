// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include <stdlib.h>

int sj_boundary(const sj_game_t *g, const sj_player_t *p)
{
    int edge=g->camera+SJ_SIZE-SJ_EDGE;
    if (g->level==SJ_SHOULDER_ROOM) {
        if (p->y>UNIT(SJ_TOP)) return SJ_LIP;
        if (g->lift!=SJ_LIFT) return SJ_PLATE_R;
    }
    if ((g->level==SJ_RELAY || g->level==SJ_MILL) && g->lift!=SJ_LIFT) {
        /* Only the visible gates block motion. Riverbanks end underfoot. */
        if (g->level==SJ_MILL && p->y<=UNIT(SJ_HIGH+SJ_HAT) && p->x/SJ_SUB<=SJ_WEST)
            return SJ_WEST;
        return SJ_GATE;
    }
    return edge;
}

/* An invalid crossing (carried without a personal jump) is not a death. */
static void recover(sj_game_t *g, unsigned seat, bool second)
{
    sj_player_t *p=&g->players[seat];
    int start=second ? SJ_LEAP-42 : SJ_CREEK-42;
    int left=second ? SJ_BANK+12 : SJ_EDGE;
    if (left<g->camera+SJ_EDGE) left=g->camera+SJ_EDGE;
    if (start<left) start=left;
    for (int row=0; row<=SJ_MAX; ++row) {
        for (int x=start; x>=left; x-=3) {
            int y=turf(x)-row*SJ_HAT;
            bool free=true;
            for (unsigned j=0; j<g->count; ++j) {
                const sj_player_t *q=&g->players[j];
                if (seat!=j && abs(q->x-UNIT(x))<UNIT(SJ_BODY) && abs(q->y-UNIT(y))<UNIT(SJ_HAT))
                    free=false;
            }
            if (!free) continue;
            p->x=UNIT(x);
            p->y=UNIT(y);
            p->vx=p->vy=0;
            p->splash=38;
            p->queued=p->grace=p->takeoff=0;
            p->contact=row ? SJ_AIR : SJ_GROUND;
            p->support=-1;
            return;
        }
    }
}

/* Motion resolves supports from bottom to top. Each rider has exactly one
 * support, so even a rider straddling two hats contributes only once. */
static const sj_player_t *stack_base(const sj_game_t *g, const sj_player_t *p)
{
    while (p->support>=0) p=&g->players[p->support];
    return p;
}

static void stream(sj_game_t *g, unsigned i)
{
    sj_player_t *p=&g->players[i];
    int x=p->x/SJ_SUB;
    /* Landing on a crowded far bank is still a personal jump if the
     * traveller launched from land and the entire stack is now ashore. */
    const sj_player_t *base=stack_base(g,p);
    int edge=p->takeoff==1 ? SJ_BANK : SJ_BELL;
    bool on_bank=p->contact==SJ_SHOULDER && p->takeoff && x>=edge
        && base->x>=UNIT(edge) && (base->contact==SJ_GROUND || base->contact==SJ_HILL);
    if (p->contact==SJ_HILL || p->contact==SJ_GROUND || on_bank) {
        if (x>=SJ_BANK && !(g->crossed&BIT(i))) {
            if (p->takeoff==1) g->crossed|=BIT(i);
            else recover(g,i,false);
        }
        if (p->x>=UNIT(SJ_BELL) && !(g->bells&BIT(i))) {
            if (p->takeoff==2 && (g->crossed&BIT(i))) g->bells|=BIT(i);
            else recover(g,i,true);
        }
        p->takeoff=0;
    } else if (p->contact==SJ_SHOULDER && p->takeoff) {
        p->takeoff=0;
    }
}

/* Only weight plates inherit the bottom player's footprint. Contact-only
 * triggers always use the individual player's own position and surface. */
static void weigh(sj_game_t *g, const sj_player_t *base, unsigned bit)
{
    int x=base->x/SJ_SUB;
    if (g->level==SJ_SHOULDER_ROOM) {
        if (base->contact==SJ_HILL && x>=SJ_PLATE_L && x<=SJ_PLATE_R) g->plate|=bit;
        return;
    }
    if (base->contact==SJ_HILL && x>=SJ_FAR && x<=SJ_GATE) g->far|=bit;
    if (g->level==SJ_RELAY) {
        if (base->contact==SJ_GROUND && x>=SJ_NEAR) g->plate|=bit;
    } else if (base->contact==SJ_DECK && x>=SJ_LEDGE && x<=SJ_WEST) {
        g->plate|=bit;
    }
}

static unsigned stationary(const sj_game_t *g, unsigned mask)
{
    for (unsigned i=0; i<g->count; ++i) {
        if (!(mask&BIT(i))) continue;
        /* A passenger's velocity is relative to the player below. */
        const sj_player_t *p=&g->players[i];
        while (!p->vx && p->support>=0) p=&g->players[p->support];
        if (p->vx) mask&=~BIT(i);
    }
    return mask;
}

static void latch(sj_game_t *g, bool held)
{
    if (g->lift) {
        if (g->lift<SJ_LIFT) ++g->lift;
    } else if (held) {
        if (++g->charge==SJ_CHARGE) {
            g->lift=g->level==SJ_SHOULDER_ROOM ? 1 : SJ_LIFT;
            if (g->level==SJ_MILL) g->crew=g->plate;
        }
    } else g->charge=0;
}

static void bridge(sj_game_t *g)
{
    unsigned guards=g->count/2;
    bool near=sj_total(g->plate)>=guards;
    bool far=sj_total(g->far)>=g->count-guards;
    if (g->level==SJ_RELAY) {
        /* Either bank can support the same span, even if the first
         * arrivals jumped across. Only the exit needs a steady hold. */
        g->bridge=(near || far) ? SJ_SPAN : 0;
        latch(g,sj_total(stationary(g,g->far))>=g->count-guards);
    } else {
        /* The mill has two distinct routes and a joint start. */
        unsigned holders=g->plate|g->far;
        latch(g,near && far && stationary(g,holders)==holders);
        g->bridge=near ? SJ_SPAN : 0;
        g->deck=(g->lift && far) ? SJ_SPAN : 0;
    }
    for (unsigned i=0; i<g->count; ++i) {
        sj_player_t *p=&g->players[i];
        int x=p->x/SJ_SUB;
        if (x<=SJ_WEST || x>=SJ_EAST) continue;
        if ((p->contact==SJ_BRIDGE && !g->bridge) ||
            (p->contact==SJ_DECK && !g->deck)) {
            /* Missing support is applied on the very same tick. A jump
             * started before the break stays a jump, not a forced fall. */
            g->falling|=BIT(i);
            p->support=-1;
            p->contact=SJ_AIR;
            p->keys=p->grace=p->queued=0;
            p->vx=0;
            p->vy=SJ_SUB;
        }
    }
}

static void splash(sj_game_t *g)
{
    if (g->level==SJ_SHOULDER_ROOM) return;
    for (unsigned i=0; i<g->count; ++i) {
        if (g->players[i].y>=UNIT(SJ_WATER)) g->wet|=BIT(i);
    }
    if (!g->wet) return;
    g->retry=SJ_RETRY;
    for (unsigned i=0; i<g->count; ++i) {
        g->players[i].keys=g->players[i].queued=0;
        g->players[i].vx=g->players[i].vy=0;
    }
}

void sj_room(sj_game_t *g)
{
    g->plate=g->far=g->ready=g->bases=g->wet=0;
    for (unsigned i=0; i<g->count; ++i) {
        sj_player_t *p=&g->players[i];
        unsigned bit=BIT(i);
        int x=p->x/SJ_SUB;
        if (g->level==SJ_MEADOW) stream(g,i);
        const sj_player_t *base=stack_base(g,p);
        if (g->level!=SJ_MEADOW) weigh(g,base,bit);
        if (g->level==SJ_SHOULDER_ROOM) {
            if (p->contact==SJ_GROUND && x>=SJ_BASE_MIN && p->still>=4) g->bases|=bit;
        } else if (g->level==SJ_MILL) {
            if (p->contact==SJ_GROUND && x>=SJ_LEDGE && p->still>=4) g->bases|=bit;
            if (g->lift==SJ_LIFT && (g->crew&bit) && x>=SJ_EAST &&
                base->contact==SJ_DECK && base->x>=UNIT(SJ_EAST)) g->upper|=bit;
        }
        if (p->x>=UNIT(g->exit) && base->contact==SJ_HILL && base->x>=UNIT(g->exit))
            g->ready|=bit;
    }
    if (g->level==SJ_MEADOW) {
        if (g->bells==squad(g)) g->lift=SJ_LIFT;
    } else if (g->level==SJ_SHOULDER_ROOM) {
        latch(g,sj_total(g->plate)>=g->count-1 && stationary(g,g->plate)==g->plate);
    } else bridge(g);
    splash(g);
    if (!g->retry && g->lift==SJ_LIFT && g->ready==squad(g) && g->crew==g->upper) {
        g->won=true;
        for (unsigned i=0; i<g->count; ++i) {
            g->players[i].keys=0;
            g->players[i].vx=0;
        }
    }
}
