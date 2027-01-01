// SPDX-License-Identifier: Apache-2.0
#include "rules.h"
#include <stdlib.h>

enum { PADS = 6, STAMPED = 7, SEND_C = 3, CATCH_D = 4 };

bool sj_is_mail(unsigned level)
{
    return level>=SJ_FIRST_MAIL && level<=SJ_MAIL_RETURN;
}

typedef struct { unsigned start, end; } route_t;

bool sj_mail_cross(const sj_game_t *g)
{
    return g->level==SJ_MAIL_LINE && g->count>=4;
}

static route_t route(const sj_game_t *g, unsigned letter)
{
    const route_t unused={0,0};
    if (!sj_is_mail(g->level) || letter>=SJ_LETTERS) return unused;
    if (sj_mail_cross(g) && letter==1) return (route_t){PADS,1};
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
    if (g->level==SJ_FIRST_MAIL || sj_mail_cross(g))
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

static unsigned scheduled_owner(const sj_game_t *g, unsigned pad, unsigned round)
{
    unsigned seat=(pad-1)%g->count;
    /* Walk the swaps backwards from this slot to its original owner. */
    for (unsigned r=round; r; --r) {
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

unsigned sj_mail_owner(const sj_game_t *g, unsigned pad)
{
    if (!pad || pad>PADS) return g->count;
    if (sj_mail_cross(g) && g->count<6) {
        if (pad==1 || pad==PADS) return pad==1 ? 0 : g->count-1;
        return pad<=3 ? 1 : g->count-2;
    }
    unsigned seat=scheduled_owner(g,pad,g->mail.round);
    /* Switch two hats, not two pads. The third exchange consequently starts
     * from the actual middle positions, even on small crews with reused pads. */
    if (g->mail.rescuer && g->mail.round>=2) {
        unsigned winner=g->mail.rescuer-1, previous=scheduled_owner(g,CATCH_D,2);
        if (seat==previous) return winner;
        if (seat==winner) return previous;
    }
    return seat;
}

static unsigned urgent_letter(const sj_game_t *g)
{
    return g->count<=3 ? 0 : 1;
}

bool sj_mail_express(const sj_game_t *g)
{
    const sj_mail_t *m=&g->mail;
    unsigned letter=urgent_letter(g);
    if (g->level!=SJ_MAIL || m->round!=1 || m->swap!=2 ||
        m->pos[letter]!=SEND_C || m->flight[letter]) return false;
    /* A previous letter parked at D still owns its slot. A letter already
     * flying out of D has released it, just as for an ordinary handoff. */
    return !letter || m->pos[0]>CATCH_D || (m->pos[0]==CATCH_D && m->flight[0]);
}

/* The envelope falls from the C rack into the bag, then rebounds twice.
 * Its centre is derived entirely from the remaining ticks, including on peers. */
void sj_mail_bounce(const sj_game_t *g, int *x, int *y)
{
    enum { RACK_Y=208, HEIGHT=78 };
    int t=SJ_EXPRESS_TIME-g->mail.bounce;
    if (t<SJ_EXPRESS_DROP) {
        *x=SJ_EXPRESS_X-SJ_MAIL_STEP/2+t*(SJ_MAIL_STEP/2)/SJ_EXPRESS_DROP;
        *y=RACK_Y+(SJ_EXPRESS_Y-RACK_Y)*t*t/(SJ_EXPRESS_DROP*SJ_EXPRESS_DROP);
    } else {
        t=(t-SJ_EXPRESS_DROP)%SJ_EXPRESS_ARC;
        *x=SJ_EXPRESS_X;
        *y=SJ_EXPRESS_Y-4*HEIGHT*t*(SJ_EXPRESS_ARC-t)/(SJ_EXPRESS_ARC*SJ_EXPRESS_ARC);
    }
}

static bool catcher(const sj_game_t *g, unsigned seat)
{
    return seat==sj_mail_owner(g,SEND_C) || seat==sj_mail_owner(g,CATCH_D);
}

static void intercept(sj_game_t *g)
{
    sj_mail_t *m=&g->mail;
    if (!--m->bounce) return; /* Two misses. The letter never vacated C. */
    if (m->bounce>2*SJ_EXPRESS_ARC) return; /* First drop into the sling. */
    int x,y;
    sj_mail_bounce(g,&x,&y);
    /* Resolve simultaneous airborne contacts in favour of the receiver.
     * A stationary tower and a third bystander cannot claim this delivery. */
    for (unsigned pad=CATCH_D; pad>=SEND_C; --pad) {
        unsigned seat=sj_mail_owner(g,pad);
        const sj_player_t *p=&g->players[seat];
        if (p->contact!=SJ_AIR || abs(p->x-UNIT(x))>UNIT(SJ_BODY+4) ||
            p->y<UNIT(y-16) || p->y>UNIT(y+SJ_HAT+16)) continue;
        m->rescuer=seat+1;
        m->bounce=0;
        m->pos[urgent_letter(g)]=CATCH_D;
        return;
    }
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
    if (sj_mail_cross(g)) return 0; /* Two launchers can operate concurrently. */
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
    if (sj_mail_cross(g) && g->count==4 && !g->lift) {
        const sj_player_t *p=&g->players[seat];
        if (p->contact==SJ_GROUND) {
            if (seat==0 && p->x<=UNIT(SJ_HIGH_EDGE)) return 1;
            if (seat==3 && p->x>=UNIT(SJ_SIZE-SJ_HIGH_EDGE)) return PADS;
        }
    }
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
    if (((g->level==SJ_MAIL && g->count==PADS) || sj_mail_cross(g)) &&
        p->support>=0 && sj_mail_pad(g,p->support)) {
        center=g->players[p->support].x;
    } else {
        int pad=assigned(g,seat);
        if (!pad) return;
        if (!footprint(p)) return; /* Keep the solo high net extended at the rim. */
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

static unsigned passenger(const sj_game_t *g, unsigned pad)
{
    if (!sj_mail_cross(g)) return pad && pad==sj_mail_spring(g) ? pad+1 : 0;
    const sj_mail_t *m=&g->mail;
    if ((pad==1 || pad==PADS) && !(m->seals&BIT(pad-1))) return pad==1 ? 2 : 5;
    if ((pad==3 || pad==4) && !m->high && m->pos[0]==3 && m->pos[1]==4)
        return 7-pad;
    return 0;
}

/* Decide between jumping and holding a net only on the rising edge. Carrying
 * a held jump across a landing never turns it into a catch. */
void sj_mail_keys(sj_game_t *g, unsigned seat, unsigned mask)
{
    sj_mail_t *m=&g->mail;
    if (m->returning || m->swap==1 || (m->bounce && catcher(g,seat))) return;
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
        else if (m->net[seat] && g->level==SJ_MAIL_LINE) {
            unsigned dest=passenger(g,sj_mail_pad(g,seat));
            if (dest) {
                sj_player_t *top=&g->players[sj_mail_owner(g,dest)];
                /* Motion consumes one tick on this frame. Never enqueue a
                 * throw, detach the rider or inhibit their next input. */
                if (top->contact==SJ_SHOULDER && top->support==(int)seat)
                    top->recoil=SJ_RECOIL+1;
            }
        }
        fold(m,seat);
    }
}

/* A full net on an unlit spring throws the next courier, never the letter.
 * From shoulder height the arc takes 77 ticks to reach the ground. Aim at
 * the next pad but allow steering, collisions and a missed switch. */
static void launch(sj_game_t *g, unsigned pad, unsigned dest)
{
    unsigned rider=sj_mail_owner(g,dest);
    sj_player_t *p=&g->players[rider];
    if (p->contact!=SJ_SHOULDER || p->support!=(int)sj_mail_owner(g,pad)) return;
    int target=UNIT(SJ_MAIL_FIRST+((int)dest-1)*SJ_MAIL_STEP);
    int sign=dest>pad ? 1 : -1;
    p->vx=(target-p->x+38*sign)/77;
    p->vy=-SJ_SPRING_SPEED;
    p->face=sign;
    p->short_jump=true;
    p->contact=SJ_AIR;
    p->support=-1;
    p->queued=p->grace=p->landing=0;
    g->mail.launched|=BIT(rider);
}

#include "cross_mail.inc"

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
    if (sj_mail_cross(g)) {
        cross_relay(g,sending,receiving);
        return;
    }
    unsigned spring=sj_mail_spring(g);
    if (spring) {
        if (sending&BIT(spring)) launch(g,spring,spring+1);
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
    bool express=sj_mail_express(g);
    for (unsigned i=0; i<SJ_LETTERS; ++i) {
        if (m->bounce && i==urgent_letter(g)) {
            intercept(g);
            continue;
        }
        unsigned pad=m->pos[i], end=sj_mail_end(g,i);
        if (!pad || pad==STAMPED) continue;
        unsigned next=sj_mail_destination(g,i);
        if (m->flight[i]) {
            if (!--m->flight[i]) m->pos[i]=next;
        } else if (pad!=sj_mail_stop(g,i) && (sending&BIT(pad))) {
            if (pad==end || (receiving&BIT(next))) {
                if (next==pad+2) m->high|=BIT(pad/2);
                m->flight[i]=SJ_FLIGHT;
            }
            else if (express && i==urgent_letter(g)) {
                m->bounce=SJ_EXPRESS_TIME;
                fold(m,sj_mail_owner(g,SEND_C));
                fold(m,sj_mail_owner(g,CATCH_D));
            }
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
        if (m->launched && !sj_mail_cross(g)) check_switch(g);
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
            uint8_t gear=m->parcel.gear;
            g->mail=(sj_mail_t){.returning=true};
            m->parcel.gear=gear;
            sj_parcel_init(g);
            return;
        }
        g->lift=SJ_LIFT;
        for (unsigned i=0; i<g->count; ++i) fold(&g->mail,i);
    }

    /* A fast pair can stamp before the central passenger lands. */
    if (sj_mail_cross(g) && m->launched) cross_lamps(g);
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
