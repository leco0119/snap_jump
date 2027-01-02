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
    SJ_CHARGE = 12, SJ_LIFT = 22, SJ_SUB = 16, SJ_SCENE_EXIT = 280, SJ_LANDING_TICKS = 8,
    SJ_LEFT = 1, SJ_RIGHT = 2, SJ_JUMP = 4,
    SJ_CREEK = 210, SJ_BANK = 266, SJ_SLOPE = 424, SJ_LEAP = 520, SJ_BELL = 596,
    SJ_RISE = 32, SJ_LOW = 342, SJ_HIGH = 216, SJ_LEDGE = 54, SJ_DECK_END = 504,
    SJ_NEAR = 112, SJ_LIP = 206, SJ_WEST = 210, SJ_EAST = 336,
    SJ_FAR = 350, SJ_GATE = 452, SJ_SPAN = 21, SJ_WATER = 395, SJ_RETRY = 48,
    SJ_MAIL_FIRST = 55, SJ_MAIL_STEP = 74, SJ_MAIL_RADIUS = 14, SJ_HIGH_EDGE = 36,
    SJ_NET_TICKS = 12, SJ_FLIGHT = 18, SJ_HIGH_FLIGHT = 30, SJ_LETTERS = 3,
    SJ_SPRING_SPEED = 180, SJ_RECOIL = 12,
    SJ_EXPRESS_DROP = 24, SJ_EXPRESS_ARC = 72, SJ_EXPRESS_TIME = SJ_EXPRESS_DROP + 2*SJ_EXPRESS_ARC,
    SJ_EXPRESS_X = SJ_MAIL_FIRST + 2*SJ_MAIL_STEP + SJ_MAIL_STEP/2, SJ_EXPRESS_Y = 264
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
    unsigned keys, queued, grace, still, landing, takeoff;
    union { unsigned splash, recoil; }; /* Shared effects timer in the snapshot. 2-2 never has water. */
    bool short_jump;
} sj_player_t;

typedef enum {
    SJ_BOX_WAIT, SJ_BOX_CARRY, SJ_BOX_AIR, SJ_BOX_DROP, SJ_BOX_DONE,
    SJ_BOX_HOOK, SJ_BOX_BOARD, SJ_BOX_SETTLE
} sj_box_mode_t;
enum { SJ_HOOK_FEET=204, SJ_CATCH_RUN=5 };
typedef struct {
    int left, right, x, dir, landing; /* Pixel centres, direction -1 out / +1 back. */
    bool active, clear, aligned; /* Past the bar, then held for a stationary catch. */
} sj_hook_t;
typedef struct {
    uint16_t x; /* Center in screen pixels, including the last drop site. */
    uint8_t leg, mode, gate, drops;
    int8_t swing; /* Drift after detaching, until the first landing. */
    uint8_t run;  /* Consecutive strides with the rider. Reversing cancels the run. */
    uint8_t gear, clock; /* 0 no line, 1 short, 2 long. Local hook phase in ticks. */
} sj_parcel_t;

typedef struct {
    int x, y; /* Midpoint of the two rope catches, pixels. */
    unsigned base, top, side, gear; /* Zero-based seats. Solo operator if base==top. */
    bool visible;
} sj_reel_t;

typedef struct {
    uint8_t net[SJ_MAX];     /* Still ticks per seat, capped at SJ_NET_TICKS. */
    uint8_t pos[SJ_LETTERS];    /* 0 pending/unused, 1..6 source pad, 7 delivered. */
    uint8_t flight[SJ_LETTERS]; /* Ticks left before landing or stamping. */
    uint8_t armed, release;  /* Seat masks for held nets and explicit key-ups. */
    bool returning;         /* 2-4 only, after every outgoing stamp. */
    uint8_t launched, seals; /* 2-2 bit masks of airborne seats and lit pads. */
    uint8_t high; /* 2-2 crossing: 1 red flies, 2 blue flies. With three: A/C bypass bits. */
    uint8_t swap, round;    /* 2-3: 0 initial, 1 crossing, 2 settled. Round 0..3. */
    sj_parcel_t parcel;
    uint8_t bounce;         /* 2-3: ticks left (1..SJ_EXPRESS_TIME), 0 off. */
    uint8_t rescuer;        /* One-based hat that earned D in round 2, 0 if none. */
} sj_mail_t;

