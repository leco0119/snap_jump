// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include "include/switch.h"
#include <stdlib.h>

/* 4-2. The parcel travels in the enclosed conveyor below the two crews.
 * Distances are measured from the current loading end, in whole pixels. */
enum { SW_CAMERA_TOP=SW_HEIGHT-SJ_SIZE-22 };

static bool on_lower(const sj_game_t *g, const sj_player_t *p)
{
    return (g->works.team&BIT(p-g->players))!=0;
}

static bool launching(const sj_works_t *w)
{
    return w->stage==SW_WAIT || w->stage==SW_RETURN;
}

/* A rider cannot get off a hat if the closed piston is on one side
 * and the shared camera is on the other. Leave the launch plate in view
 * until both pairs of boots are on it. The lead crew can still pin the
 * view by running too far ahead, in which case they must make room. */
static bool launch_stack(const sj_game_t *g)
{
    if (g->works.stage!=SW_WAIT || g->works.misses) return false;
    unsigned back=g->works.direction>0?SJ_LEFT:SJ_RIGHT;
    for (unsigned j=0;j<g->count;++j) {
        const sj_player_t *p=&g->players[j];
        if (on_lower(g,p) && (p->keys&back) && sj_stacked_on_pad(g,j)) return true;
    }
    return false;
}

static void watch(sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    int x=w->stage==SW_RACE ? w->x : w->target;
    if (w->stage>=SW_DOCK) x=sw_world(w,SW_SWITCH);
    for (unsigned i=0; i<g->count; ++i) {
        int leading=g->players[i].x/SJ_SUB;
        if (w->direction*(leading-x)>0) x=leading;
    }
    int focus=SW_SEND-SW_BOARD+SJ_SIZE/2-SJ_EDGE;
    if (launch_stack(g) && sw_world(w,x)>focus) x=sw_world(w,focus);
    sj_works_camera(g,x,SW_CAMERA_TOP+SJ_SIZE/2,SW_HEIGHT);
}

static void prepare_run(sj_game_t *g, int direction)
{
    sj_works_t *w=&g->works;
    unsigned loaders=direction>0 ? BIT(g->count/2)-1 : squad(g)^w->team;
    *w=(sj_works_t){.direction=direction,.team=loaders,.y=SW_START_Y};
    w->target=w->x=sw_world(w,SW_SEND);
    g->ready=g->charge=0;
}

void sj_switch_init(sj_game_t *g)
{
    g->width=SW_WIDTH;
    g->exit=SW_WIDTH-SW_SWITCH;
    g->factory.camera_y=SW_CAMERA_TOP;
    prepare_run(g,1);
    for (unsigned i=0; i<g->count; ++i) {
        sj_player_t *p=&g->players[i];
        bool lower=on_lower(g,p);
        int rank=lower ? (int)i : (int)(i-g->count/2);
        p->x=UNIT((lower?90:151)-rank*33);
        p->y=UNIT(lower?SW_BOTTOM:SW_TOP);
        p->contact=lower?SJ_DECK:SJ_STAIR;
    }
    watch(g);
}

/* Only the launch piston closes the runway. Flags at the lifts are paint. */
void sj_switch_bounds(const sj_game_t *g, const sj_player_t *p, int *left, int *right)
{
    const sj_works_t *w=&g->works;
    bool loader=on_lower(g,p);
    int y=loader?SW_BOTTOM:SW_TOP;
    int end=SW_WIDTH-SJ_EDGE;
    int begin=SJ_EDGE;
    if (loader && launching(w)) {
        if (!w->misses) end=SW_SEND;
        else if (sw_world(w,p->x/SJ_SUB)>=SW_CATCH) begin=SW_CATCH;
    }
    int lo=UNIT(w->direction>0?begin:SW_WIDTH-end);
    int hi=UNIT(w->direction>0?end:SW_WIDTH-begin);
    /* The vertical faces only catch someone *below* an actual lip.
     * There is no guard rail across the opening. */
    if (w->stage!=SW_SWAP && p->y>UNIT(y)) {
        for (int k=0,gap; (gap=sw_gap(w,loader,k)); ++k) {
            int x=UNIT(sw_world(w,gap));
            if (abs(p->x-x)>=UNIT(SW_GAP)) continue;
            if (lo<x-UNIT(SW_GAP-SW_TOE)) lo=x-UNIT(SW_GAP-SW_TOE);
            if (hi>x+UNIT(SW_GAP-SW_TOE)) hi=x+UNIT(SW_GAP-SW_TOE);
        }
    }
    if (*left<lo) *left=lo;
    if (*right>hi) *right=hi;
}

