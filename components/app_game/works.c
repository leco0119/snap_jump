// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include "include/factory.h"
#include "include/freight.h"
#include "include/switch.h"
#include <stdlib.h>

/* Read actual supports, not assigned teams. The same tower is a valid
 * passenger load or brake weight but counts as one shoe on a pedal. */
bool sj_stacked_on_pad(const sj_game_t *g,unsigned seat)
{
    if (seat>=g->count || g->retry || g->won || g->players[seat].contact!=SJ_SHOULDER)
        return false;
    unsigned root=seat;
    for (unsigned depth=0;depth<g->count && g->players[root].contact==SJ_SHOULDER;++depth) {
        root=(unsigned)g->players[root].support;
        if (root>=g->count) return false;
    }
    const sj_player_t *base=&g->players[root];
    const sj_works_t *w=&g->works;
    if (g->level==SJ_FACTORY)
        return g->factory.phase==SJ_HAUL && base->contact==SJ_HILL &&
               base->x>=UNIT(FG_PADS) && sj_total(g->factory.buttons)<fg_pads(g);
    if (g->level==SJ_SWITCH)
        return w->stage!=SW_SWAP && ((w->held|w->done)&BIT(root));
    if (g->level!=SJ_FREIGHT) return false;
    if ((w->stage==FR_SORT || w->stage==FR_OUT) && base->contact==SJ_STAIR)
        return (w->held&BIT(root)) && sj_total(w->held)<g->count/2;
    if (base->contact!=SJ_HILL || base->x<UNIT(FR_ROOF_PAD)) return false;
    if (w->stage==FR_OUT) return w->travel==FR_RISE;
    return (w->stage==FR_RETURN || w->stage==FR_PICKUP) && !(w->team&BIT(seat));
}

/* Closest point on the worker's body, in subpixels. Empty corners of the
 * wheel's bounding square are safe, even on a diagonal approach. */
bool sj_touches_gear(const sj_player_t *p,int x,int y,int radius)
{
    int dx=abs(p->x-UNIT(x))-UNIT(SJ_BODY/2);
    int dy=UNIT(y)-limit(UNIT(y),p->y-UNIT(SJ_HAT),p->y);
    if (dx>UNIT(radius) || abs(dy)>UNIT(radius)) return false;
    if (dx<0) dx=0;
    return dx*dx+dy*dy<=UNIT(radius)*UNIT(radius);
}

const sj_works_room_t *sj_works_room(const sj_game_t *g)
{
    static const sj_works_room_t rooms[]={
        [SJ_SWITCH-SJ_SWITCH]={sj_switch_init,sj_switch_step,sj_switch_bounds,sj_switch_floor,sj_switch_keys},
        [SJ_BRAKE-SJ_SWITCH]={sj_brake_init,sj_brake_step,sj_brake_bounds,sj_brake_floor,sj_brake_keys},
        [SJ_FREIGHT-SJ_SWITCH]={sj_freight_init,sj_freight_step,sj_freight_bounds,sj_freight_floor,sj_freight_keys},
    };
    return &rooms[g->level-SJ_SWITCH];
}

/* Follow a station rather than the arc of each jump. Ease into the next
 * station, but keep every hat in view, yielding the control margin first. */
static int track(int origin,int focus,int lo,int hi,bool initial)
{
    int goal=limit(focus-SJ_SIZE/2,lo,hi);
    if (initial) return goal;
    return limit(origin+limit(goal-origin,-4,4),lo,hi);
}

void sj_works_camera(sj_game_t *g,int focus_x,int focus_y,int height)
{
    int west=g->width,east=0,top=height,bottom=0;
    for (unsigned i=0;i<g->count;++i) {
        int x=g->players[i].x/SJ_SUB, y=g->players[i].y/SJ_SUB;
        if (x<west) west=x;
        if (x>east) east=x;
        if (y<top) top=y;
        if (y>bottom) bottom=y;
    }
    int right=limit(west-SJ_EDGE,0,g->width-SJ_SIZE);
    int left=limit(east+SJ_EDGE-SJ_SIZE,0,right);
    g->camera=track(g->camera,focus_x,left,right,!g->tick);
    int low=limit(top-SJ_HAT-6,0,height-SJ_SIZE);
    int high=limit(bottom-396,0,low);
    g->factory.camera_y=track(g->factory.camera_y,focus_y,high,low,!g->tick);
}
