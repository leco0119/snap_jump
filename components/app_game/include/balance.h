// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game.h"

enum {
    SJ_BAL_RETURN, SJ_BAL_BOARD, SJ_BAL_STERN, SJ_BAL_BOW, SJ_BAL_DOCK,
    SJ_BAL_LEVEL=16, SJ_BAL_RAIL=10, SJ_BAL_SLOT=20,
    SJ_BAL_LOG_Y=370, SJ_BAL_LOG_R=19, SJ_BAL_DRAFT=25,
    SJ_BAL_AXIS=SJ_BAL_LOG_Y-SJ_BAL_LOG_R-SJ_BAL_DRAFT+1,
    SJ_BAL_TOP=SJ_BAL_AXIS-105, SJ_BAL_STOMP=48
};

/* Even six players fit on the stern with the keel slot clear. */
static inline int sj_balance_wing(const sj_game_t *g)
{
    int needed=(int)g->count*SJ_BODY/2-7;
    return needed<56 ? 56 : needed;
}

/* The pick-up ramp grows off the stern as the original hull comes back.
 * There is room for a full row before the two side wings open. */
static inline int sj_balance_width(const sj_game_t *g)
{
    int row=(int)g->count*SJ_BODY+14;
    if (row<SJ_BOAT+SJ_BODY) row=SJ_BOAT+SJ_BODY;
    const sj_meadow_t *r=&g->meadow;
    if (r->phase==SJ_BAL_RETURN)
        return SJ_BOAT+(row-SJ_BOAT)*(SJ_STROKE-(int)r->travel)/SJ_STROKE;
    int open=r->phase==SJ_BAL_BOARD ? (int)r->timer : 2*SJ_BAL_LEVEL;
    return row+2*sj_balance_wing(g)*open/(2*SJ_BAL_LEVEL);
}

static inline int sj_balance_x(const sj_game_t *g)
{
    const sj_meadow_t *r=&g->meadow;
    if (r->phase==SJ_BAL_RETURN) return SJ_PIER+(int)r->travel;
    int wing=sj_balance_wing(g);
    if (r->phase==SJ_BAL_BOARD) return SJ_PIER-wing*(int)r->timer/(2*SJ_BAL_LEVEL);
    int start=SJ_PIER-wing, end=SJ_DOCK+24-sj_balance_width(g);
    return start+(end-start)*(int)r->travel/(2*SJ_STROKE);
}

static inline int sj_balance_mid(const sj_game_t *g)
{
    return sj_balance_x(g)+sj_balance_width(g)/2;
}

static inline bool sj_balance_fork(const sj_game_t *g)
{
    const sj_meadow_t *r=&g->meadow;
    return g->level==SJ_RELAY && r->stage==2 && r->hook==SJ_TEAL &&
           r->phase==SJ_BAL_BOW && r->travel==SJ_STROKE;
}

/* A held jump rises by 120+115+...+5 subpixels. Compare the height of
 * the boots with the cap, independent of steering or other hats. */
static inline int sj_balance_peak(const sj_player_t *p)
{
    return p->y/SJ_SUB-(120*25/2)/SJ_SUB;
}

static inline int sj_balance_left(const sj_game_t *g,const sj_player_t *p)
{
    const sj_meadow_t *r=&g->meadow;
    if (sj_balance_fork(g) && p->y>SJ_BAL_TOP*SJ_SUB && p->x>sj_balance_mid(g)*SJ_SUB)
        return (sj_balance_mid(g)+SJ_BAL_SLOT)*SJ_SUB;
    if (r->phase==SJ_BAL_RETURN) {
        if (!(r->team&(1u<<(p-g->players)))) return SJ_EDGE*SJ_SUB;
        return SJ_SUB*(sj_balance_x(g)+SJ_BODY*(SJ_STROKE-(int)r->travel)/SJ_STROKE);
    }
    if (r->phase==SJ_BAL_BOARD && !r->timer) return SJ_EDGE*SJ_SUB;
    int rail=r->phase==SJ_BAL_BOARD ? (int)r->timer*SJ_BAL_RAIL/(2*SJ_BAL_LEVEL) : SJ_BAL_RAIL;
    return SJ_SUB*(sj_balance_x(g)+rail);
}

static inline int sj_balance_log(const sj_game_t *g)
{
    int half=sj_balance_width(g)/2;
    int roll=g->meadow.phase<SJ_BAL_STERN ? 0 : (int)g->meadow.travel;
    return sj_balance_x(g)+half+(half+25)*(SJ_STROKE-roll)/SJ_STROKE;
}

/* Half a roll puts the log directly under the keel. Tilt around its
 * contact point, blending back to water level when it clears either end. */
static inline int sj_balance_y(const sj_game_t *g,int x)
{
    const sj_meadow_t *r=&g->meadow;
    if (r->phase<SJ_BAL_STERN) return SJ_LOW;
    int half=sj_balance_width(g)/2, mid=sj_balance_x(g)+half;
    int tilt=((int)r->timer-SJ_BAL_LEVEL)*20/SJ_BAL_LEVEL;
    int at=(int)r->travel;
    if (at>SJ_STROKE) at=2*SJ_STROKE-at;
    int pivot=SJ_BAL_AXIS;
    int y=pivot-(sj_balance_log(g)-mid)*tilt/half;
    if (y<pivot) y=pivot; /* Buoyancy limits a slip in the wrong direction. */
    if (at<24) y=SJ_LOW+(y-SJ_LOW)*at/24;
    y+=(x-mid)*tilt/half;
    if (at<=SJ_STROKE-12) return y;
    /* The hull pitches farther as the log beds into the central slot.
     * Blend the two contact heights so unloading the pivot cannot cause
     * a vertical snap on the first frame after the last landing. */
    int dy=(x-mid)*((int)r->timer-SJ_BAL_LEVEL)*11/512;
    int cap=g->count==SJ_MAX ? 17 : 36;
    int rocked=pivot+(dy>cap ? cap : dy< -cap ? -cap : dy);
    return rocked+(y-rocked)*(SJ_STROKE-at)/12;
}

/* At two seats one player at an end and one at the midpoint are short
 * of the mark. At six seats a row fits with space to spare; hats help. */
static inline int sj_balance_target(const sj_game_t *g)
{
    return g->count==2 ? 44 : 32;
}

static inline int sj_balance_weight(const sj_game_t *g)
{
    int sum=0, mid=sj_balance_x(g)+sj_balance_width(g)/2;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        while (p->support>=0) p=&g->players[p->support];
        if (p->contact==SJ_BRIDGE) sum+=p->x-mid*SJ_SUB;
    }
    return sum/((int)g->count*SJ_SUB);
}
