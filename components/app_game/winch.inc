// SPDX-License-Identifier: Apache-2.0
#include "include/winch.h"

/* Gold bell. Only a water retry places the players. The first crossing
 * keeps the bell striker's position, the waiting group and all hat IDs. */
static void winch_start(sj_game_t *g)
{
    int deck=SJ_PIER+SJ_STROKE+SJ_BOAT-16, shore=SJ_PIER-16;
    g->meadow.travel=SJ_STROKE;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        if (g->meadow.team&BIT(i)) {
            p->x=UNIT(deck);
            p->contact=SJ_BRIDGE;
            deck-=SJ_BODY;
        } else {
            p->x=UNIT(shore);
            shore-=SJ_BODY;
        }
    }
}

static int winch_edge(const sj_game_t *g,const sj_player_t *p)
{
    bool crew=(g->meadow.team&BIT(p-g->players))!=0;
    if (crew && g->meadow.phase!=SJ_WINCH_LAND) return SJ_SIZE-SJ_EDGE;
    if (!crew && g->meadow.phase<SJ_WINCH_BOARD) return SJ_PIER;
    if (!crew && g->meadow.phase!=SJ_WINCH_BOARD) return SJ_SIZE-SJ_EDGE;
    int edge=SJ_SIZE-SJ_EDGE;
    unsigned parked=g->far;
    if (!crew) {
        /* A raised gunwale at the left stop. Walking into it is safe. */
        if (p->x<=UNIT(SJ_PIER) && p->y>UNIT(sj_winch_deck(g))) return SJ_PIER;
        int count=(int)g->count-(int)sj_total(g->meadow.team);
        edge=SJ_PIER+SJ_BOAT/2+SJ_BODY/2*(count-1);
        parked=g->bases;
    }
    /* A running jump should fill the next open slot, not mantle the
     * player already waiting at the bow or winch. */
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *q=&g->players[i];
        if ((parked&BIT(i)) && q->x>p->x && q->x/SJ_SUB-SJ_BODY<edge)
            edge=q->x/SJ_SUB-SJ_BODY;
    }
    return edge;
}

static sj_contact_t winch_floor(const sj_game_t *g,const sj_player_t *p,int *y)
{
    *y=UNIT(SJ_LOW);
    if (p->x<=UNIT(SJ_PIER)) return SJ_GROUND;
    if (p->x>=UNIT(SJ_DOCK)) {
        if (g->meadow.phase!=SJ_WINCH_LAND && (g->meadow.team&BIT(p-g->players)))
            *y-=UNIT(SJ_WINCH_RISE);
        return SJ_HILL;
    }
    int x=SJ_PIER+(int)g->meadow.travel;
    if (p->x<UNIT(x) || p->x>UNIT(x+SJ_BOAT)) return SJ_AIR;
    *y=UNIT(sj_winch_deck(g));
    return SJ_BRIDGE;
}

/* Free walking on each landing. The winch crew hold their posts while
 * passengers board or leave. Keep raw held keys for local seat switching. */
static void winch_walk(sj_game_t *g,unsigned walkers)
{
    unsigned keys[SJ_MAX];
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        keys[i]=p->keys;
        if (!(walkers&BIT(i))) {
            p->keys=p->queued=0;
            p->vx=0;
        }
    }
    sj_motion(g);
    for (unsigned i=0;i<g->count;++i) g->players[i].keys=keys[i];
}

static void winch_land(sj_game_t *g)
{
    sj_meadow_t *r=&g->meadow;
    if (r->travel<SJ_WINCH_END) {
        int dx=limit(SJ_WINCH_END-(int)r->travel,0,2);
        r->travel+=dx;
        for (unsigned i=0;i<g->count;++i) {
            sj_player_t *p=&g->players[i];
            if (r->team&BIT(i)) p->x+=UNIT(dx);
            p->vx=0;
            p->queued=0;
            if (p->landing) --p->landing;
        }
        return;
    }
    winch_walk(g,r->team);
    int first=SJ_SIZE-SJ_EDGE-SJ_BODY*((int)sj_total(r->team)-1);
    g->far=0;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        if (p->contact==SJ_HILL && p->x>=UNIT(first)) g->far|=BIT(i);
    }
    if (g->far==r->team) r->phase=SJ_WINCH_REWIND;
}

static void winch_board(sj_game_t *g,unsigned riders)
{
    winch_walk(g,riders);
    int first=SJ_PIER+SJ_BOAT/2-SJ_BODY/2*((int)sj_total(riders)-1);
    g->bases=0;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        if (p->contact==SJ_BRIDGE && p->x>=UNIT(first)) g->bases|=BIT(i);
    }
    if (g->bases==riders) g->meadow.phase=SJ_WINCH_HOOK;
}

/* A one-pixel step never skips a splice. Each operator can wind either
 * way on their own length, and letting go brakes the boat immediately. */
static int winch_turn(sj_game_t *g)
{
    sj_player_t *l=&g->players[sj_winch_driver(g,-1)];
    sj_player_t *r=&g->players[sj_winch_driver(g,1)];
    int d=!!(r->keys&SJ_RIGHT)-!!(l->keys&SJ_LEFT);
    int t=(int)g->meadow.travel;
    int end=g->meadow.phase==SJ_WINCH_HOOK ? SJ_WINCH_STOP : SJ_WINCH_END;
    g->meadow.travel=limit(t+d,0,end);
    if (d) (d<0 ? l : r)->face=d;
    return (int)g->meadow.travel-t;
}

