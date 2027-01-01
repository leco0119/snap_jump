// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include "include/freight.h"
#include "include/factory.h"
#include <stdlib.h>

enum { FR_SETTLE=16, FR_TRAVEL=2, FR_PUSH=2, FR_SINK=78 };

static void freight_camera(sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    int x=0,y=FR_LOW;
    if (w->stage<FR_SORT) {
        /* Reveal the landing and its jump mark before walkers set off. */
        x=w->x-48-w->travel*4/5;
        y-=w->travel;
    } else if (w->stage<FR_ROOF) {
        x=434;
        /* Both landings fit in one view. Keep the clutch, the passengers
         * and the teeth below them visible throughout the crossing. */
        /* Give the passengers waiting on the high pedal headroom below
         * the jump pads. The bottom car and exposed teeth stay in view. */
        y=FR_MID-40;
    } else {
        for (unsigned i=0;i<g->count;++i) {
            const sj_player_t *p=&g->players[i];
            if (x<p->x/SJ_SUB) x=p->x/SJ_SUB;
        }
        y=x>FR_SECOND ? FR_TOP+18 : FR_HIGH;
        x+=26;
    }
    sj_works_camera(g,x,y-102,FR_HEIGHT);
    if (w->stage==FR_ROOF) {
        /* The lead hat can reach step one before the camera settles. */
        for (unsigned i=0;i<g->count;++i) {
            int edge=g->players[i].y/SJ_SUB-156;
            if (g->factory.camera_y>edge) g->factory.camera_y=edge;
        }
    }
}

void sj_freight_init(sj_game_t *g)
{
    g->width=FR_WIDTH;
    g->exit=FR_FINISH;
    g->works.x=FR_START;
    g->works.y=FR_LOW;
    g->works.target=FR_SLOT;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        p->x=UNIT(FR_START-FR_GAP-(int)i*SJ_BODY);
        p->y=UNIT(FR_LOW);
    }
    g->factory.camera_y=FR_HEIGHT-SJ_SIZE;
    freight_camera(g);
}

static void stop_right(int *right, int edge)
{
    if (*right>UNIT(edge)) *right=UNIT(edge);
}

static void stop_left(int *left, int edge)
{
    if (*left<UNIT(edge)) *left=UNIT(edge);
}

void sj_freight_bounds(const sj_game_t *g, const sj_player_t *p, int *left, int *right)
{
    const sj_works_t *w=&g->works;
    int x=p->x/SJ_SUB;
    if (w->stage<FR_SORT) {
        stop_right(right,FR_END);
        if (w->stage==FR_LOAD && p->y>UNIT(FR_LOW-FR_CRATE)) {
            if (x<w->x) stop_right(right,w->x-FR_GAP);
            else stop_left(left,w->x+FR_GAP);
        }
    } else if (w->stage==FR_ROOF) {
        if (p->y>UNIT(FR_HIGH-FR_STEP)) stop_right(right,FR_FIRST-SJ_BODY/2);
        else if (p->y>UNIT(FR_TOP)) stop_right(right,FR_SECOND-SJ_BODY/2);
    } else {
        stop_left(left,FR_GUARD);
        if (w->stage==FR_SORT) stop_right(right,FR_END);
        if (p->y<=UNIT(FR_HIGH)) stop_right(right,FR_GATE);
    }
}

sj_contact_t sj_freight_floor(const sj_game_t *g, const sj_player_t *p, int *y)
{
    const sj_works_t *w=&g->works;
    int x=p->x/SJ_SUB;
    if (w->stage==FR_LOAD) {
        if (abs(p->x-UNIT(w->x))<UNIT(FR_GAP) && p->y<=UNIT(FR_LOW-FR_CRATE)) {
            *y=UNIT(FR_LOW-FR_CRATE);
            return SJ_STAIR;
        }
        *y=UNIT(FR_LOW);
        return SJ_GROUND;
    }
    if (w->stage==FR_ENGINE) {
        if (x<FR_BAY && w->travel) return SJ_AIR;
        *y=UNIT(FR_LOW-w->travel);
        return x>=FR_BAY ? SJ_DECK : SJ_GROUND;
    }
    if (w->stage==FR_ROOF) {
        if (x<FR_GEAR) return SJ_AIR;
        int rise=x>=FR_SECOND ? 2*FR_STEP : x>=FR_FIRST ? FR_STEP : 0;
        *y=UNIT(FR_HIGH-rise);
        return SJ_HILL;
    }
    if (x<FR_EDGE) {
        *y=UNIT(FR_LEDGE);
        return SJ_STAIR;
    }
    if (x>=FR_EXIT && p->y<=UNIT(FR_HIGH)) {
        *y=UNIT(FR_HIGH);
        return SJ_HILL;
    }
    if (x>=FR_GEAR && x<FR_EXIT && !(w->flags&FR_FOLD) && p->y<=UNIT(FR_MID-w->travel)) {
        *y=UNIT(FR_MID-w->travel);
        return SJ_DECK;
    }
    if (x<FR_EXIT || w->stage!=FR_SORT) return SJ_AIR;
    *y=UNIT(FR_MID);
    return SJ_GROUND;
}