enum {
    SJ_RAIL=345, SJ_LEAD=330, SJ_PITCH=54, SJ_APPROACH=144,
    SJ_RISE_TICKS=30, SJ_PRIME=6, SJ_CRASH=96, SJ_MINE_SECTIONS=3, SJ_HOIST=72,
    SJ_DUCK_RADIUS=8, SJ_TAKEOFF=22, SJ_LAST_JUMP=8, SJ_RUNOUT=24,
    /* The beam still needs its pedal through +8. Offer the next tap at +9. */
    SJ_MINE_CUE=SJ_PITCH-SJ_DUCK_RADIUS-1, SJ_INTRO_BUFFER=9,
    /* Leave 24 ticks to land before the weight rail. */
    SJ_RAIL_LEAD=SJ_PITCH-24,
    SJ_CORK_HEIGHT=24, SJ_SMALL_HEIGHT=32, SJ_ROCK_HEIGHT=70,
    SJ_CALL_BEAT=102, SJ_EXTRA_PLAYER=6, SJ_DOWNHILL_GAIN=6,
    SJ_DESCENT=64, SJ_HOOK_TIME=4*SJ_HZ, SJ_RELAUNCH=72
};
typedef enum {
    SJ_MINE_BEAM, SJ_MINE_ROCK, SJ_MINE_ROOF, SJ_MINE_OPEN, SJ_MINE_CORK, SJ_MINE_GAP,
    SJ_MINE_LAMP, SJ_MINE_RAMP
} sj_obstacle_t;
typedef struct { unsigned length, offset, end; } sj_mine_route_t;
/* Derived from the current beat and the latched launch. Each field is a seat mask. */
typedef struct {
    uint8_t boosted, failed, late, missed, early_jump, late_jump, release;
    uint8_t rail_to, rail_lost; /* Following cart, then loss after the line breaks. */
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
    uint8_t linked; /* Successful transfers, by train position (bit 0 = front). */
    uint8_t flips;  /* Groups that sent their front rider up first at the first hoist. */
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
    /* 4-3 middle belt. Seat masks at each end, remaining spring ticks
     * and which end caught it. Misses latches the first pressure loss. */
    unsigned near_bar, far_bar, tension, rescue;
    /* 4-3: grounded middle plate load (including riders), and the
     * folding landing's travel in simulation ticks, 0..BK_OPEN. */
    unsigned middle, flap;
    unsigned dip; /* 4-3: right tread depression in pixels. */
} sj_works_t;

/* The first puzzle records the original helpers. Keep their hat numbers
 * through every subsequent handoff and local retry in this level. */
typedef struct {
    unsigned stage, team, phase, travel, timer;
    /* 1-3 only. The bridge selects the drive (quay/hull). The bell
     * selects the river ending (winch/balance) independently. */
    unsigned rig, hook;
    unsigned carrier; /* 1-4 roof: one-based hat holding the letter in flight. */
} sj_meadow_t;

enum { SJ_MILL_SEEK, SJ_MILL_FLY, SJ_MILL_LOST, SJ_MILL_SEALED };
enum {
    SJ_BASKET_LEFT=173, SJ_BASKET_RIGHT=289, SJ_BASKET_RISE=124,
    SJ_MILL_BLUE=375, SJ_MILL_ROOF=180, SJ_MAIL_WIND=240,
    SJ_MILL_TOP=246, SJ_MILL_GLIDE=72, SJ_MILL_MISS=45, SJ_MILL_DRIFT=24,
    SJ_PIER=112, SJ_BOAT=92, SJ_STROKE=84, SJ_DOCK=372,
    SJ_RIVER_ORIGIN=468, SJ_GOLD=1, SJ_TEAL=2, SJ_BELL_OFFSET=30,
    SJ_FERRY_BELL_X=SJ_PIER+SJ_STROKE+SJ_BOAT/2, SJ_FERRY_BELL_Y=214
};
/* Use subpixels in both the live preview and the rising head test.
 * The middle 16 px are neutral, so standing between bells is safe. */
static inline unsigned sj_bell_above(const sj_player_t *p)
{
    int d=p->x-SJ_FERRY_BELL_X*SJ_SUB;
    int gap=d<0 ? -d : d;
    if (gap<(SJ_BELL_OFFSET-22)*SJ_SUB || gap>(SJ_BELL_OFFSET+22)*SJ_SUB) return 0;
    return d<0 ? SJ_GOLD : SJ_TEAL;
}

static inline int sj_letter_x(unsigned timer)
{
    return SJ_SIZE/2 - SJ_MAIL_WIND/12 +
           (int)(timer<=SJ_MAIL_WIND/2 ? timer : SJ_MAIL_WIND-timer)/3;
}

static inline int sj_mill_wind(unsigned timer)
{
    return timer<SJ_MAIL_WIND/2 ? 1 : -1;
}

typedef struct {
    sj_player_t players[SJ_MAX];
    unsigned count, active, bases, plate, ready;
    unsigned charge, lift, celebration;
    unsigned level, far, bridge, deck, bells, crossed, wet, upper, crew;
    unsigned falling, retry;
    int camera, width, exit;
    uint32_t tick, elapsed;
    bool paused, won;
    sj_meadow_t meadow;
    sj_mail_t mail;
    sj_mine_t mine;
    sj_factory_t factory;
    sj_works_t works;
} sj_game_t;

