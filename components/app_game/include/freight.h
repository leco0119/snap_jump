// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game.h"

/* The counterweight takes the whole gang to the sorting floor. The small
 * passenger car then makes two trips, powered from opposite ends. */
enum {
    FR_LOAD, FR_ENGINE, FR_SORT, FR_OUT, FR_RETURN, FR_PICKUP, FR_ROOF
};
enum {
    FR_WIDTH=1032, FR_HEIGHT=1076, FR_LOW=950, FR_MID=690, FR_HIGH=464,
    FR_ENGINE_RISE=FR_LOW-FR_MID, FR_RISE=FR_MID-FR_HIGH,
    FR_CRATE=54, FR_GAP=(FR_CRATE+SJ_BODY)/2, FR_START=252, FR_SLOT=690,
    FR_BAY=400, FR_END=916, FR_GUARD=222, FR_PEDAL_END=308, FR_GEAR=380,
    FR_LEDGE=FR_MID-48, FR_EDGE=330, FR_EXIT=555, FR_ROOF_PAD=575, FR_GATE=650,
    FR_TOOTH_X=(FR_EDGE+FR_GEAR)/2, FR_TOOTH_Y=FR_MID+1, FR_TOOTH_R=24,
    FR_PIT_R=28, FR_PIT=FR_MID+80, FR_TEETH=13,
    FR_PIT_X=FR_GUARD-8, FR_FOLD=1, FR_LEAP_LEFT=454, FR_LEAP_RIGHT=268,
    FR_BOARD=462,
    FR_FIRST=678, FR_SECOND=813, FR_STEP=66, FR_FINISH=832,
    FR_TOP=FR_HIGH-2*FR_STEP
};

/* Exposed rollers are shared between the collision and rendering paths. */
static inline int fr_pit_height(unsigned stage)
{
    return stage==FR_ENGINE ? FR_LOW+58 : stage==FR_ROOF ? FR_HIGH+80 : FR_PIT;
}

static inline int fr_pit_start(unsigned stage)
{
    return stage==FR_ENGINE || stage==FR_ROOF ? FR_PIT_R : FR_PIT_X;
}

static inline int fr_pit_count(unsigned stage)
{
    return stage==FR_ENGINE || stage==FR_ROOF ? 7 : FR_TEETH;
}

/* Show the actual left landing, not the suggested crew or just the
 * pressed shoes. Include hats on shoulders and guards jumping in place.
 * A passenger hopping in the shaft has not gone back downstairs. */
static inline unsigned fr_waiting(const sj_game_t *g)
{
    if (g->works.stage<FR_SORT || g->works.stage>=FR_ROOF) return 0;
    unsigned mask=0;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        if (p->x<FR_GEAR*SJ_SUB && p->y<=FR_LEDGE*SJ_SUB) mask|=1u<<i;
    }
    return mask;
}
