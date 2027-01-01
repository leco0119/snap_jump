// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game.h"

/* Native rooms after the loading bay. Simulation and practice read the
 * same immutable table. Only the selected room owns game->works. */
typedef struct {
    void (*init)(sj_game_t *);
    void (*step)(sj_game_t *);
    void (*bounds)(const sj_game_t *,const sj_player_t *,int *,int *);
    sj_contact_t (*floor)(const sj_game_t *,const sj_player_t *,int *);
    unsigned (*keys)(const sj_game_t *,unsigned);
} sj_works_room_t;

/* Requires SJ_SWITCH <= level <= SJ_FREIGHT. */
const sj_works_room_t *sj_works_room(const sj_game_t *game);
void sj_works_camera(sj_game_t *game,int focus_x,int focus_y,int height);
/* True for a rider above a pedal that requires separate feet, never cargo. */
bool sj_stacked_on_pad(const sj_game_t *game,unsigned seat);

void sj_switch_init(sj_game_t *game);
void sj_switch_step(sj_game_t *game);
void sj_switch_bounds(const sj_game_t *game,const sj_player_t *p,int *left,int *right);
sj_contact_t sj_switch_floor(const sj_game_t *game,const sj_player_t *p,int *y);
unsigned sj_switch_keys(const sj_game_t *game,unsigned seat);

void sj_brake_init(sj_game_t *game);
void sj_brake_step(sj_game_t *game);
void sj_brake_bounds(const sj_game_t *game,const sj_player_t *p,int *left,int *right);
sj_contact_t sj_brake_floor(const sj_game_t *game,const sj_player_t *p,int *y);
unsigned sj_brake_keys(const sj_game_t *game,unsigned seat);

void sj_freight_init(sj_game_t *game);
void sj_freight_step(sj_game_t *game);
void sj_freight_bounds(const sj_game_t *game,const sj_player_t *p,int *left,int *right);
sj_contact_t sj_freight_floor(const sj_game_t *game,const sj_player_t *p,int *y);
unsigned sj_freight_keys(const sj_game_t *game,unsigned seat);
