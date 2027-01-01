// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game.h"

/* World geometry shared by the simulation, practice drivers and RGB565 view.
 * x is measured at the feet. All station heights mark the walkable surface. */
enum {
    FG_WIDTH=1184, FG_HEIGHT=960, FG_BOTTOM=830, FG_HIGH=666,
    FG_RISE=FG_BOTTOM-FG_HIGH, FG_LAVA=FG_BOTTOM+36,
    FG_RAMP=280, FG_LANDING=508, FG_LOAD=732, FG_SLOT=870, FG_END=902,
    FG_CAR_WIDTH=116, FG_TRAVEL=102, FG_RIGHT=950, FG_PADS=1066,
    FG_CRATE=54, FG_HALF=FG_CRATE/2, FG_PUSH=SJ_BODY/2+FG_HALF, FG_START=252,
    FG_FLAT=FG_LANDING+FG_HALF, FG_REACH=4, FG_HAND=SJ_BODY/2+6,
    FG_AXIS=FG_HALF*SJ_SUB, FG_TORSO=(SJ_HAT+1)/2,
    FG_STEPS=6, FG_HEIGHT_STEP=76, FG_TREAD=120, FG_FIRST=836,
    FG_EXIT=FG_FIRST-(FG_STEPS-1)*FG_TREAD, FG_TOP=FG_HIGH-FG_STEPS*FG_HEIGHT_STEP,
    FG_SETTLE=16, FG_PAD_LAST=FG_WIDTH-SJ_EDGE
};

/* Centre in SJ_SUB units. (run, -rise) is the surface tangent scaled
 * to FG_AXIS. Physics and the renderer share this rigid transform. */
typedef struct { int x, y, run, rise; } fg_pose_t;
fg_pose_t fg_crate_pose(const sj_factory_t *f);
fg_pose_t fg_worker_pose(const sj_factory_t *f, const sj_player_t *p);

/* Each connected worker can apply one unit towards the box. */
typedef struct { unsigned pushers, opposing; } fg_force_t;
fg_force_t fg_forces(const sj_game_t *g);
static inline int fg_net(fg_force_t force)
{
    return (int)sj_total(force.pushers)-(int)sj_total(force.opposing);
}

static inline unsigned fg_required(const sj_game_t *g)
{
    const sj_factory_t *f=&g->factory;
    if (f->phase!=SJ_LOAD || f->box_x>=FG_SLOT) return 0;
    return g->count/2+(f->box_x<FG_FLAT);
}

static inline int fg_ramp_units(int x)
{
    if (x<=FG_RAMP*SJ_SUB) return FG_BOTTOM*SJ_SUB;
    if (x>=FG_LANDING*SJ_SUB) return FG_HIGH*SJ_SUB;
    return FG_BOTTOM*SJ_SUB-(x-FG_RAMP*SJ_SUB)*FG_RISE/(FG_LANDING-FG_RAMP);
}

static inline int fg_ramp(int x)
{
    return (fg_ramp_units(x*SJ_SUB)+SJ_SUB-1)/SJ_SUB;
}

static inline int fg_car_x(const sj_factory_t *f)
{
    return FG_LOAD+f->haul*FG_TRAVEL/FG_RISE;
}

static inline int fg_car_y(const sj_factory_t *f)
{
    return FG_HIGH+f->drop-f->haul;
}

static inline int fg_right_y(const sj_factory_t *f)
{
    return FG_BOTTOM-f->drop;
}

static inline unsigned fg_pads(const sj_game_t *g)
{
    return g->count-g->count/2;
}

/* Only a misloaded blue car needs a way out of the deep shaft. */
static inline bool fg_return_spring(const sj_game_t *g)
{
    const sj_factory_t *f=&g->factory;
    return g->level==SJ_FACTORY && f->phase==SJ_LOAD && f->box_x==FG_SLOT &&
           sj_total(f->right)>fg_pads(g);
}