sj_contact_t sj_switch_floor(const sj_game_t *g, const sj_player_t *p, int *y)
{
    const sj_works_t *w=&g->works;
    bool loader=on_lower(g,p);
    *y=UNIT(sw_height(w,loader));
    int along=w->direction>0?p->x:UNIT(SW_WIDTH)-p->x;
    int edge=sw_end(loader);
    if (along>=UNIT(edge+SW_LIP)) return SJ_AIR;
    if (w->stage==SW_SWAP) {
        if (along<=UNIT(edge-SW_BOARD-SW_LIP)) return SJ_AIR;
        return loader?SJ_DECK:SJ_STAIR;
    }
    for (int k=0,gap; (gap=sw_gap(w,loader,k)); ++k)
        if (abs(p->x-UNIT(sw_world(w,gap)))<UNIT(SW_GAP-SW_TOE)) return SJ_AIR;
    return loader?SJ_DECK:SJ_STAIR;
}

static void plates(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    int start=w->misses ? SW_CATCH : SW_SEND-SW_BOARD;
    int end=start+sw_launch_width(w);
    w->held=w->done=w->flags=0;
    for (unsigned i=0; i<g->count; ++i) {
        const sj_player_t *p=&g->players[i];
        bool lower=on_lower(g,p);
        int x=sw_world(w,p->x/SJ_SUB);
        if (p->contact==SJ_DECK && (launching(w) ? x>=start && x<=end :
                                   x>=SW_LOADER-SW_BOARD && x<=SW_LOADER))
            w->held|=BIT(i);
        if (p->contact==SJ_STAIR && x>=SW_SWITCH-SW_BOARD && x<=SW_SWITCH) w->done|=BIT(i);
        if (p->contact==SJ_AIR || w->stage==SW_SWAP) continue;
        for (int k=0,gap; (gap=sw_gap(w,lower,k)); ++k) {
            if (gap-x>=SW_GAP-SW_TOE && gap-x<=SW_CUE)
                w->flags|=BIT(i);
        }
    }
    g->ready=w->done|(launching(w)?0:w->held);
}

static void next_stage(sj_works_t *w, unsigned stage)
{
    w->stage=stage;
    w->timer=0;
}

static bool stopped(const sj_game_t *g)
{
    for (unsigned i=0;i<g->count;++i)
        if (g->players[i].vx) return false;
    return true;
}

/* Both contacts must stay closed through the fork. Keep checking while
 * docking so nobody can win or start the lift in midair. */
static void update_latch(sj_game_t *g)
{
    unsigned need=sw_hold(&g->works);
    if (g->ready!=squad(g)) g->charge=0;
    else if (g->charge<need) ++g->charge;
}

