// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "radio.h"
#include "../../app_game/include/app_game.h"

/* Fixed ABI between two copies of one image. Only the authenticated,
 * pre-paired sender can supply a snapshot. No pointers or UI in the model. */
enum {
    PAIR_MAGIC=0x534a4202, PAIR_PAUSE=1, PAIR_RESUME=2, PAIR_WAIT=3,
    PAIR_DECIDE_US=90000, PAIR_TIE_US=4000, PAIR_SOLO_US=380000,
    PAIR_EDGES=8, PAIR_DISCOVER_US=65000, PAIR_TIMEOUT_US=220000
};
enum { PAIR_MENU_NONE, PAIR_MENU_BUSY, PAIR_MENU_LOBBY, PAIR_MENU_TITLE,
       PAIR_MENU_GRANT, PAIR_MENU_BROWSE };
typedef struct {
    uint32_t magic, sender, target, seq, epoch;
    uint32_t stamp, echo, turnaround;
    uint32_t input, applied, painted, paint_wait;
    uint32_t edge;
    uint8_t history[PAIR_EDGES];
    uint8_t request, menu;
    uint16_t cleared;
    uint32_t term, claim_age;
    uint16_t title_frame, gesture;
    uint8_t role, climber, pick, draw_age, wipe;
    uint16_t drawn_frame;
    uint32_t hash;
} sj_pair_header_t;

typedef struct {
    sj_pair_header_t h;
    sj_game_t world;
} sj_pair_frame_t;
_Static_assert(sizeof(sj_pair_frame_t)<=SJ_RADIO_MTU, "Snapshot exceeds ESP-NOW MTU");

typedef struct {
    uint32_t count, total, peak;
} sj_pair_metric_t;

typedef struct {
    int role, node; /* Role moves between physical nodes. */
    uint32_t term;
    int64_t claim, other_claim, drawn_at;
    uint16_t gesture, seen_gesture, drawn_frame;
    bool granting;
    uint32_t comparisons, skew_total, skew_peak;
    uint32_t id, peer, seq, received, epoch, last_epoch, echo;
    int64_t arrival, last_send, healthy, logged;
    uint8_t request, history[PAIR_EDGES];
    uint32_t edge, applied_edge;
    uint32_t input, applied, painted, paint_at, returned, displayed, confirmed;
    uint32_t frames, gaps, bad, busy, stalls;
    sj_pair_metric_t rtt, remote, local;
    sj_pair_frame_t tx, rx;
} sj_pair_t;
