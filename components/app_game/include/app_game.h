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
    SJ_FAR = 350, SJ_GATE = 452, SJ_SPAN = 21, SJ_WATER = 395, SJ_RETRY = 48,
    SJ_MAIL_FIRST = 55, SJ_MAIL_STEP = 74, SJ_MAIL_RADIUS = 14,
    SJ_NET_TICKS = 12, SJ_FLIGHT = 18, SJ_LETTERS = 3, SJ_SPRING_SPEED = 180
};
typedef enum {
    SJ_MEADOW=1, SJ_SHOULDER_ROOM, SJ_RELAY, SJ_MILL,
    SJ_FIRST_MAIL=5, SJ_MAIL_LINE=6, SJ_MAIL=7, SJ_MAIL_RETURN=8,
    SJ_FIRST_RIDE=9, SJ_HEADROOM=10, SJ_MINE=11, SJ_RUNAWAY=12, SJ_FACTORY=13,
    SJ_SWITCH=14, SJ_BRAKE=15, SJ_FREIGHT=16
} sj_level_t;
typedef enum { SJ_AIR, SJ_GROUND, SJ_SHOULDER, SJ_STAIR, SJ_HILL, SJ_BRIDGE, SJ_DECK } sj_contact_t;

typedef struct {
    int x, y, vx, vy; /* 1/SJ_SUB pixel, velocity per tick */
    sj_contact_t contact;
    int support;      /* Player index or -1 */
    int face;         /* -1 left, +1 right */
    unsigned keys, queued, grace, still, landing, takeoff, splash;
    bool short_jump;
} sj_player_t;

typedef enum { SJ_BOX_WAIT, SJ_BOX_CARRY, SJ_BOX_AIR, SJ_BOX_DROP, SJ_BOX_DONE } sj_box_mode_t;
typedef struct {
    uint16_t x; /* Center in screen pixels, including the last drop site. */
    uint8_t leg, mode, gate, drops;
} sj_parcel_t;

typedef struct {
    uint8_t net[SJ_MAX];     /* Still ticks per seat, capped at SJ_NET_TICKS. */
    uint8_t pos[SJ_LETTERS];    /* 0 pending/unused, 1..6 source pad, 7 delivered. */
    uint8_t flight[SJ_LETTERS]; /* Ticks left before landing or stamping. */
    uint8_t armed, release;  /* Seat masks for held nets and explicit key-ups. */
    bool returning;         /* 2-4 only, after every outgoing stamp. */
    uint8_t launched, seals; /* 2-2 bit masks of airborne seats and lit pads. */
    uint8_t swap, round;    /* 2-3: 0 initial, 1 crossing, 2 settled. Round 0..3. */
    sj_parcel_t parcel;
} sj_mail_t;

enum {
    SJ_RAIL=345, SJ_LEAD=330, SJ_PITCH=54, SJ_APPROACH=144,
    SJ_RISE_TICKS=30, SJ_PRIME=6, SJ_CRASH=96, SJ_MINE_SECTIONS=3, SJ_HOIST=72,
    SJ_DUCK_RADIUS=8, SJ_TAKEOFF=22, SJ_LAST_JUMP=8, SJ_RUNOUT=24,
    /* The beam still needs its pedal through +8. Offer the next tap at +9. */
    SJ_MINE_CUE=SJ_PITCH-SJ_DUCK_RADIUS-1, SJ_INTRO_BUFFER=9,
    SJ_CORK_HEIGHT=24, SJ_SMALL_HEIGHT=32, SJ_ROCK_HEIGHT=70,
    SJ_FAST_PITCH=48, SJ_DESCENT=64, SJ_HOOK_TIME=4*SJ_HZ, SJ_RELAUNCH=72
};
typedef enum {
    SJ_MINE_BEAM, SJ_MINE_ROCK, SJ_MINE_ROOF, SJ_MINE_OPEN, SJ_MINE_CORK, SJ_MINE_GAP,
    SJ_MINE_LAMP, SJ_MINE_RAMP
} sj_obstacle_t;
typedef struct { unsigned length, offset, end; } sj_mine_route_t;
/* Derived from the current beat and the latched launch. Each field is a seat mask. */
typedef struct {
    uint8_t boosted, failed, late, missed, early_jump, late_jump, release;
} sj_mine_feedback_t;
typedef struct {
    uint16_t step;   /* Moving ticks since this section's lamp. Zero waits for departure. */
    uint8_t section; /* One-based checkpoint, advanced only after the last car. */
    bool rotating;   /* Hoist runs once on advance, never on a retry. */
    uint8_t lean[SJ_MAX], press[SJ_MAX], air[SJ_MAX];
    uint8_t source[SJ_MAX], wrong[SJ_MAX]; /* Adjacent seats latched at takeoff. */
    uint8_t beam, rock, roof, blame, depart; /* Start taps not yet sampled. */
    uint8_t tilted;  /* Hat mask for the practice lamp. */
    bool swing;      /* Only the very next cart can catch a swinging lamp. */
    uint8_t hung, hold; /* One-based cart and ticks left while stopped at a broken rail. */
    bool used, resuming;
} sj_mine_t;