static void advance_cargo(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    int start=w->misses?SW_CATCH:SW_SEND;
    int x,y,t=(int)w->timer;
    if (w->stage==SW_RACE || w->stage==SW_DOCK) update_latch(g);
    switch (w->stage) {
    case SW_WAIT:
        g->charge=w->held==w->team ? g->charge+1 : 0;
        if (g->charge>=SW_CHARGE) {
            g->charge=0;
            w->speed=w->misses ? 125 : w->direction>0 ? 215 : 240;
            next_stage(w,SW_RACE);
            plates(g);
        }
        return;
    case SW_RACE:
        x=limit(start+t*w->speed/100,start,SW_FORK);
        y=sw_rail(x);
        w->travel=100*(x-start)/(SW_FORK-start);
        if (x==SW_FORK) {
            if (g->charge==sw_hold(w)) {
                next_stage(w,SW_DOCK);
            } else {
                g->charge=0;
                ++w->misses;
                w->target=sw_world(w,SW_CATCH);
                next_stage(w,SW_RETURN);
                plates(g);
            }
        }
        break;
    case SW_RETURN:
        /* Drop through the red siding, ride the return belt, rise into
         * the local launcher. The first delivery stays complete. */
        x=SW_FORK-(SW_FORK-SW_CATCH)*limit(t-18,0,48)/48;
        y=SW_FORK_Y+(SW_CHUTE-SW_FORK_Y)*limit(t,0,18)/18
          -(SW_CHUTE-sw_rail(SW_CATCH))*limit(t-66,0,26)/26;
        w->travel=100*(SW_RETURN_TICKS-t)/SW_RETURN_TICKS;
        if (t>=SW_RETURN_TICKS) next_stage(w,SW_WAIT);
        break;
    default:
        t=limit(t,0,SW_CROSS_TICKS);
        x=SW_FORK+(SW_BIN-SW_FORK)*t/SW_CROSS_TICKS;
        y=SW_FORK_Y-(SW_FORK_Y-SW_START_Y)*t/SW_CROSS_TICKS;
        if (t==SW_CROSS_TICKS && g->charge==sw_hold(w) && stopped(g)) {
            if (w->direction<0) g->won=true;
            else next_stage(w,SW_SWAP);
        }
        break;
    }
    w->x=sw_world(w,x);
    w->y=y;
}

/* Apply the car delta only to passengers, including riders on hats.
 * A jumper keeps their own velocity and can miss a moving floor. */
static void move_cars(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    if (w->timer==SW_SWAP_TICKS) return;
    int before=sw_height(w,true);
    ++w->timer;
    int dy=UNIT(sw_height(w,true)-before);
    w->x=SW_BIN-(SW_BIN+SW_SEND-SW_WIDTH)*(int)w->timer/SW_SWAP_TICKS;
    w->y=SW_START_Y;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        const sj_player_t *base=p;
        int landing;
        for (unsigned n=0;n<g->count && base->support>=0;++n)
            base=&g->players[base->support];
        if (base->contact==SJ_DECK) p->y+=dy;
        else if (base->contact==SJ_STAIR) p->y-=dy;
        else if (p->vy>=0 && p->y<=UNIT(before) && p->y>UNIT(sw_height(w,true)) &&
                 on_lower(g,p) && sj_switch_floor(g,p,&landing)!=SJ_AIR)
            p->y=landing;
    }
}

void sj_switch_step(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    if (w->stage==SW_SWAP) move_cars(g);
    else if (w->timer || w->stage || g->players[g->active].keys) ++w->timer;
    sj_motion(g);
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        bool lower=on_lower(g,p);
        int ceiling=UNIT(SW_TOP+SJ_HAT+SW_LIVE+10);
        if (w->stage!=SW_SWAP && lower && p->y<ceiling && p->vy<0) {
            p->y=ceiling;
            p->vy=0;
        }
        if (p->y>=UNIT(sw_height(w,lower)+SW_LIVE)) sj_factory_hit(g,i);
    }
    if (g->retry) return;
    plates(g);
    if (w->stage!=SW_SWAP) advance_cargo(g);
    else if (w->timer==SW_SWAP_TICKS && g->ready==squad(g) && stopped(g)) {
        for (unsigned i=0;i<g->count;++i) {
            sj_player_t *p=&g->players[i];
            p->face=-1;
            p->contact=on_lower(g,p)?SJ_STAIR:SJ_DECK;
        }
        prepare_run(g,-1);
    }
    watch(g);
}

/* Aim for distinct opposing seats by physical order. The player never
 * receives these inputs. Leave braking distance before the open edge. */
