// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* World coordinates in pixels. Player positions refer to the middle of the feet. */
enum {
    SJ_MIN = 2, SJ_MAX = 6, SJ_HZ = 60, SJ_SIZE = 480, SJ_WIDTH = 692,
    SJ_WALL = 222, SJ_BASE_MIN = 177, SJ_FLOOR = 364, SJ_TOP = 238,
    SJ_STEP = 301, SJ_STEP_X = 145, SJ_HAT = 51, SJ_BODY = 30,
    SJ_PLATE_L = 237, SJ_PLATE_R = 444, SJ_EXIT = 470, SJ_EDGE = 20,
    SJ_CHARGE = 12, SJ_LIFT = 22, SJ_SUB = 16,
    SJ_LEFT = 1, SJ_RIGHT = 2, SJ_JUMP = 4,
    SJ_CREEK = 210, SJ_BANK = 266, SJ_SLOPE = 424, SJ_LEAP = 520, SJ_BELL = 596,
    SJ_RISE = 32, SJ_LOW = 342, SJ_HIGH = 216, SJ_LEDGE = 54, SJ_DECK_END = 504,
    SJ_NEAR = 112, SJ_LIP = 206, SJ_WEST = 210, SJ_EAST = 336,
    SJ_FAR = 350, SJ_GATE = 452, SJ_SPAN = 21, SJ_WATER = 395, SJ_RETRY = 48
};
typedef enum { SJ_MEADOW=1, SJ_SHOULDER_ROOM, SJ_RELAY, SJ_MILL } sj_level_t;
typedef enum { SJ_AIR, SJ_GROUND, SJ_SHOULDER, SJ_STAIR, SJ_HILL, SJ_BRIDGE, SJ_DECK } sj_contact_t;

typedef struct {
    int x, y, vx, vy; /* 1/SJ_SUB pixel, velocity per tick */
    sj_contact_t contact;
    int support;      /* Player index or -1 */
    int face;         /* -1 left, +1 right */
    unsigned keys, queued, grace, still, landing, takeoff, splash;
    bool short_jump;
} sj_player_t;

typedef struct {
    sj_player_t players[SJ_MAX];
    unsigned count, active, bases, plate, ready;
    unsigned charge, lift, celebration;
    unsigned level, far, bridge, deck, bells, crossed, wet, upper, crew;
    unsigned falling, retry;
    int camera, width, exit;
    uint32_t tick, elapsed;
    bool paused, won;
} sj_game_t;

/* One owner per instance. All calls run on that owner's loop. */
void sj_start(sj_game_t *game, unsigned count, unsigned level);
void sj_keys(sj_game_t *game, unsigned seat, unsigned mask);
void sj_pause(sj_game_t *game, bool pause);
void sj_update(sj_game_t *game);
unsigned sj_total(unsigned mask);
uint32_t sj_hash(const sj_game_t *game);
#ifdef __cplusplus
}
#endif