static sj_contact_t freight_base(const sj_game_t *g, const sj_player_t *p)
{
    for (unsigned i=0;i<g->count && p->support>=0;++i) p=&g->players[p->support];
    return p->contact;
}

/* Never assign a role by seat number. Whoever is nearest the gears when
 * the orange car docks has the shortest run to the brake. */
static unsigned guards(const sj_game_t *g)
{
    unsigned mask=0;
    for (unsigned j=0;j<g->count/2;++j) {
        int best=FR_WIDTH+1;
        unsigned seat=0;
        for (unsigned i=0;i<g->count;++i) {
            int x=g->players[i].x/SJ_SUB;
            if (!(mask&BIT(i)) && x<best) {
                seat=i;
                best=x;
            }
        }
        mask|=BIT(seat);
    }
    return mask;
}

static void read_push(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    w->held=sj_pushers(g,w->x-FR_GAP,-1);
    w->done=sj_pushers(g,w->x+FR_GAP,1);
    w->speed=(int)sj_total(w->held)-(int)sj_total(w->done);
}

/* Advance the moving face, its lid and any passengers before walking.
 * A chain of touching players on the opposite side is pushed as a unit. */
static void push_load(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    read_push(g);
    int need=(int)g->count/2;
    int dir=w->speed>=need ? 1 : w->speed<=-need ? -1 : 0;
    if (!dir || (dir<0 && w->x==FR_START)) return;
    w->x+=dir*FR_PUSH;
    int shift[SJ_MAX]={0};
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        if (freight_base(g,p)==SJ_STAIR) shift[i]=UNIT(FR_PUSH);
        else if (dir*(p->x-UNIT(w->x))>=0 && p->y>UNIT(FR_LOW-FR_CRATE))
            shift[i]=limit(UNIT(FR_GAP)-dir*(p->x-UNIT(w->x)),0,UNIT(FR_PUSH));
    }
    sj_push_line(g,dir,shift);
}

static void freight_ride(sj_game_t *g, int delta)
{
    sj_works_t *w=&g->works;
    if (delta==0) return;
    w->travel+=delta;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        if (w->flags&FR_FOLD) continue;
        if (freight_base(g,p)==SJ_DECK) p->y-=UNIT(delta);
        else if (delta>0 && p->contact==SJ_AIR && p->vy>=0) {
            int x=p->x/SJ_SUB;
            if (w->stage==FR_ENGINE && x<FR_BAY) continue;
            if (w->stage!=FR_ENGINE && (x<FR_GEAR || x>=FR_EXIT)) continue;
            int y=UNIT((w->stage==FR_ENGINE ? FR_LOW : FR_MID)-w->travel);
            if (p->y>y && p->y<=y+UNIT(delta)) p->y=y;
        }
    }
}

static void freight_next(sj_game_t *g)
{
    ++g->works.stage;
    g->works.timer=0;
    g->works.held=g->works.done=0;
    g->works.flags=0;
    g->works.speed=0;
    g->charge=0;
}

/* Downstairs the guards keep pressure on the clutch. Once upstairs,
 * the first passengers shift to the far end to send the empty car back. */