typedef enum { SJ_LOAD, SJ_EXCHANGE, SJ_HAUL, SJ_ROOF } sj_factory_phase_t;
typedef struct {
    int camera_y, box_x, drop, haul; /* Pixel offsets, positive down / right. */
    int speed_pct, box_fraction;    /* Signed % of push speed and hundredths of a pixel. */
    unsigned slip_ticks;           /* Continuous shortfall on the ramp, capped at the brake delay. */
    sj_factory_phase_t phase;
    unsigned left, right, buttons; /* Seat masks on lifts, slot mask on pedals. */
} sj_factory_t;

/* Stations in 4-2..4-4. Stage and timer are zero-based (60 Hz).
 * Team, held and done are seat masks. World coordinates are pixels. */
typedef struct {
    unsigned stage, timer, team, held, done, misses, flags;
    int x, y, travel, speed, direction, target;
} sj_works_t;

typedef struct {
    sj_player_t players[SJ_MAX];
    unsigned count, active, bases, plate, ready;
    unsigned charge, lift, celebration;
    unsigned level, far, bridge, deck, bells, crossed, wet, upper, crew;
    unsigned falling, retry;
    int camera, width, exit;
    uint32_t tick, elapsed;
    bool paused, won;
    sj_mail_t mail;
    sj_mine_t mine;
    sj_factory_t factory;
    sj_works_t works;
} sj_game_t;

/* One owner per instance. All calls run on that owner's loop. */
void sj_start(sj_game_t *game, unsigned count, unsigned level);
void sj_keys(sj_game_t *game, unsigned seat, unsigned mask);
bool sj_is_mail(unsigned level);
bool sj_is_mine(unsigned level);
sj_mine_route_t sj_mine_route(const sj_game_t *game, unsigned section);
sj_obstacle_t sj_mine_tile(const sj_game_t *game, unsigned section, unsigned index);
unsigned sj_mine_arrivals(const sj_game_t *game);
/* Ticks per car length and lead of the visible cue, both in moving ticks.
 * Only the first ride buffers an additional SJ_INTRO_BUFFER ticks. */
int sj_mine_interval(const sj_game_t *game, unsigned section);
int sj_mine_cue(const sj_game_t *game);
bool sj_mine_lesson_stop(const sj_game_t *game);
/* Seats stay with their controllers. Positions run from the head (0) to the tail. */
void sj_mine_arrange(sj_game_t *game, unsigned section);
unsigned sj_mine_seat(const sj_game_t *game, unsigned position);
unsigned sj_mine_helpers(const sj_game_t *game, unsigned seat);
/* Returns the shared cue number and signed ticks until its centre. */
int sj_mine_beat(const sj_game_t *game, int *due);
/* Beat within the section is one-based. Hints only: 0 rest, 1 left, 2 right, 3 short, 4 high. */
int sj_mine_action(const sj_game_t *game, unsigned seat, int beat);
sj_mine_feedback_t sj_mine_feedback(const sj_game_t *game, int beat, int due);
/* Seats and letters are zero-based. Pad numbers refer to the current phase,
 * one-based, 0 if absent. */
void sj_mail_cancel(sj_game_t *game, unsigned seat);
int sj_mail_pad(const sj_game_t *game, unsigned seat);
unsigned sj_mail_start(const sj_game_t *game, unsigned letter);
unsigned sj_mail_end(const sj_game_t *game, unsigned letter);
unsigned sj_mail_owner(const sj_game_t *game, unsigned pad);
/* 2-3: pairs use one bit per left pad (A = 1). A stop of 7 means stamp.
 * Targets are unique per seat only while the exchange is in progress. */
unsigned sj_mail_pairs(const sj_game_t *game, unsigned round);
unsigned sj_mail_stop(const sj_game_t *game, unsigned letter);
unsigned sj_mail_target(const sj_game_t *game, unsigned seat);
unsigned sj_mail_spring(const sj_game_t *game);
/* Legs and seats are zero-based. Bar coordinates are in screen pixels. */
unsigned sj_parcel_legs(const sj_game_t *game);
unsigned sj_parcel_base(const sj_game_t *game, unsigned leg);
unsigned sj_parcel_top(const sj_game_t *game, unsigned leg);
int sj_parcel_bar(const sj_game_t *game, unsigned leg);
void sj_pause(sj_game_t *game, bool pause);
void sj_update(sj_game_t *game);
unsigned sj_total(unsigned mask);
uint32_t sj_hash(const sj_game_t *game);
#ifdef __cplusplus
}
#endif
