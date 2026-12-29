// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "include/app_game.h"
#define UNIT(n) ((n) * SJ_SUB)
#define BIT(i) (1u << (i))

static inline int limit(int a, int lo, int hi)
{
    return a < lo ? lo : (a > hi ? hi : a);
}
static inline unsigned squad(const sj_game_t *g)
{
    return BIT(g->count)-1;
}
static inline int turf(int x)
{
    return SJ_FLOOR-limit(x-SJ_SLOPE,0,SJ_LEAP-SJ_SLOPE)/3;
}

void sj_motion(sj_game_t *game);
void sj_room(sj_game_t *game);
int sj_boundary(const sj_game_t *game, const sj_player_t *p);