static void freight_scan(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    w->held=w->done=0;
    unsigned upstairs=0;
    bool stranded=false;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        int x=p->x/SJ_SUB;
        sj_contact_t base=freight_base(g,p);
        if (p->contact==SJ_HILL && x>=FR_ROOF_PAD) upstairs|=BIT(i);
        if (w->stage==FR_ENGINE) {
            if (base==SJ_DECK && x>=FR_BAY) w->done|=BIT(i);
        } else if (w->stage<FR_RETURN) {
            if (p->contact==SJ_STAIR && x<=FR_PEDAL_END) w->held|=BIT(i);
            if (base==SJ_DECK || base==SJ_HILL) w->done|=BIT(i);
        } else if (w->stage<FR_ROOF) {
            /* A returning passenger may jump onto the roof before the
             * cabin reaches its stop. Keep their seat counted as delivered
             * but never let that landing replace a worker on the clutch. */
            if (w->team&BIT(i)) {
                if (base==SJ_DECK || base==SJ_HILL) w->done|=BIT(i);
            } else if (p->contact==SJ_HILL && x>=FR_ROOF_PAD) w->held|=BIT(i);
            else if (base==SJ_STAIR) stranded=true;
        } else if (base==SJ_HILL && x>=FR_FINISH) w->done|=BIT(i);
    }
    if (stranded) {
        /* A rider can actually jump back to the left ledge. Return to
         * the first clutch rather than requiring a missing roof operator. */
        w->stage=FR_OUT;
        w->held=0;
        w->done=upstairs;
    } else if (w->stage==FR_OUT && w->travel==FR_RISE && sj_total(upstairs)==g->count-g->count/2) {
        w->team=squad(g)^upstairs;
        freight_next(g);
        w->held=upstairs;
    }
}

static bool freight_danger(sj_game_t *g)
{
    unsigned stage=g->works.stage;
    if (stage==FR_LOAD || (stage==FR_ENGINE && !g->works.travel)) return false;
    int y=fr_pit_height(stage), start=fr_pit_start(stage), count=fr_pit_count(stage);
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=&g->players[i];
        bool hit=stage>=FR_SORT && stage<FR_ROOF &&
                 sj_touches_gear(p,FR_TOOTH_X,FR_TOOTH_Y,FR_TOOTH_R);
        if (p->y>=UNIT(y-FR_PIT_R)) {
            int nearest=limit((p->x/SJ_SUB-start+FR_PIT_R)/(2*FR_PIT_R),0,count-1);
            hit=hit || sj_touches_gear(p,start+2*nearest*FR_PIT_R,y,FR_PIT_R);
        }
        if (hit || p->y>UNIT(y+FR_PIT_R)) sj_factory_hit(g,i);
    }
    return g->retry!=0;
}

void sj_freight_step(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    unsigned guards_needed=g->count/2, passengers=g->count-guards_needed;
    if (w->stage==FR_LOAD) push_load(g);
    else if (w->stage==FR_ENGINE) {
        w->y=limit(w->y+3,FR_LOW,FR_LOW+FR_SINK);
        if (w->y==FR_LOW+FR_SINK && w->done==squad(g))
            freight_ride(g,FR_TRAVEL);
    } else if (w->stage==FR_OUT || w->stage==FR_PICKUP || w->stage==FR_RETURN) {
        bool outbound=w->stage==FR_OUT;
        bool powered=outbound ? sj_total(w->held)>=guards_needed && sj_total(w->done)>=passengers :
                     w->stage==FR_PICKUP && sj_total(w->held)>=passengers && sj_total(w->done)>=guards_needed;
        int target=powered ? FR_RISE : 0;
        if (w->stage==FR_RETURN && sj_total(w->held)<passengers) target=FR_RISE;
        freight_ride(g,limit(target-w->travel,-FR_TRAVEL,FR_TRAVEL));
    }
    sj_motion(g);
    if (freight_danger(g)) {
        freight_camera(g);
        return;
    }
    if (w->stage==FR_LOAD) {
        read_push(g);
        if (w->x==FR_SLOT) freight_next(g);
    } else {
        freight_scan(g);
        /* The two halves of the floor fold away when the clutch releases
         * above the pit. Jumping passengers only slow the motor. They
         * never open the floor as long as the operators hold their pad. */
        if ((w->stage==FR_OUT || w->stage==FR_PICKUP) && w->travel) {
            unsigned need=w->stage==FR_OUT ? guards_needed : passengers;
            w->flags=sj_total(w->held)<need ? FR_FOLD : 0;
        } else w->flags=0;
        if (w->stage==FR_ENGINE && w->travel==FR_ENGINE_RISE && w->done==squad(g)) {
            freight_next(g);
            w->travel=0;
            w->team=guards(g);
        } else if (w->stage==FR_SORT) {
            w->team=guards(g);
            if (sj_total(w->held)==guards_needed && sj_total(w->done)==passengers) {
                if (++g->charge>=FR_SETTLE) {
                    unsigned guards_on_pad=w->held;
                    freight_next(g);
                    w->held=w->team=guards_on_pad;
                    w->done=squad(g)^w->held;
                }
            } else g->charge=0;
        } else if (w->stage==FR_RETURN && !w->travel) {
            unsigned relay=w->held;
            freight_next(g);
            w->held=relay;
        } else if (w->stage==FR_PICKUP && w->travel==FR_RISE && (w->held|w->done)==squad(g)) {
            freight_next(g);
        } else if (w->stage==FR_ROOF) {
            g->ready=w->done;
            if (g->ready==squad(g)) g->won=true;
        }
    }
    freight_camera(g);
}