/* Each passenger has a separate vertical lane once the skiff departs.
 * The first hand on the rail pins the skiff; the others can take turns.
 * The same rule applies to the first pair of boots safely back on deck. */
static void winch_move(sj_game_t *g,int dx)
{
    for (unsigned i=0;i<g->count;++i) {
        if (!(g->bases&BIT(i))) continue;
        sj_player_t *p=&g->players[i];
        p->x+=UNIT(dx);
        if (p->contact==SJ_BRIDGE) p->y=UNIT(sj_winch_deck(g));
    }
}

static void winch_center(sj_game_t *g)
{
    int dx=sj_winch_target(g)-(int)g->meadow.travel;
    g->meadow.travel=sj_winch_target(g);
    winch_move(g,dx);
}

static void winch_hook(sj_game_t *g,unsigned riders)
{
    if (!g->plate) winch_move(g,winch_turn(g));
    for (unsigned i=0;i<g->count;++i) {
        if (!(g->bases&BIT(i))) continue;
        sj_player_t *p=&g->players[i];
        if (p->contact==SJ_BRIDGE) {
            if (!p->queued) continue;
            p->contact=SJ_AIR;
            p->vy=-125;
            p->landing=0;
        }
        p->vy+=5;
        p->y+=p->vy;
        if (p->vy<0 && p->y<=UNIT(SJ_WINCH_HAND) && sj_winch_aligned(g)) {
            winch_center(g);
            g->plate|=BIT(i);
            g->bases&=~BIT(i);
            p->y=UNIT(SJ_WINCH_HAND);
            p->vy=0;
        } else if (p->y>=UNIT(sj_winch_deck(g))) {
            p->y=UNIT(sj_winch_deck(g));
            p->vy=0;
            p->contact=SJ_BRIDGE;
            p->landing=SJ_LANDING_TICKS;
            g->charge=SJ_CHARGE;
        }
    }
    if (g->plate==riders) g->meadow.phase=SJ_WINCH_SLIDE;
}

static void winch_slide(sj_game_t *g)
{
    int previous=sj_winch_target(g);
    ++g->meadow.timer;
    int dx=sj_winch_target(g)-previous;
    for (unsigned i=0;i<g->count;++i)
        if (g->plate&BIT(i)) g->players[i].x+=UNIT(dx);
    if (g->meadow.timer==SJ_WINCH_TICKS) {
        g->meadow.timer=0;
        g->meadow.phase=SJ_WINCH_CATCH;
    }
}

static void winch_catch(sj_game_t *g)
{
    if (!g->bases) winch_turn(g);
    for (unsigned i=0;i<g->count;++i) {
        if (!(g->plate&BIT(i))) continue;
        sj_player_t *p=&g->players[i];
        if (!p->vy && !p->queued) continue;
        p->vy+=5;
        p->y+=p->vy;
        if (p->vy<0 && p->y<=UNIT(SJ_WINCH_HAND)) {
            p->y=UNIT(SJ_WINCH_HAND);
            p->vy=0;
        } else if (p->y>=UNIT(SJ_LOW)) {
            if (!sj_winch_aligned(g)) {
                /* Elastic safety line returns this passenger to their own
                 * ring. The operator can reverse without a room reset. */
                p->y=UNIT(SJ_LOW);
                p->vy=-125;
                g->charge=SJ_CHARGE;
                continue;
            }
            winch_center(g);
            g->plate&=~BIT(i);
            g->bases|=BIT(i);
            p->y=UNIT(SJ_LOW);
            p->vy=0;
            p->contact=SJ_BRIDGE;
            p->landing=SJ_LANDING_TICKS;
        }
    }
    if (!g->plate) g->meadow.phase=SJ_WINCH_HOME;
}

static void winch_step(sj_game_t *g)
{
    sj_meadow_t *r=&g->meadow;
    unsigned riders=squad(g)^r->team;
    if (r->phase==SJ_WINCH_LAND) {
        winch_land(g);
        return;
    }
    if (r->phase==SJ_WINCH_BOARD) {
        winch_board(g,riders);
        return;
    }
    if (r->phase==SJ_WINCH_EXIT) {
        winch_walk(g,riders);
        g->ready=r->team;
        for (unsigned i=0;i<g->count;++i)
            if (g->players[i].contact==SJ_HILL) g->ready|=BIT(i);
        g->won=g->ready==squad(g);
        return;
    }
    if (g->charge) --g->charge;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        p->vx=0;
        if (p->landing) --p->landing;
        if (r->team&BIT(i)) {
            int top=SJ_LOW-SJ_WINCH_RISE;
            if (p->y>UNIT(top)) p->y-=UNIT(2);
        }
    }
    switch (r->phase) {
    case SJ_WINCH_REWIND:
        winch_turn(g);
        if (!r->travel) r->phase=SJ_WINCH_BOARD;
        break;
    case SJ_WINCH_HOOK:
        winch_hook(g,riders);
        break;
    case SJ_WINCH_SLIDE:
        winch_slide(g);
        break;
    case SJ_WINCH_CATCH:
        winch_catch(g);
        break;
    case SJ_WINCH_HOME:
        winch_move(g,winch_turn(g));
        if (r->travel==SJ_WINCH_END) {
            r->phase=SJ_WINCH_EXIT;
            g->lift=SJ_LIFT;
        }
        break;
    }
    for (unsigned i=0;i<g->count;++i) g->players[i].queued=0;
}
