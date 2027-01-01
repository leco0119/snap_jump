// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stddef.h>
#include "../../app_game/include/app_game.h"

/* The spring reaches well above the letter rack. Leave the two thumb
 * zones clear at its apex, with the same aim point for tapping the rider. */
static inline int sj_screen_feet(const sj_game_t *g,unsigned seat)
{
    int feet=g->players[seat].y/SJ_SUB-g->factory.camera_y;
    if (g->level==SJ_MAIL_LINE && (g->mail.launched&(1u<<seat)) && feet<222)
        feet+=(222-feet)/2;
    return feet;
}

void sj_paint(const sj_game_t *game, unsigned focus, uint16_t *pixels, size_t stride,
              bool walkthrough, bool personal);
