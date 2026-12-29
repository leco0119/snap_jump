// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include <stdlib.h>

enum { PADS = 6, STAMPED = 7 };

bool sj_is_mail(unsigned level)
{
    return level>=SJ_FIRST_MAIL && level<=SJ_MAIL_RETURN;
}

typedef struct { unsigned start, end; } route_t;

static route_t route(const sj_game_t *g, unsigned letter)
{
    const route_t unused={0,0};
    if (!sj_is_mail(g->level) || letter>=SJ_LETTERS) return unused;
    if (g->level==SJ_MAIL_LINE) return letter ? unused : (route_t){1,PADS};
    if (g->level==SJ_MAIL_RETURN && g->mail.returning) return unused;
    if (g->level==SJ_MAIL && g->count<=3) {
        static const route_t short_routes[SJ_LETTERS]={{1,4},{3,PADS},{0,0}};
        return short_routes[letter];
    }
    if (letter>=g->count/2) return unused;
    if (g->level==SJ_FIRST_MAIL) {
        /* Adjacent pairs, with the extra player in the first group. */
        unsigned end=(letter+1)*2 + g->count%2;
        return (route_t){letter ? end-1 : 1,end};
    }
    return (route_t){1,PADS};
}

unsigned sj_mail_start(const sj_game_t *g, unsigned letter)
{
    return route(g,letter).start;
}

unsigned sj_mail_end(const sj_game_t *g, unsigned letter)
{
    return route(g,letter).end;
}

void sj_mail_init(sj_game_t *g)
{
    g->mail.pos[0]=sj_mail_start(g,0);
    if (g->level==SJ_FIRST_MAIL)
        for (unsigned i=1; i<SJ_LETTERS; ++i) g->mail.pos[i]=sj_mail_start(g,i);
}

/* Physically adjacent stations, even where the reused hat numbers wrap.
 * With six players, the middle round changes partners at B/C and D/E. */
unsigned sj_mail_pairs(const sj_game_t *g, unsigned round)
{
    if (g->level!=SJ_MAIL) return 0;
    enum { AB=1, BC=2, CD=4, DE=8, EF=16 };
    switch (round) {
    case 1: return AB | (g->count>=4 ? CD : 0) | (g->count==6 ? EF : 0);
    case 2: return g->count<=3 ? CD : DE | (g->count>=5 ? BC : 0);
    case 3: return g->count==2 ? DE : EF | (g->count>=4 ? CD : 0) | (g->count==6 ? AB : 0);
    default: return 0;
    }
}

/* Wait at a station, never in mid-flight. Allow each sender to finish
 * independently even when the three key releases arrive on different ticks. */
unsigned sj_mail_stop(const sj_game_t *g, unsigned letter)
{
    if (g->level!=SJ_MAIL || !sj_mail_end(g,letter)) return 0;
    unsigned round=g->mail.round+(g->mail.swap!=1);
    if (round==1) return letter==0 ? 2 : 0;
    if (round==2) {
        if (g->count<=3) return letter==0 ? 4 : 0;
        return PADS-2*letter;
    }
    if (round==3) return sj_mail_end(g,letter+1) ? STAMPED : 5;
    return 0;
}

unsigned sj_mail_owner(const sj_game_t *g, unsigned pad)
{
    if (!pad || pad>PADS) return g->count;
    unsigned seat=(pad-1)%g->count;
    /* Walk the swaps backwards from this slot to its original owner. */
    for (unsigned r=g->mail.round; r; --r) {
        unsigned pairs=sj_mail_pairs(g,r);
        for (unsigned p=1; p<PADS; ++p) {
            if (!(pairs&BIT(p-1))) continue;
            unsigned left=(p-1)%g->count, right=p%g->count;
            if (seat==left) { seat=right; break; }
            if (seat==right) { seat=left; break; }
        }
    }
    return seat;
}

unsigned sj_mail_target(const sj_game_t *g, unsigned seat)
{
    if (g->mail.swap!=1 || seat>=g->count) return 0;
    unsigned first=PADS+1-g->count;
    if (g->mail.round==1) first=1;
    else if (g->mail.round==2 && g->count<=3) first=3;
    else if (g->mail.round==3 && g->count==2) first=4;
    for (unsigned p=first; p<first+g->count; ++p)
        if (sj_mail_owner(g,p)==seat) return p;
    return 0;
}

unsigned sj_mail_spring(const sj_game_t *g)
{
    unsigned pad=g->mail.pos[0];
    return g->level==SJ_MAIL_LINE && pad<PADS && (pad&1u) &&
           !(g->mail.seals&BIT(pad-1)) ? pad : 0;
}

/* The 28 px acceptance interval is narrower than one body. Two standing
 * players cannot claim the same pad, and a rider cannot claim any pad. */
