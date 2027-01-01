// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game.h"

enum {
    SJ_WINCH_LAND, SJ_WINCH_REWIND, SJ_WINCH_BOARD, SJ_WINCH_HOOK,
    SJ_WINCH_SLIDE, SJ_WINCH_CATCH, SJ_WINCH_HOME, SJ_WINCH_EXIT
};
enum {
    SJ_WINCH_END=2*SJ_STROKE, SJ_WINCH_TICKS=60,
    SJ_WINCH_FIRST=36, SJ_WINCH_LAST=132, SJ_WINCH_WINDOW=9,
    SJ_WINCH_STOP=54, SJ_WINCH_GATE=SJ_PIER+SJ_BOAT+SJ_WINCH_STOP+6,
    SJ_WINCH_HAND=262, SJ_WINCH_RISE=68
};

static inline int sj_winch_deck(const sj_game_t *g)
{
    /* The bow rides up the landing ramp at the left pier. */
    int t=(int)g->meadow.travel;
    return SJ_LOW-(t<32 ? (32-t)/2 : 0);
}

static inline int sj_winch_target(const sj_game_t *g)
{
    if (g->meadow.phase<SJ_WINCH_SLIDE) return SJ_WINCH_FIRST;
    if (g->meadow.phase>SJ_WINCH_SLIDE) return SJ_WINCH_LAST;
    return SJ_WINCH_FIRST+(int)g->meadow.timer*(SJ_WINCH_LAST-SJ_WINCH_FIRST)/SJ_WINCH_TICKS;
}

static inline bool sj_winch_aligned(const sj_game_t *g)
{
    int d=(int)g->meadow.travel-sj_winch_target(g);
    return d>=-SJ_WINCH_WINDOW && d<=SJ_WINCH_WINDOW;
}

static inline int sj_winch_direction(const sj_game_t *g)
{
    const sj_meadow_t *r=&g->meadow;
    if (r->phase==SJ_WINCH_REWIND) return -1;
    if (r->phase==SJ_WINCH_HOME) return 1;
    if (r->phase!=SJ_WINCH_HOOK && r->phase!=SJ_WINCH_CATCH) return 0;
    if (sj_winch_aligned(g)) return 0;
    return sj_winch_target(g)<(int)r->travel ? -1 : 1;
}

/* One length of line per operator. At a splice, the requested direction
 * determines which of the two adjacent operators can pull away. */
static inline unsigned sj_winch_driver(const sj_game_t *g,int direction)
{
    unsigned t=g->meadow.travel, mask=g->meadow.team;
    if (t && (direction<0 || t>=SJ_WINCH_END)) --t;
    unsigned rank=t*sj_total(mask)/SJ_WINCH_END;
    for (unsigned i=0;i<g->count;++i) {
        if (!(mask&(1u<<i))) continue;
        if (!rank) return i;
        --rank;
    }
    return 0;
}
