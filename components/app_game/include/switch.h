// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game.h"

/* Distances along the route. Mirror x on the return journey. */
enum {
    SW_WIDTH=1052, SW_HEIGHT=636, SW_TOP=272, SW_BOTTOM=470,
    SW_OUT=312, SW_FIRST=384, SW_SECOND=628, SW_GAP=44, SW_TOE=9,
    SW_CUE=98, SW_LIVE=36,
    SW_SEND=194, SW_CATCH=688, SW_RECOVERY_WIDTH=72, SW_LOADER=857, SW_SWITCH=993,
    SW_BOARD=86, SW_FORK=869, SW_BIN=963, SW_START_Y=527, SW_FORK_Y=553,
    SW_CHUTE=593, SW_HALF=18, SW_CHARGE=36, SW_SWAP_TICKS=99,
    SW_CROSS_TICKS=44, SW_RETURN_TICKS=92,
    SW_MARGIN=SJ_BODY/2, SW_LIP=SW_MARGIN+5, SW_WIRE=58,
    SW_HOLD_OUT=10, SW_HOLD_BACK=18
};
enum { SW_WAIT, SW_RACE, SW_RETURN, SW_DOCK, SW_SWAP };

/* Room for three loaders after the last trench, entirely before the car. */
static inline int sw_launch_width(const sj_works_t *w)
{
    return w->misses ? SW_RECOVERY_WIDTH : SW_BOARD;
}

static inline int sw_end(bool lower)
{
    return lower?SW_LOADER:SW_SWITCH;
}

static inline unsigned sw_hold(const sj_works_t *w)
{
    return w->direction>0?SW_HOLD_OUT:SW_HOLD_BACK;
}

/* Which cabin the crew boarded stays fixed until the exchange completes. */
static inline int sw_height(const sj_works_t *w,bool lower)
{
    int dy=w->stage==SW_SWAP ? (int)w->timer*(SW_BOTTOM-SW_TOP)/SW_SWAP_TICKS : 0;
    return lower?SW_BOTTOM-dy:SW_TOP+dy;
}

static inline int sw_world(const sj_works_t *w, int x)
{
    return w->direction>0 ? x : SW_WIDTH-x;
}

static inline int sw_rail(int x)
{
    return SW_START_Y+(SW_FORK_Y-SW_START_Y)*(x-SW_SEND)/(SW_FORK-SW_SEND);
}

/* Centres in running order. Zero terminates the list for either lane. */
static inline int sw_gap(const sj_works_t *w, bool lower, int index)
{
    if (w->direction>0) return !lower && !index ? SW_OUT : 0;
    if (lower) return !index ? SW_SECOND : 0;
    return !index ? SW_FIRST : index==1 ? SW_SECOND : 0;
}

/* Position report only. Use the same subpixel lip as sj_switch_floor.
 * A second jump doesn't extinguish a hat, but walking back does. */
static inline unsigned sw_cleared(const sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    int lip=(sw_gap(w,false,0)+SW_GAP-SW_TOE)*SJ_SUB;
    unsigned mask=0;
    for (unsigned i=0;i<g->count;++i) {
        if (w->team&(1u<<i)) continue;
        int x=g->players[i].x;
        if ((w->direction>0 ? x : SW_WIDTH*SJ_SUB-x)>=lip) mask|=1u<<i;
    }
    return mask;
}
