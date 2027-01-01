// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../../app_game/include/app_game.h"

/* The touch surface is per console. None of its pages or preferences are
 * part of a world snapshot. Button centres are in the 480 px framebuffer. */
enum {
    UI_GAME, UI_PAUSE, UI_LEVELS, UI_TEAM, UI_SEATS, UI_LAYOUT, UI_CONFIRM, UI_WIN,
    UI_END_CONFIRM, UI_LOBBY, UI_TITLE, UI_FIRST_PICK, UI_WATCH_PICK
};
enum {
    UI_NONE, UI_MENU, UI_CYCLE, UI_BACK, UI_SOUND, UI_RESUME, UI_RESTART, UI_CHOOSE,
    UI_SWITCH, UI_OPTIONS, UI_START, UI_MANUAL, UI_PRACTICE,
    UI_SPEED, UI_NEXT, UI_END, UI_BEGIN, UI_HAT_BLUE, UI_HAT_ORANGE, UI_HOME,
    UI_HINT=20, UI_SIZE=30, UI_SEAT=40, UI_ROOM=50
};
enum { SJ_TITLE_TICKS=336 };
typedef struct {
    uint16_t frame;
    uint8_t climber, queued, wipe;
    bool starting;
} sj_title_t;

typedef struct {
    bool enabled, muted, practice;
    uint8_t role; /* 0 local, 1 level owner, 2 second console. */
    bool waiting, host_menu, offline;
    bool first_pick;
    uint8_t remote_pick;
    sj_title_t title;
    uint8_t page, tier, level, count, tap;
    int track;
    unsigned kept;
} sj_pocket_t;

typedef struct { int x,y,w,h; } sj_button_t;
static inline sj_button_t sj_button(int id,const sj_pocket_t *u)
{
    if (id>=UI_ROOM) return (sj_button_t){84+(id-UI_ROOM)%4*104,136+(id-UI_ROOM)/4*86,94,74};
    if (id>=UI_SEAT) {
        int cols=u->count==4 ? 2 : 3, i=id-UI_SEAT, line=i/cols;
        int n=u->count-line*cols;
        if (n>cols) n=cols;
        return (sj_button_t){240-68*(n-1)+136*(i%cols),u->count<=3?232:176+line*137,120,117};
    }
    if (id>=UI_SIZE) return (sj_button_t){76+(id-UI_SIZE)*82,169,72,74};
    if (id>=UI_HINT) return (sj_button_t){104+(id-UI_HINT)*136,120,130,58};
    if (u->page==UI_PAUSE && u->role==1) {
        if (id==UI_RESTART) return (sj_button_t){93,403,102,86};
        if (id==UI_END) return (sj_button_t){229,403,146,86};
        if (id==UI_RESUME) return (sj_button_t){376,403,124,86};
    }
    /* Repeated taps on End must never count as confirmation. */
    if (u->page==UI_END_CONFIRM && id==UI_RESUME) return (sj_button_t){240,403,392,86};
    if ((u->page==UI_LOBBY || u->page==UI_WATCH_PICK) && !u->waiting && id==UI_SWITCH)
        return (sj_button_t){403,48,96,56};
    switch (id) {
    case UI_BEGIN: return (sj_button_t){240,415,300,88};
    case UI_HOME: return (sj_button_t){70,49,92,58};
    case UI_BACK: return (sj_button_t){55,53,76,70};
    case UI_SOUND: return (sj_button_t){422,53,78,70};
    case UI_SWITCH: return (sj_button_t){104,300,124,80};
    case UI_CHOOSE: return u->page==UI_WIN ? (sj_button_t){105,424,158,76} : (sj_button_t){240,300,124,80};
    case UI_OPTIONS: return (sj_button_t){376,300,124,80};
    case UI_RESTART: return (sj_button_t){122,403,154,86};
    case UI_END: return (sj_button_t){240,300,392,80};
    case UI_RESUME: return (sj_button_t){328,403,216,86};
    case UI_START: return (sj_button_t){240,402,392,86};
    case UI_MANUAL: return (sj_button_t){137,276,188,72};
    case UI_PRACTICE: return (sj_button_t){343,276,188,72};
    case UI_SPEED: return (sj_button_t){240,313,390,62};
    case UI_NEXT: return (sj_button_t){340,424,228,76};
    default: return (sj_button_t){0,0,0,0};
    }
}

static inline bool sj_inside(sj_button_t b,int x,int y)
{
    return x>=b.x-b.w/2 && x<b.x+b.w/2 && y>=b.y-b.h/2 && y<b.y+b.h/2;
}

typedef struct {
    const sj_pocket_t *ui;
    const char *title, *message;
    unsigned held, jump_sides, cleared, failed;
    bool practice, slow, cue;
} sj_overlay_t;

void sj_paint_overlay(const sj_game_t *g,const sj_overlay_t *o,uint16_t *pixels,size_t stride);
int sj_title_hit(const sj_pocket_t *u,int x,int y);
