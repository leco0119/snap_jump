// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "include/app_game.h"
#include "include/works.h"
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

enum { SJ_GRAVITY=5 };
void sj_motion(sj_game_t *game);
/* Register an actual hazard contact after motion. Multiple seats on the
 * same tick share a single full-room reset, including in practice. */
void sj_factory_hit(sj_game_t *game,unsigned seat);
/* World pixels, including the outermost visible tooth. */
bool sj_touches_gear(const sj_player_t *player,int x,int y,int radius);
/* Shared crate contacts. Edge is a worker centre in pixels. Distances
 * in shift are nonnegative subpixels, propagated in the signed direction. */
unsigned sj_pushers(const sj_game_t *game,int edge,int side);
void sj_push_line(sj_game_t *game,int side,int shift[SJ_MAX]);
void sj_factory_step(sj_game_t *game);
void sj_factory_bounds(const sj_game_t *game, const sj_player_t *p, int *left, int *right);
sj_contact_t sj_factory_floor(const sj_game_t *game, const sj_player_t *p, int *y);
void sj_mine_step(sj_game_t *game);
void sj_mine_checkpoint(sj_game_t *game, unsigned section);
void sj_room(sj_game_t *game);
void sj_meadow_retry(sj_game_t *game, unsigned stage);
sj_contact_t sj_meadow_floor(const sj_game_t *game, const sj_player_t *p, int *y);
void sj_mail_init(sj_game_t *game);
void sj_mail_keys(sj_game_t *game, unsigned seat, unsigned mask);
void sj_mail_step(sj_game_t *game);
void sj_parcel_init(sj_game_t *game);
void sj_reel_step(sj_game_t *game);
bool sj_parcel_motion(sj_game_t *game, unsigned seat);
void sj_parcel_step(sj_game_t *game);
int sj_boundary(const sj_game_t *game, const sj_player_t *p);