static unsigned park(const sj_game_t *g,unsigned i,int x,unsigned forward,unsigned back)
{
    const sj_player_t *p=&g->players[i];
    bool lower=on_lower(g,p);
    int ahead=0, crew=0;
    for (unsigned j=0;j<g->count;++j) {
        const sj_player_t *q=&g->players[j];
        if (on_lower(g,q)!=lower) continue;
        ++crew;
        if ((q->x-p->x)*g->works.direction>0 || (q->x==p->x && j<i)) ++ahead;
    }
    int spacing=SJ_BODY+2;
    int target=sw_end(lower)-(SW_BOARD-(crew-1)*spacing)/2-ahead*spacing;
    if (p->contact==SJ_SHOULDER) return x>=target?back:forward;
    if (x>target+6) return back;
    return x<target-5?forward:0;
}

unsigned sj_switch_keys(const sj_game_t *g, unsigned i)
{
    const sj_works_t *w=&g->works;
    const sj_player_t *p=&g->players[i];
    if (!w->timer && w->stage==SW_WAIT && !g->players[g->active].keys) return 0;
    unsigned forward=w->direction>0?SJ_RIGHT:SJ_LEFT;
    unsigned back=w->direction>0?SJ_LEFT:SJ_RIGHT;
    int x=sw_world(w,p->x/SJ_SUB);
    bool lower=on_lower(g,p);
    if (!lower && launch_stack(g)) {
        int ahead=0;
        for (unsigned j=0;j<g->count;++j) {
            const sj_player_t *q=&g->players[j];
            if (!on_lower(g,q) && (q->x-p->x)*w->direction>0) ++ahead;
        }
        int stop=SW_SEND-SW_BOARD+SJ_SIZE-2*SJ_EDGE-ahead*(SJ_BODY+2);
        if (x>=stop) return x>stop+5?back:0;
    }
    if ((!lower || !launching(w)) && x>=sw_end(lower)-SW_BOARD-SW_MARGIN)
        return park(g,i,x,forward,back);
    if (w->stage==SW_SWAP) return forward;
    if (on_lower(g,p) && launching(w) && w->misses && x>=SW_CATCH) {
        /* A team can approach the recovery pad from either side. Leave
         * one body width for each colleague who is still catching up. */
        int spot=SW_CATCH;
        for (unsigned j=0;j<g->count;++j) {
            const sj_player_t *q=&g->players[j];
            if ((w->team&BIT(j)) && w->direction*(p->x-q->x)>0) spot+=SJ_BODY;
        }
        if (p->contact==SJ_SHOULDER) return x>=spot?back:forward;
        return x>spot+10 ? back : x<spot+3 ? forward : 0;
    }
    if (lower && launching(w) && p->contact==SJ_SHOULDER && x>SW_SEND-SW_BOARD) return back;
    if (lower && launching(w) && !w->misses && p->contact==SJ_AIR &&
        p->vy>0 && p->vx*w->direction<0) return 0;
    bool jump=(w->flags&BIT(i)) && !(p->keys&SJ_JUMP);
    if (jump) {
        /* The shared camera can stop just over a gap while a human
         * waits on the other floor. Do not launch into that boundary.
         * Reserve one landing space per runner ahead in this lane. */
        int edge=w->direction>0?g->camera+SJ_SIZE-SJ_EDGE:SW_WIDTH-g->camera-SJ_EDGE;
        int gap=sw_gap(w,on_lower(g,p),0);
        if (gap<x) gap=sw_gap(w,on_lower(g,p),1);
        int need=gap+SW_GAP;
        for (unsigned j=0;j<g->count;++j) {
            const sj_player_t *q=&g->players[j];
            int ahead=sw_world(w,q->x/SJ_SUB);
            if (ahead<=x || on_lower(g,p)!=on_lower(g,q)) continue;
            /* A person may release the direction mid-jump, or stop on
             * the striped lip to plan. Let them clear the opening first. */
            if (j==g->active && ahead<gap+SW_GAP) return 0;
            if (ahead<gap && q->contact!=SJ_AIR && q->still) return 0;
            need+=SJ_BODY;
        }
        if (edge<need) return 0;
    }
    return forward|(jump || (p->contact==SJ_AIR && p->vy<0)?SJ_JUMP:0);
}
