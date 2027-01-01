// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include "include/brake.h"
#include <stdlib.h>

/* All horizontal comparisons on an active belt run from the starting
 * brake toward the receiving brake, regardless of the physical floor. */
static int distance(const sj_game_t *g, const sj_player_t *p)
{
    return g->works.direction>0 ? p->x : UNIT(SJ_SIZE)-p->x;
}

static void camera(sj_game_t *g)
{
    const sj_works_t *w=&g->works;
    /* Keep the wheel above the on-screen jump button. Pan ahead as the
     * team drops into the pit, before the first crossing starts. */
    int centre=w->y+SJ_SIZE/2-BK_VIEW_FOOT;
    if (w->stage==BK_ENTER) centre=w->y+32;
    else if (w->stage==BK_DESCEND) centre+=BK_BOTTOM-BK_MIDDLE;
    else if (w->timer) centre-=bk_landing(w->stage)+w->travel;
    sj_works_camera(g,SJ_SIZE/2,centre,BK_HEIGHT);
}

void sj_brake_init(sj_game_t *g)
{
    g->width=SJ_SIZE;
    g->exit=BK_FINISH;
    g->works.direction=1;
    g->works.y=BK_START;
    g->works.x=BK_HATCH;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *p=&g->players[i];
        p->x=UNIT(SJ_EDGE+(int)(g->count-i-1)*(SJ_BODY+1));
        p->y=UNIT(BK_START);
        p->contact=SJ_DECK;
    }
    g->factory.camera_y=BK_START+32-SJ_SIZE/2;
    camera(g);
}

static int tread_height(const sj_works_t *w,const sj_player_t *p)
{
    if (bk_middle(w->stage) && p->x>=UNIT(BK_SPLIT)) return BK_PAD-(int)w->dip;
    return bk_lip(w->stage);
}

void sj_brake_bounds(const sj_game_t *g, const sj_player_t *p, int *left, int *right)
{
    const sj_works_t *w=&g->works;
    if (w->stage<BK_FIRST || w->stage==BK_ROOF) return;
    int lo=0, hi=SJ_SIZE;
    if (w->timer) lo=BK_SAFE;
    else if (p->y>UNIT(w->y-tread_height(w,p))) {
        hi=BK_NOSE-SJ_BODY/2;
        if (p->y>UNIT(w->y)) lo=BK_STEP+SJ_BODY/2;
    }
    else if (bk_middle(w->stage) && p->y>UNIT(w->y-BK_PAD)) hi=SJ_SIZE-BK_SPLIT;
    else if (p->y>UNIT(w->y-bk_landing(w->stage))) hi=BK_SECOND-SJ_BODY/2;
    else if (w->stage==BK_SEND && w->flap<BK_OPEN &&
             distance(g,p)<=UNIT(BK_SECOND-SJ_BODY/2)) {
        /* The upright leaf stops a jump from this side. Do not push a
         * worker back through the hinge once they have cleared its lip. */
        hi=BK_SECOND-SJ_BODY/2;
    }
    int west=w->direction>0 ? lo : SJ_SIZE-hi;
    int east=w->direction>0 ? hi : SJ_SIZE-lo;
    if (*left<UNIT(west)) *left=UNIT(west);
    if (*right>UNIT(east)) *right=UNIT(east);
}

