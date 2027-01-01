// SPDX-License-Identifier: Apache-2.0
/* Bridge weight selects the first stroke. The crew then chooses a route
 * by jumping under one of two bells while the boat is at rest. */
#include "include/winch.h"
#include "include/balance.h"
#include "winch.inc"
#include "balance.inc"

enum { BOARD, OUTBOUND, AT_BELL, RUNG };

static void relay_start(sj_game_t *g)
{
    if (g->meadow.stage==2) {
        if (g->meadow.hook==SJ_GOLD) winch_start(g);
        else balance_start(g);
        return;
    }
    bool attached=g->meadow.hook!=0;
    int dock=88,helpers=188+(attached ? SJ_STROKE : 0);
    g->meadow.travel=attached ? SJ_STROKE : 0;
    if (attached) g->meadow.phase=RUNG;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        if (g->meadow.team&BIT(i)) {
            p->x=UNIT(helpers);
            p->contact=SJ_BRIDGE;
            helpers-=SJ_BODY;
        } else {
            p->x=UNIT(dock);
            dock-=SJ_BODY;
        }
    }
}

static void relay_connect(sj_game_t *g)
{
    sj_meadow_t *r=&g->meadow;
    ++r->stage;
    r->phase=r->timer=0;
    g->bridge=g->deck=g->charge=g->lift=0;
    g->ready=g->bases=g->far=g->plate=0;
    /* Both routes start at the same mooring. Keep keys and supports. */
    if (r->stage==2) return;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        p->x-=UNIT(g->camera);
        if (p->contact==SJ_HILL)
            p->contact=p->x/SJ_SUB<=SJ_PIER ? SJ_GROUND : SJ_BRIDGE;
    }
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *base=stack_base(g,&g->players[i]);
        if (base->contact==SJ_GROUND) g->plate|=BIT(i);
        else g->bases|=BIT(i);
    }
    g->camera=0;
    g->width=SJ_SIZE;
    g->exit=SJ_SCENE_EXIT;
}

static int relay_edge(const sj_game_t *g,const sj_player_t *p)
{
    const sj_meadow_t *r=&g->meadow;
    if (r->stage==2) return r->hook==SJ_GOLD ? winch_edge(g,p) : balance_edge(g,p);
    if (r->phase!=BOARD && !(r->team&BIT(p-g->players))) return SJ_PIER;
    return SJ_PIER+SJ_BOAT+(int)r->travel;
}

static sj_contact_t relay_floor(const sj_game_t *g,const sj_player_t *p,int *y)
{
    const sj_meadow_t *r=&g->meadow;
    if (r->stage==2) return r->hook==SJ_GOLD ? winch_floor(g,p,y) : balance_floor(g,p,y);
    *y=UNIT(SJ_LOW);
    if (p->x<=UNIT(SJ_PIER)) return SJ_GROUND;
    int start=SJ_PIER+(int)r->travel;
    return p->x>=UNIT(start) && p->x<=UNIT(start+SJ_BOAT) ? SJ_BRIDGE : SJ_AIR;
}

static void ferry_step(sj_game_t *g)
{
    sj_meadow_t *r=&g->meadow;
    unsigned shore=squad(g)^r->team;
    bool onboard=r->rig==SJ_TEAL;
    unsigned pump=onboard ? r->team : shore;
    bool strike=false;
    unsigned hits=0;
    if (r->timer) --r->timer;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        const sj_player_t *base=stack_base(g,p);
        if (base->contact==SJ_GROUND) g->plate|=BIT(i);
        if (p->contact!=SJ_AIR) {
            if ((pump&BIT(i)) && p->contact==(onboard ? SJ_BRIDGE : SJ_GROUND) &&
                p->landing==SJ_LANDING_TICKS && p->takeoff==r->rig) strike=true;
            p->takeoff=0;
        }
        if (base->contact==SJ_BRIDGE) g->bases|=BIT(i);
        if (r->phase==AT_BELL && !r->timer && (r->team&BIT(i)) && p->contact==SJ_AIR &&
            p->vy<0 && p->y<=UNIT(SJ_FERRY_BELL_Y+SJ_HAT)) {
            hits|=sj_bell_above(p);
        }
    }
    if (hits==(SJ_GOLD|SJ_TEAL)) r->timer=30; /* No seat-order tie break. */
    else if (hits) {
        r->hook=hits;
        r->phase=RUNG;
    }
    bool loaded=g->bases==r->team && g->plate==shore;
    if (!loaded) return;
    if (strike && r->phase==BOARD) r->phase=OUTBOUND;
    if (r->phase==OUTBOUND) {
        for (unsigned i=0;i<g->count;++i)
            if (g->bases&BIT(i)) g->players[i].x+=UNIT(2);
        r->travel+=2;
        if (r->travel==SJ_STROKE) r->phase=AT_BELL;
    } else if (r->phase==RUNG) g->won=true;
}

static void relay_step(sj_game_t *g)
{
    if (g->meadow.stage==1) {
        g->plate=g->far=g->bases=g->ready=0;
        ferry_step(g);
    } else if (g->meadow.hook==SJ_GOLD) winch_step(g);
    else balance_step(g);
    splash(g);
}