/* Project a hands-off landing. Steering the letter changes the prediction. */
static inline int sj_mill_target(const sj_game_t *g)
{
    const sj_meadow_t *m=&g->meadow;
    int x=m->carrier ? g->players[m->carrier-1].x : sj_letter_x(m->timer)*SJ_SUB;
    int left=SJ_MILL_GLIDE-(m->carrier ? (int)m->travel : 0);
    return (x+left*sj_mill_wind(m->timer)*SJ_MILL_DRIFT)/SJ_SUB;
}

/* Live pointer on the split plate, or the latched cable after handoff.
 * All passengers weigh at their carrier's feet. */
static inline unsigned sj_relay_choice(const sj_game_t *g)
{
    if (g->meadow.rig) return g->meadow.rig;
    int balance=0;
    for (unsigned i=0;i<g->count;++i) {
        if (!(g->plate&(1u<<i))) continue;
        const sj_player_t *p=&g->players[i];
        while (p->support>=0) p=&g->players[p->support];
        balance+=p->x-SJ_SUB*((SJ_NEAR+SJ_WEST)/2);
    }
    return !g->plate ? 0 : balance<0 ? SJ_GOLD : SJ_TEAL;
}

/* One owner per instance. All calls run on that owner's loop. */
void sj_start(sj_game_t *game, unsigned count, unsigned level);
void sj_keys(sj_game_t *game, unsigned seat, unsigned mask);
bool sj_is_mail(unsigned level);
bool sj_is_mine(unsigned level);
sj_mine_route_t sj_mine_route(const sj_game_t *game, unsigned section);
sj_obstacle_t sj_mine_tile(const sj_game_t *game, unsigned section, unsigned index);
unsigned sj_mine_arrivals(const sj_game_t *game);
/* 3-1 only. Seat mask for the current weight rail, including its advance cue.
 * Intersect with mine.rock to distinguish a lifted cart from a missed jump. */
unsigned sj_mine_rail(const sj_game_t *game, int beat, int due);
/* Ticks per car length and lead of the visible cue, both in moving ticks.
 * Only the first ride buffers an additional SJ_INTRO_BUFFER ticks. */
int sj_mine_interval(const sj_game_t *game, unsigned section);
/* First obstacle centre, in ticks. The lift finishes before any input cue. */
int sj_mine_approach(const sj_game_t *game, unsigned section);
int sj_mine_cue(const sj_game_t *game);
bool sj_mine_lesson_stop(const sj_game_t *game);
/* Seats stay with their controllers. Positions run from the head (0) to the tail. */
void sj_mine_arrange(sj_game_t *game, unsigned section);
unsigned sj_mine_seat(const sj_game_t *game, unsigned position);
unsigned sj_mine_position(const sj_game_t *game, unsigned seat);
bool sj_mine_transfer(const sj_game_t *game);
bool sj_mine_links_valid(const sj_game_t *game);
/* Possible actions, including both halves of an undecided exchange.
 * A fresh jump still needs the right partner(s) holding their levers. */
unsigned sj_mine_link_keys(const sj_game_t *game, unsigned seat);
bool sj_mine_link_ready(const sj_game_t *game, unsigned seat);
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
/* 2-3 only. The special C letter can use the bag, or is already airborne.
 * During a bounce the model and renderer share its centre in screen pixels. */
bool sj_mail_express(const sj_game_t *game);
void sj_mail_bounce(const sj_game_t *game, int *x, int *y);
unsigned sj_mail_spring(const sj_game_t *game);
bool sj_mail_cross(const sj_game_t *game);
bool sj_mail_high_net(const sj_game_t *game, unsigned letter);
unsigned sj_mail_destination(const sj_game_t *game, unsigned letter); /* Pad, 7 stamp, 0 waiting. */
/* Legs and seats are zero-based. Bar coordinates are in screen pixels. */
unsigned sj_parcel_legs(const sj_game_t *game);
unsigned sj_parcel_base(const sj_game_t *game, unsigned leg);
unsigned sj_parcel_top(const sj_game_t *game, unsigned leg);
int sj_parcel_bar(const sj_game_t *game, unsigned leg);
/* Current rail and projected landing. Inactive outside an uncleared return leg. */
sj_hook_t sj_parcel_hook(const sj_game_t *game);
bool sj_reel_enabled(const sj_game_t *game);
bool sj_reel_ready(const sj_game_t *game);
unsigned sj_parcel_period(const sj_game_t *game); /* Full-length hook cycle in ticks. */
sj_reel_t sj_parcel_reel(const sj_game_t *game);
int sj_reel_stop(const sj_game_t *game,unsigned gear); /* Left stop x, in pixels. */
void sj_pause(sj_game_t *game, bool pause);
void sj_update(sj_game_t *game);
unsigned sj_total(unsigned mask);
uint32_t sj_hash(const sj_game_t *game);
#ifdef __cplusplus
}
#endif