sj_contact_t sj_brake_floor(const sj_game_t *g, const sj_player_t *p, int *y)
{
    const sj_works_t *w=&g->works;
    int d=distance(g,p);
    if (w->stage<BK_FIRST) {
        *y=UNIT(w->y);
        if (d>=UNIT(BK_HATCH) || p->y>*y)
            *y=UNIT(w->stage==BK_ENTER ? BK_MIDDLE : BK_BOTTOM);
        return SJ_DECK;
    }
    *y=UNIT(w->y);
    if (w->stage==BK_ROOF) return SJ_DECK;
    if (w->timer) {
        *y-=UNIT(bk_landing(w->stage)+w->travel);
        return SJ_DECK;
    }
    /* A heel can still land while it overlaps the upper step. When
     * moving backwards the whole body must clear its vertical face. */
    int toe=d+UNIT(SJ_BODY/2);
    if (toe>UNIT(BK_SECOND) && p->y<=UNIT(w->y-bk_landing(w->stage)))
        *y-=UNIT(bk_landing(w->stage));
    else if (toe>UNIT(BK_NOSE) && p->y<=UNIT(w->y-tread_height(w,p)))
        *y-=UNIT(tread_height(w,p));
    else if (d>=UNIT(BK_STEP+SJ_BODY/2)) return SJ_AIR;
    return *y<UNIT(w->y) && d<UNIT(BK_SAFE) ? SJ_BRIDGE : SJ_DECK;
}

/* A wide brake is a weight plate. Everyone in a tower rests on the
 * same pair of boots, including during descent and height transfers. */
static const sj_player_t *boots(const sj_game_t *g,const sj_player_t *p)
{
    for (unsigned i=0;i<g->count && p->support>=0;++i) p=&g->players[p->support];
    return p;
}

/* Stable physical order lets seats change jobs by jumping past each other. */
static void sort_line(const sj_game_t *g, unsigned *line)
{
    for (unsigned i=0;i<g->count;++i) {
        unsigned j=i;
        int t=distance(g,&g->players[i]);
        while (j && distance(g,&g->players[line[j-1]])>t) {
            line[j]=line[j-1];
            --j;
        }
        line[j]=i;
    }
}

static void contacts(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    bool taking_over=(w->stage&1)!=0;
    unsigned line[SJ_MAX];
    sort_line(g,line);
    w->team=w->held=w->flags=w->done=0;
    w->near_bar=w->far_bar=w->middle=0;
    for (unsigned k=0;k<g->count;++k) {
        unsigned i=line[k];
        const sj_player_t *p=boots(g,&g->players[i]);
        int d=distance(g,p);
        if ((taking_over ? g->count-1-k : k)<(unsigned)w->target) w->team|=BIT(i);
        if (d>=UNIT(BK_NOSE)) w->flags|=BIT(i);
        if (bk_middle(w->stage) && p->contact==SJ_BRIDGE && p->y>=UNIT(w->y-BK_PAD))
            w->middle|=BIT(i);
        if (p->contact!=SJ_DECK) continue;
        int bar=bk_bar((unsigned)w->target);
        if (taking_over ? d>=UNIT(SJ_SIZE-bar) : d<=UNIT(bar)) w->held|=BIT(i);
        int stop=taking_over ? BK_SAFE : SJ_SIZE-bk_bar(g->count-(unsigned)w->target);
        if (d>=UNIT(stop)) w->done|=BIT(i);
        if (bk_middle(w->stage)) {
            unsigned near_count=bk_near_count(g);
            if (d<=UNIT(bk_bar(near_count))) w->near_bar|=BIT(i);
            if (d>=UNIT(SJ_SIZE-bk_bar(g->count-near_count))) w->far_bar|=BIT(i);
        }
    }
    bool secure=sj_total(w->held)>=(unsigned)w->target;
    if (w->stage==BK_SEND && w->middle) secure=true;
    w->speed=secure ? 0 : -BK_WIND;
}

/* The front boot depresses the rear tread. The high step is reachable
 * from the front or from a shoulder, but the low boot cannot jump past
 * its partner. Removing the front foot lifts the relief crew back up. */
