// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include "include/factory.h"
#include "include/freight.h"
#include <stdlib.h>

enum {
    RUN = 51, ACCEL = 12, FALL_ACCEL = 5, LEAP = 125, TAP = 118, TERMINAL = 157,
    COYOTE = 5, SETTLE = 4, AFTER_LAND = 8, HEADROOM = 55
};

static void prepare(sj_game_t *g, sj_player_t *p)
{
    if (p->splash) --p->splash;
    if (p->landing) --p->landing;
    int direction=!!(p->keys&SJ_RIGHT)-!!(p->keys&SJ_LEFT);
    if (p->splash>20) direction=0;
    /* vx is relative to the carrier. Idle passengers stop sliding at once. */
    bool launched=(g->mail.launched & BIT(p-g->players))!=0;
    if (!direction && p->contact==SJ_SHOULDER) p->vx=0;
    else if (!launched || direction) p->vx+=limit(direction*RUN-p->vx,-ACCEL,ACCEL);
    if (direction) p->face=direction;
    if (p->contact!=SJ_AIR) p->grace=COYOTE;
    else if (p->grace) --p->grace;

    if (p->queued && p->grace) {
        if (g->level==SJ_MEADOW && p->contact!=SJ_SHOULDER) {
            if (p->x<=UNIT(SJ_CREEK+15)) p->takeoff=1;
            else if (p->x>=UNIT(SJ_BANK) && p->x<=UNIT(SJ_LEAP+15)) p->takeoff=2;
        }
        p->vy=-LEAP;
        p->contact=SJ_AIR;
        p->support=-1;
        p->queued=p->grace=p->landing=0;
        p->short_jump=false;
    }
    if (p->queued) --p->queued;
    if (!(p->keys&SJ_JUMP) && p->vy<0 && !p->short_jump) {
        if (p->vy < -TAP) p->vy=-TAP;
        p->short_jump=true;
    }
    p->vy=limit(p->vy+FALL_ACCEL,launched?-SJ_SPRING_SPEED:-LEAP,TERMINAL);
}

/* Resolve the swept horizontal interval against standing bodies. A rider
 * inherits only the displacement its support really made, never its input.
 * Clipping the rider cannot displace a neighbour or a guard on a switch. */
static void horizontal(sj_game_t *g, unsigned seat, int *delta)
{
    sj_player_t *p=&g->players[seat];
    int left=UNIT(g->camera+SJ_EDGE), right=UNIT(sj_boundary(g,p));
    if (g->level==SJ_FACTORY) sj_factory_bounds(g,p,&left,&right);
    else if (g->level>=SJ_SWITCH) sj_works_room(g)->bounds(g,p,&left,&right);
    if (g->level==SJ_MILL && (p->contact==SJ_DECK || (g->lift && p->y<=UNIT(SJ_HIGH)))
        && p->x>=UNIT(SJ_LEDGE+16)
        && left<UNIT(SJ_LEDGE+16)) left=UNIT(SJ_LEDGE+16);
    if (g->level==SJ_MILL && g->lift && (g->crew&BIT(seat)) && p->y<=UNIT(SJ_HIGH)
        && left<UNIT(SJ_LEDGE)) left=UNIT(SJ_LEDGE);
    int carry=p->support>=0 ? delta[p->support] : 0;
    for (unsigned j=0; j<g->count; ++j) {
        const sj_player_t *q=&g->players[j];
        if (j==seat || abs(q->y-p->y)>=UNIT(SJ_HAT)) continue;
        if (p->x<q->x && right>q->x-UNIT(SJ_BODY)) right=q->x-UNIT(SJ_BODY);
        if (p->x>q->x && left<q->x+UNIT(SJ_BODY)) left=q->x+UNIT(SJ_BODY);
    }
    if (right<p->x) right=p->x;
    if (left>p->x) left=p->x;
    int x=limit(p->x+p->vx+carry,left,right);
    delta[seat]=x-p->x;
    /* Rear boots move first uphill. Reaccelerating from rest at every
     * contact opens artificial gaps in a continuously pushing line. */
    bool loading=g->level==SJ_FREIGHT && g->works.stage==FR_LOAD;
    unsigned inward=p->x<UNIT(loading?g->works.x:g->factory.box_x)?SJ_RIGHT:SJ_LEFT;
    bool braced=(loading || (g->level==SJ_FACTORY && fg_required(g))) &&
                (p->contact==SJ_GROUND || p->contact==SJ_DECK) &&
                (p->keys&(SJ_RIGHT|SJ_LEFT))==inward;
    if (delta[seat]!=p->vx+carry && !braced) p->vx=0;
    p->x=x;
    if (delta[seat]) p->still=0;
    else if (p->still<SETTLE) ++p->still;
}

static void rise(sj_game_t *g, unsigned seat)
{
    sj_player_t *p=&g->players[seat];
    int ceiling=UNIT(HEADROOM);
    for (unsigned j=0; j<g->count; ++j) {
        sj_player_t *q=&g->players[j];
        if (j==seat || abs(q->x-p->x)>=UNIT(SJ_BODY)) continue;
        if (q->y<p->y && q->y+UNIT(SJ_HAT)>ceiling) ceiling=q->y+UNIT(SJ_HAT);
    }
    if (p->y+p->vy<ceiling) {
        p->y=ceiling;
        p->vy=0;
    } else p->y+=p->vy;
}