static unsigned freight_jump(const sj_player_t *p)
{
    return p->contact==SJ_AIR ? (p->vy<0 ? SJ_JUMP : 0) : (p->keys&SJ_JUMP ? 0 : SJ_JUMP);
}

static unsigned freight_push_keys(const sj_game_t *g, unsigned i)
{
    const sj_player_t *p=&g->players[i], *human=&g->players[g->active];
    int box=UNIT(g->works.x);
    if (p->x>=box) return 0;
    unsigned ahead=0;
    int closest=box-UNIT(FR_GAP)+UNIT(SJ_BODY);
    for (unsigned j=0;j<g->count;++j) {
        const sj_player_t *q=&g->players[j];
        if (q->x<=p->x || q->x>=box || q->contact!=SJ_GROUND) continue;
        if (q->x<closest) closest=q->x;
        if (j!=g->active) ++ahead;
    }
    bool thrust=human->x<box && human->contact==SJ_GROUND &&
                (human->keys&(SJ_LEFT|SJ_RIGHT))==SJ_RIGHT;
    if (thrust || ahead+(unsigned)(human->x<box)<g->count/2 ||
        closest-p->x>UNIT(SJ_BODY+FG_REACH)) return SJ_RIGHT;
    return 0;
}

/* The cabin accepts a stack. The wall switches require separate boots.
 * Step off towards the inside of the switch, then brake during the fall
 * so the rider doesn't turn straight back onto the same hat. */
unsigned sj_freight_keys(const sj_game_t *g, unsigned seat)
{
    const sj_works_t *w=&g->works;
    const sj_player_t *p=&g->players[seat];
    int x=p->x/SJ_SUB;
    bool guard=(w->team&BIT(seat))!=0;
    if (sj_stacked_on_pad(g,seat)) {
        if (x>=FR_EXIT) return x>FR_ROOF_PAD+SJ_BODY/3 ? SJ_LEFT : SJ_RIGHT;
        return x<FR_PEDAL_END-SJ_BODY/3 ? SJ_RIGHT : SJ_LEFT;
    }
    if (p->contact==SJ_AIR && p->vy>0 && w->stage>=FR_SORT && w->stage<=FR_PICKUP &&
        ((x>=FR_EXIT && p->vx<0) || (x<FR_EDGE && p->vx>0 && w->stage<=FR_OUT))) return 0;
    switch (w->stage) {
    case FR_LOAD:
        return freight_push_keys(g,seat);
    case FR_ENGINE:
        return x<FR_BAY+32 ? SJ_RIGHT : 0;
    case FR_SORT:
    case FR_OUT:
        if (guard) {
            if (x<=FR_PEDAL_END && p->contact==SJ_STAIR) return SJ_LEFT;
            unsigned leap=x<=FR_LEAP_LEFT && p->contact!=SJ_STAIR ? freight_jump(p) : 0;
            return SJ_LEFT|leap;
        }
        if (p->contact==SJ_HILL) return SJ_RIGHT;
        if (w->stage==FR_OUT && x<FR_GEAR)
            return w->travel ? 0 : SJ_RIGHT|(x>=FR_LEAP_RIGHT ? freight_jump(p) : 0);
        if (w->travel==FR_RISE) return SJ_RIGHT;
        return !w->travel && x>FR_BOARD ? SJ_LEFT : 0;
    case FR_RETURN:
        if (guard) return SJ_LEFT;
        if (p->contact==SJ_AIR || p->contact==SJ_SHOULDER)
            return x>FR_ROOF_PAD+20 ? SJ_LEFT : 0;
        return SJ_RIGHT;
    case FR_PICKUP:
        if (!guard) return SJ_RIGHT;
        if (freight_base(g,p)==SJ_DECK || x>=FR_BOARD) return 0;
        return SJ_RIGHT|(x>=FR_LEAP_RIGHT && x<FR_GEAR ? freight_jump(p) : 0);
    default:
        return SJ_RIGHT|((x>=FR_FIRST-46 && x<FR_FIRST) ||
                        (x>=FR_SECOND-46 && x<FR_SECOND) || p->contact==SJ_AIR ? freight_jump(p) : 0);
    }
}