static void treads(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    if (!bk_middle(w->stage)) return;
    unsigned riders=0;
    bool front=false;
    for (unsigned i=0;i<g->count;++i) {
        if (!(w->middle&BIT(i))) continue;
        if (boots(g,&g->players[i])->x<UNIT(BK_SPLIT)) front=true;
        else riders|=BIT(i);
    }
    int target=front && w->stage==BK_SEND ? BK_DIP : 0;
    int dy=limit(target-(int)w->dip,-3,3);
    if (!dy) return;
    /* Do not lift a stack through a jumper landing on it. */
    for (unsigned i=0;i<g->count && dy<0;++i) {
        if (!(riders&BIT(i))) continue;
        const sj_player_t *p=&g->players[i];
        for (unsigned j=0;j<g->count;++j) {
            const sj_player_t *q=&g->players[j];
            if ((riders&BIT(j)) || q->y>=p->y || abs(q->x-p->x)>=UNIT(SJ_BODY)) continue;
            if (p->y+UNIT(dy)-q->y<UNIT(SJ_HAT)) return;
        }
    }
    w->dip=(unsigned)((int)w->dip+dy);
    for (unsigned i=0;i<g->count;++i)
        if (riders&BIT(i)) g->players[i].y+=UNIT(dy);
}

/* The yellow brake pulls the hinge upright. The central brake can hold
 * the belt independently, but the tongue only lowers once yellow lets go.
 * A stretched spring can stop the belt; it cannot turn this hinge. */
static void hinge(sj_works_t *w)
{
    if (w->stage==BK_RECEIVE) w->flap=BK_OPEN;
    else if (w->stage!=BK_SEND) w->flap=0;
    else if (w->middle && sj_total(w->near_bar)<(unsigned)w->target) {
        if (w->flap<BK_OPEN) ++w->flap;
    } else if (w->flap) --w->flap;
}

/* The extractor over a live conveyor pulls jumping bodies as well as
 * boots. Solve against the already moved neighbour before the normal
 * motion pass. The guard line never gets pushed through the end stop. */
static void rewind_belt(sj_game_t *g)
{
    unsigned line[SJ_MAX];
    sort_line(g,line);
    for (unsigned k=0;k<g->count;++k) {
        sj_player_t *p=&g->players[line[k]];
        int d=distance(g,p);
        if (d<=UNIT(BK_CUTTER) || d>=UNIT(BK_SAFE)) continue;
        int next=limit(d-UNIT(BK_WIND),UNIT(BK_CUTTER),d);
        for (unsigned j=0;j<k;++j) {
            const sj_player_t *q=&g->players[line[j]];
            if (abs(q->y-p->y)>=UNIT(SJ_HAT)) continue;
            int wall=distance(g,q)+UNIT(SJ_BODY);
            if (next<wall) next=wall;
        }
        p->x+=g->works.direction*limit(next-d,-UNIT(BK_WIND),0);
    }
}

/* The cutter's outer teeth share the exact centre and radius drawn in
 * bk_belt. Test the nearest point of the worker, not the whole shaft. */
static void check_cutter(sj_game_t *g)
{
    int x=g->works.direction>0 ? BK_CUTTER : SJ_SIZE-BK_CUTTER;
    for (unsigned i=0;i<g->count;++i) {
        if (sj_touches_gear(&g->players[i],x,g->works.y+BK_DEPTH,BK_RADIUS))
            sj_factory_hit(g,i);
    }
}

/* The middle spring pays out once, only after real pressure was lost.
 * Either plate can take the strain. Prefer the receiver if both land
 * together. A mere tap spends the spring even if pressure drops again. */
static bool stretch(sj_game_t *g, bool pressed)
{
    sj_works_t *w=&g->works;
    unsigned near_count=bk_near_count(g);
    bool far_full=sj_total(w->far_bar)>=g->count-near_count;
    bool near_full=sj_total(w->near_bar)>=near_count;
    bool center=w->stage==BK_SEND && w->middle;
    if (!w->misses && pressed && w->speed) {
        w->misses=1;
        w->tension=BK_TENSION;
    } else if (!w->tension) return false;
    else --w->tension;
    if (!near_full && !far_full && !center) {
        if (!w->tension) return false;
        w->speed=0;
        return true;
    }
    w->tension=0;
    w->rescue=far_full ? BK_FAR_SAVE : near_full ? BK_NEAR_SAVE : BK_MIDDLE_SAVE;
    w->stage=far_full ? BK_RECEIVE : BK_SEND;
    if (far_full) w->flap=BK_OPEN;
    w->target=(int)(far_full ? g->count-near_count : near_count);
    contacts(g);
    return false;
}