static int footprint(const sj_player_t *p)
{
    if (p->contact!=SJ_GROUND || p->y!=UNIT(SJ_LOW)) return 0;
    for (int i=0; i<PADS; ++i) {
        int center=UNIT(SJ_MAIL_FIRST+i*SJ_MAIL_STEP);
        if (abs(p->x-center)<=UNIT(SJ_MAIL_RADIUS)) return i+1;
    }
    return 0;
}

static int assigned(const sj_game_t *g, unsigned seat)
{
    int pad=footprint(&g->players[seat]);
    if (g->mail.swap==1) return (unsigned)pad==sj_mail_target(g,seat) ? pad : 0;
    if (g->level==SJ_FIRST_MAIL && (unsigned)pad>g->count) return 0;
    return pad && sj_mail_owner(g,pad)==seat ? pad : 0;
}

int sj_mail_pad(const sj_game_t *g, unsigned seat)
{
    if (!sj_is_mail(g->level) || seat>=g->count) return 0;
    const sj_player_t *p=&g->players[seat];
    return p->vx || p->vy ? 0 : assigned(g,seat);
}

/* Settle only valid landings. With one courier per station, an idle
 * rider can also settle on a stationary carrier before jumping back.
 * Smaller crews use the edge of a hat to reach distant stations. */
static void center_idle(sj_game_t *g, unsigned seat)
{
    sj_player_t *p=&g->players[seat];
    if (p->keys || p->queued || p->vx || p->vy || ((g->mail.armed|g->mail.release)&BIT(seat))) return;
    int center;
    if (g->level==SJ_MAIL && g->count==PADS && p->support>=0 && sj_mail_pad(g,p->support)) {
        center=g->players[p->support].x;
    } else {
        int pad=assigned(g,seat);
        if (!pad) return;
        center=UNIT(SJ_MAIL_FIRST+(pad-1)*SJ_MAIL_STEP);
    }
    if (p->x==center) return;
    int x=p->x+limit(center-p->x,-UNIT(2),UNIT(2));
    for (unsigned j=0; j<g->count; ++j) {
        if (j==seat) continue;
        const sj_player_t *q=&g->players[j];
        if (q->support==(int)seat || (abs(q->x-x)<UNIT(SJ_BODY) && abs(q->y-p->y)<UNIT(SJ_HAT))) return;
    }
    p->x=x;
}

static void fold(sj_mail_t *m, unsigned seat)
{
    m->net[seat]=0;
    m->armed&=~BIT(seat);
}

void sj_mail_cancel(sj_game_t *g, unsigned seat)
{
    if (!sj_is_mail(g->level) || seat>=g->count) return;
    fold(&g->mail,seat);
    g->mail.release&=~BIT(seat);
    g->players[seat].keys=g->players[seat].queued=0;
}

/* Decide between jumping and holding a net only on the rising edge. Carrying
 * a held jump across a landing never turns it into a catch. */
void sj_mail_keys(sj_game_t *g, unsigned seat, unsigned mask)
{
    sj_mail_t *m=&g->mail;
    if (m->returning || m->swap==1) return;
    sj_player_t *p=&g->players[seat];
    unsigned bit=BIT(seat);
    if (mask&(SJ_LEFT|SJ_RIGHT)) {
        fold(m,seat);
        m->release&=~bit;
    } else if (mask&SJ_JUMP) {
        if (!(p->keys&SJ_JUMP) && !g->lift && assigned(g,seat)) {
            p->queued=0;
            m->release&=~bit;
            m->armed|=bit;
        }
    } else if (m->armed&bit) {
        if (m->net[seat]==SJ_NET_TICKS) m->release|=bit;
        fold(m,seat);
    }
}

/* A full net on an unlit spring throws the next courier, never the letter.
 * From shoulder height the arc takes 77 ticks to reach the ground. Aim at
 * the next pad but allow steering, collisions and a missed switch. */
static void launch(sj_game_t *g, unsigned pad)
{
    unsigned rider=sj_mail_owner(g,pad+1);
    sj_player_t *p=&g->players[rider];
    if (p->contact!=SJ_SHOULDER || p->support!=(int)sj_mail_owner(g,pad)) return;
    int target=UNIT(SJ_MAIL_FIRST+(int)pad*SJ_MAIL_STEP);
    p->vx=(target-p->x+38)/77;
    p->vy=-SJ_SPRING_SPEED;
    p->face=1;
    p->short_jump=true;
    p->contact=SJ_AIR;
    p->support=-1;
    p->queued=p->grace=p->landing=0;
    g->mail.launched|=BIT(rider);
}

static void check_switch(sj_game_t *g)
{
    unsigned pad=sj_mail_spring(g);
    for (unsigned i=0; i<g->count; ++i) {
        if (!(g->mail.launched&BIT(i))) continue;
        const sj_player_t *p=&g->players[i];
        if (p->contact!=SJ_AIR) g->mail.launched&=~BIT(i);
        else if (pad) {
            int center=UNIT(SJ_MAIL_FIRST+((int)pad-1)*SJ_MAIL_STEP+SJ_MAIL_STEP/2);
            if (p->y<=UNIT(126) && abs(p->x-center)<=UNIT(26))
                g->mail.seals|=BIT(pad-1);
        }
    }
}