/* One-way surfaces only catch feet crossing downwards. A short grass slope
 * can be walked both ways without creating a series of small airborne ticks. */
static sj_contact_t surface(const sj_game_t *g, const sj_player_t *p, int *y)
{
    const int x=p->x/SJ_SUB;
    if (g->level==SJ_FACTORY) return sj_factory_floor(g,p,y);
    if (g->level>=SJ_SWITCH) return sj_works_room(g)->floor(g,p,y);
    if (g->level==SJ_MEADOW) {
        if (x>SJ_CREEK && x<SJ_BANK) return SJ_AIR;
        if (x>SJ_LEAP && x<SJ_BELL) return SJ_AIR;
        *y=UNIT(turf(x));
        return x>=SJ_BELL ? SJ_HILL : SJ_GROUND;
    }
    if (g->level==SJ_SHOULDER_ROOM) {
        if (p->x>UNIT(SJ_LIP) && p->y<=UNIT(SJ_TOP)) {
            *y=UNIT(SJ_TOP);
            return SJ_HILL;
        }
        if (g->lift==SJ_LIFT && x>=SJ_STEP_X && p->y<=UNIT(SJ_STEP)) {
            *y=UNIT(SJ_STEP);
            return SJ_STAIR;
        }
        *y=UNIT(SJ_FLOOR);
        return SJ_GROUND;
    }
    if (g->level==SJ_MILL && p->y<=UNIT(SJ_HIGH)) {
        if ((x>=SJ_LEDGE && x<=SJ_WEST) ||
            (g->lift==SJ_LIFT && x<=SJ_DECK_END && (g->deck || x>=SJ_EAST))) {
            *y=UNIT(SJ_HIGH);
            return SJ_DECK;
        }
    }
    *y=UNIT(SJ_LOW);
    if (sj_is_mail(g->level)) return SJ_GROUND;
    if (x<=SJ_WEST) return SJ_GROUND;
    if (x>=SJ_EAST) return SJ_HILL;
    if (g->bridge==SJ_SPAN) return SJ_BRIDGE;
    return SJ_AIR;
}

static void descend(sj_game_t *g, unsigned seat)
{
    sj_player_t *p=&g->players[seat];
    if (g->falling&BIT(seat)) {
        p->y+=p->vy;
        p->grace=0;
        return;
    }
    int ground=0, support=-1, prev=p->y;
    sj_contact_t land=surface(g,p,&ground);
    bool slope=land==SJ_GROUND && ((g->level==SJ_MEADOW && p->contact==SJ_GROUND) ||
               (g->level>=SJ_FACTORY && (p->contact==SJ_GROUND || prev>ground)));
    if (g->level==SJ_FACTORY && g->factory.phase<=SJ_EXCHANGE &&
        land==SJ_STAIR && p->contact==SJ_STAIR) slope=true;
    if (prev>ground && !slope) land=SJ_AIR;
    for (unsigned j=0; j<g->count; ++j) {
        const sj_player_t *q=&g->players[j];
        if (j==seat || abs(p->x-q->x)>=UNIT(SJ_BODY)) continue;
        int hat=q->y-UNIT(SJ_HAT);
        /* A neighbouring hat at the same height must not steal a rider. */
        bool same_hat=land==SJ_SHOULDER && hat==ground && (int)j==p->support;
        if (q->y>prev && (land==SJ_AIR || hat<ground || same_hat)) {
            land=SJ_SHOULDER;
            ground=hat;
            support=(int)j;
        }
    }
    /* Follow a grounded carrier down the grass slope, just like walking. */
    bool riding=support>=0 && support==p->support && g->players[support].contact!=SJ_AIR;
    if (slope || riding || (land!=SJ_AIR && p->y+p->vy>=ground)) {
        if (p->contact==SJ_AIR) p->landing=AFTER_LAND;
        p->y=ground;
        p->vy=0;
        p->contact=land;
        p->support=support;
    } else {
        p->y+=p->vy;
        p->support=-1;
        p->contact=SJ_AIR;
    }
}

void sj_motion(sj_game_t *g)
{
    unsigned order[SJ_MAX], rising=0;
    int delta[SJ_MAX]={0};
    for (unsigned i=0; i<g->count; ++i) {
        sj_player_t *p=&g->players[i];
        prepare(g,p);
        if (p->vy<0) rising|=BIT(i);
        unsigned j=i;
        while (j && g->players[order[j-1]].y<p->y) {
            order[j]=order[j-1];
            --j;
        }
        order[j]=i;
    }
    for (unsigned j=0; j<g->count; ++j) horizontal(g,order[j],delta);
    /* Leading edge first in each direction. Hats are resolved after their
     * owners, so a stack cannot sink into itself or launch its passengers. */
    for (unsigned j=g->count; j-- > 0;)
        if (rising&BIT(order[j])) rise(g,order[j]);
    for (unsigned j=0; j<g->count; ++j)
        if (!(rising&BIT(order[j]))) descend(g,order[j]);
}