/* Both groups have to meet on the destination cage before it can rise. */
static void relay(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    contacts(g);
    bool pressed=!w->speed;
    if (w->tension) w->speed=0;
    else if (w->speed) rewind_belt(g);
    sj_motion(g);
    check_cutter(g);
    if (g->retry) return;
    contacts(g);
    treads(g);
    hinge(w);
    if (bk_middle(w->stage) && stretch(g,pressed)) return;
    if (!(w->stage&1)) {
        if (!w->speed && sj_total(w->done)==g->count-(unsigned)w->target) {
            ++w->stage;
            w->target=(int)g->count-w->target;
            contacts(g);
            if (w->stage==BK_RECEIVE) w->flap=BK_OPEN;
        }
    } else if (!w->speed && w->done==squad(g)) {
        w->timer=1;
    } else if (w->speed) {
        /* Let a guard hop on the landing. If they run back into the
         * extractor, only the original brake can still be reached. */
        unsigned safe=0;
        for (unsigned i=0;i<g->count;++i)
            if (distance(g,boots(g,&g->players[i]))>=UNIT(BK_SAFE)) ++safe;
        if (safe<(unsigned)w->target) {
            --w->stage;
            w->target=(int)g->count-w->target;
            contacts(g);
        }
    }
}

static void elevator(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    ++w->timer;
    w->travel+=BK_LIFT;
    for (unsigned i=0;i<g->count;++i) g->players[i].y-=UNIT(BK_LIFT);
    sj_motion(g);
    if (w->travel<bk_lift(w->stage)) return;
    w->y-=bk_landing(w->stage)+w->travel;
    w->travel=0;
    w->timer=0;
    w->direction=-w->direction;
    w->x=SJ_SIZE-w->x;
    w->flap=w->dip=0;
    if (++w->stage==BK_ROOF) {
        w->team=w->held=w->flags=w->done=0;
        w->target=0;
        w->x=g->exit;
    } else contacts(g);
}

static void descend_shaft(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    int low=w->stage==BK_ENTER ? BK_MIDDLE : BK_BOTTOM;
    sj_motion(g);
    w->done=0;
    for (unsigned i=0;i<g->count;++i) {
        const sj_player_t *p=boots(g,&g->players[i]);
        if (p->contact==SJ_DECK && p->y==UNIT(low) &&
            distance(g,p)>=UNIT(SJ_SIZE-BK_STEP+SJ_BODY/2)) w->done|=BIT(i);
    }
    if (w->done!=squad(g)) return;
    ++w->stage;
    w->done=0;
    w->y=low;
    w->direction=-w->direction;
    w->x=SJ_SIZE-BK_HATCH;
    if (w->stage==BK_FIRST) {
        w->x=BK_STEP;
        w->target=(int)g->count/2;
        contacts(g);
    }
}

void sj_brake_step(sj_game_t *g)
{
    sj_works_t *w=&g->works;
    if (w->stage<BK_FIRST) descend_shaft(g);
    else if (w->stage==BK_ROOF) {
        sj_motion(g);
        g->ready=0;
        for (unsigned i=0;i<g->count;++i) {
            const sj_player_t *p=boots(g,&g->players[i]);
            if (p->x<=UNIT(g->exit) && p->contact==SJ_DECK) g->ready|=BIT(i);
        }
        w->done=g->ready;
        g->won=g->ready==squad(g);
    } else if (w->timer) elevator(g);
    else relay(g);
    camera(g);
}

/* Queue for the two middle footprints. The leader moves to the far
 * footprint to leave the second one free. If the incoming player lands
 * on a hat instead, the rider gets the next jump and the base stays. */