/* Transfer decisions use a single occupancy snapshot. A slot in flight
 * reserves its destination even if the receiver subsequently leaves. */
static void relay(sj_game_t *g)
{
    sj_mail_t *m=&g->mail;
    unsigned sending=0, receiving=0;
    for (unsigned i=0; i<g->count; ++i) {
        int pad=assigned(g,i);
        if (!pad) {
            fold(m,i);
            continue;
        }
        /* Releasing the direction and pressing jump while braking on the
         * pad chooses the net. The charge only starts at a full stop. */
        if (g->players[i].vx || g->players[i].vy) {
            m->net[i]=0;
            continue;
        }
        if (m->release&BIT(i)) sending|=BIT(pad);
        if (!(m->armed&BIT(i))) continue;
        if (m->net[i]<SJ_NET_TICKS) ++m->net[i];
        if (m->net[i]==SJ_NET_TICKS) receiving|=BIT(pad);
    }
    m->release=0;
    unsigned spring=sj_mail_spring(g);
    if (spring) {
        if (sending&BIT(spring)) launch(g,spring);
        return;
    }
    for (unsigned i=0; i<SJ_LETTERS; ++i) {
        unsigned pad=m->pos[i];
        if (m->flight[i]) {
            if (pad==sj_mail_end(g,i)) continue; /* Leaving the route. */
            ++pad;
        }
        receiving&=~BIT(pad);
    }
    for (unsigned i=0; i<SJ_LETTERS; ++i) {
        unsigned pad=m->pos[i], end=sj_mail_end(g,i);
        if (!pad || pad==STAMPED) continue;
        unsigned next=pad+1;
        if (m->flight[i]) {
            if (!--m->flight[i]) m->pos[i]=pad==end ? STAMPED : next;
        } else if (pad!=sj_mail_stop(g,i) && (sending&BIT(pad)) &&
                   (pad==end || (receiving&BIT(next)))) {
            m->flight[i]=SJ_FLIGHT;
        }
    }
    /* Short Express routes wait for a stamp. Full routes overlap at C. */
    unsigned trigger=g->level==SJ_MAIL && g->count<=3 ? STAMPED : 3;
    for (unsigned i=1; i<SJ_LETTERS; ++i)
        if (!m->pos[i] && m->pos[i-1]>=trigger) m->pos[i]=sj_mail_start(g,i);
}

static bool exchange_due(const sj_game_t *g)
{
    if (g->level!=SJ_MAIL || g->mail.round>=3) return false;
    for (unsigned i=0; i<SJ_LETTERS; ++i) {
        unsigned stop=sj_mail_stop(g,i);
        if (g->mail.flight[i] || (stop && g->mail.pos[i]!=stop)) return false;
    }
    return true;
}

void sj_mail_step(sj_game_t *g)
{
    sj_mail_t *m=&g->mail;
    if (m->returning) {
        sj_parcel_step(g);
        return;
    }
    if (!g->lift && (g->level==SJ_MAIL_LINE || (g->level==SJ_MAIL && m->swap) ||
                     g->level==SJ_MAIL_RETURN))
        for (unsigned i=0; i<g->count; ++i) center_idle(g,i);
    if (m->swap==1) {
        for (unsigned i=0; i<g->count; ++i)
            if (!sj_mail_pad(g,i)) return;
        m->swap=2;
        return;
    }
    if (!g->lift) {
        if (m->launched) check_switch(g);
        relay(g);
        if (exchange_due(g)) {
            ++m->round;
            m->swap=1;
            for (unsigned i=0; i<g->count; ++i) fold(m,i);
            return;
        }
        for (unsigned i=0; i<SJ_LETTERS; ++i)
            if (sj_mail_end(g,i) && g->mail.pos[i]!=STAMPED) return;
        if (g->level==SJ_MAIL_RETURN) {
            g->mail=(sj_mail_t){.returning=true};
            sj_parcel_init(g);
            return;
        }
        g->lift=SJ_LIFT;
        for (unsigned i=0; i<g->count; ++i) fold(&g->mail,i);
    }

    /* After the last stamp every pad becomes an unassigned finish tile. */
    g->ready=0;
    for (unsigned i=0; i<g->count; ++i) {
        const sj_player_t *p=&g->players[i];
        if (!p->vx && !p->vy && footprint(p)) g->ready|=BIT(i);
    }
    if (g->ready!=squad(g)) g->charge=0;
    else if (++g->charge==SJ_CHARGE) {
        g->won=true;
        for (unsigned i=0; i<g->count; ++i) sj_mail_cancel(g,i);
    }
}