static unsigned middle_keys(const sj_game_t *g, unsigned seat)
{
    const sj_works_t *w=&g->works;
    const sj_player_t *p=&g->players[seat];
    int d=distance(g,p)/SJ_SUB;
    if (p->contact==SJ_AIR) return SJ_LEFT|(p->vy<0 ? SJ_JUMP : 0);
    if (distance(g,boots(g,p))>=UNIT(BK_SECOND)) return SJ_LEFT;
    unsigned count=sj_total(w->middle);
    if (w->middle&BIT(seat)) {
        if (count==1) return SJ_LEFT;
        if (w->flap<BK_OPEN) return 0;
        for (unsigned j=0;j<g->count;++j) {
            const sj_player_t *q=&g->players[j];
            if (j==seat || !(w->middle&BIT(j))) continue;
            if (q->y<p->y || (q->y==p->y && q->x<p->x)) return 0;
        }
        return p->keys&SJ_JUMP ? 0 : SJ_LEFT|SJ_JUMP;
    }
    if (!count && (w->team&BIT(seat))) return SJ_RIGHT;
    /* Keep the queue close to the arrow. Four waiting bodies must
     * leave enough space behind to take one boot off a full brake. */
    if (d<BK_LAUNCH && p->contact!=SJ_SHOULDER) return SJ_LEFT;
    if (count>=2 || w->speed) return 0;
    for (unsigned j=0;j<g->count;++j) {
        const sj_player_t *q=&g->players[j];
        if (distance(g,q)>distance(g,p) && distance(g,q)<UNIT(BK_SECOND)
            && !(w->middle&BIT(j))) return 0;
    }
    /* A rider can arrive past the arrow. Suggest jumping in place
     * before turning left so delayed input does not walk into the gap. */
    if (seat==g->active && d>=BK_LAUNCH+SJ_BODY/2 && p->contact==SJ_DECK)
        return SJ_JUMP;
    return SJ_LEFT|(p->keys&SJ_JUMP ? 0 : SJ_JUMP);
}

/* Ordinary inputs for the other seats. Never consume a human jump,
 * teleport over a jam, or advance a brake when the human steps away. */
unsigned sj_brake_keys(const sj_game_t *g, unsigned seat)
{
    const sj_works_t *w=&g->works;
    const sj_player_t *p=&g->players[seat];
    unsigned walk=w->direction>0 ? SJ_RIGHT : SJ_LEFT;
    /* Pack against the right wall on the first ascent so the next
     * runner has room to approach the arrow after the direction flips. */
    if (w->timer) return w->stage==BK_SEND-1 && seat!=g->active ? walk : 0;
    if (w->stage<BK_FIRST || w->stage==BK_ROOF) return walk;
    if (w->stage==BK_SEND) return middle_keys(g,seat);
    if (w->team&BIT(seat))
        return (w->stage&1) ? walk : (SJ_RIGHT|SJ_LEFT)^walk;
    if (p->contact==SJ_AIR) return walk|(p->vy<0 ? SJ_JUMP : 0);
    int d=distance(g,p)/SJ_SUB;
    if (w->speed && d<BK_CUTTER) return d<BK_LAUNCH-SJ_BODY ? walk : 0;
    if (p->contact==SJ_SHOULDER && d<BK_SAFE && !(p->keys&SJ_JUMP)) return walk|SJ_JUMP;
    /* A slow human jump must not be overtaken by an automatic jumper.
     * Leave a launch lane until the runner ahead has crossed the slot.
     * The human's prompt still appears immediately on reaching the lip. */
    if (seat!=g->active && d>=BK_LAUNCH-10 && d<BK_CUTTER && p->contact==SJ_DECK) {
        for (unsigned i=0;i<g->count;++i) {
            int ahead=distance(g,&g->players[i]);
            if (ahead>distance(g,p) && ahead<UNIT(BK_NOSE)) return 0;
        }
    }
    bool lip=d>=BK_LAUNCH && d<BK_CUTTER && p->y==UNIT(w->y);
    bool second=w->stage>=4 && d<BK_SECOND && p->contact==SJ_BRIDGE;
    if ((lip || second) && !(p->keys&SJ_JUMP)) return walk|SJ_JUMP;
    return walk;
}
