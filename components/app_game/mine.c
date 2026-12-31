// SPDX-License-Identifier: Apache-2.0
#include "rules.h"

enum { ARRIVAL_DISTANCE=12 };

/* One entry per coupler. The arrows are suggested pedals for a low beam.
 * Physics only checks actual clearance, so other valid assists still work. */
static const char *const tracks[SJ_MINE_SECTIONS]={"<s>H<", ">H<s>H<", "<s>H<s>H<"};
/* The middle stretch leaves a full coupler between the two obstacles. */
static const char *const first_ride[SJ_MINE_SECTIONS]={"o", "o.o", "_"};
static const char *const headroom[SJ_MINE_SECTIONS]={"l..>", ">H<", "<s>"};
static const char *const runaway[SJ_MINE_SECTIONS]={"<s>H<", ">H<s>H<", ">X<s>X<"};

static const char *const *course_for(const sj_game_t *g)
{
    switch (g->level) {
    case SJ_FIRST_RIDE: return first_ride;
    case SJ_HEADROOM: return headroom;
    case SJ_RUNAWAY: return runaway;
    default: return tracks;
    }
}

bool sj_is_mine(unsigned level)
{
    return level>=SJ_FIRST_RIDE && level<=SJ_RUNAWAY;
}

_Static_assert(SJ_HOIST < SJ_APPROACH-SJ_MINE_CUE, "Finish the hoist before the first cue");

unsigned sj_mine_seat(const sj_game_t *g, unsigned position)
{
    return g->level==SJ_MINE ? (position+g->mine.section-1)%g->count : position;
}

void sj_mine_arrange(sj_game_t *g, unsigned section)
{
    g->mine.section=(uint8_t)section;
    for (unsigned pos=0; pos<g->count; ++pos)
        g->players[sj_mine_seat(g,pos)].x=UNIT(SJ_LEAD-(int)pos*SJ_PITCH);
}

/* Horizontal positions are fixed for a whole section, including retries.
 * The hoist moves only the view during the obstacle-free approach. */
static int position(const sj_game_t *g, unsigned seat)
{
    return (UNIT(SJ_LEAD)-g->players[seat].x)/UNIT(SJ_PITCH);
}

static unsigned track_length(const char *const *course, unsigned section)
{
    if (!section || section>SJ_MINE_SECTIONS) return 0;
    unsigned n=0;
    while (course[section-1][n]) ++n;
    return n;
}

int sj_mine_interval(const sj_game_t *g, unsigned section)
{
    return g->level==SJ_RUNAWAY && section>=2 ? SJ_FAST_PITCH : SJ_PITCH;
}

int sj_mine_cue(const sj_game_t *g)
{
    return sj_mine_interval(g,g->mine.section)-SJ_DUCK_RADIUS-1;
}

static unsigned end_step(const sj_game_t *g, unsigned section)
{
    unsigned n=track_length(course_for(g),section);
    if (!n || g->count<SJ_MIN || g->count>SJ_MAX) return 0;
    return SJ_APPROACH+(n+g->count-2)*sj_mine_interval(g,section)+SJ_RUNOUT;
}

sj_mine_route_t sj_mine_route(const sj_game_t *g, unsigned section)
{
    sj_mine_route_t route={0};
    if (section<1 || section>SJ_MINE_SECTIONS) return route;
    route.length=track_length(course_for(g),section);
    route.end=end_step(g,section);
    for (unsigned s=1; s<section; ++s) route.offset+=end_step(g,s);
    return route;
}

sj_obstacle_t sj_mine_tile(const sj_game_t *g, unsigned section, unsigned index)
{
    const char *const *course=course_for(g);
    if (index>=track_length(course,section)) return SJ_MINE_OPEN;
    switch (course[section-1][index]) {
    case 'o': return SJ_MINE_CORK;
    case '_': return SJ_MINE_GAP;
    case 'l': return SJ_MINE_LAMP;
    case 'X': return SJ_MINE_RAMP;
    case 'H': return SJ_MINE_ROCK;
    case 's': return SJ_MINE_ROOF;
    case '<': case '>': return SJ_MINE_BEAM;
    default: return SJ_MINE_OPEN;
    }
}

unsigned sj_mine_arrivals(const sj_game_t *g)
{
    if (g->level!=SJ_FIRST_RIDE) return g->won ? squad(g) : 0;
    if (g->mine.section!=SJ_MINE_SECTIONS) return 0;
    unsigned mask=0;
    for (unsigned i=0;i<g->count;++i)
        if (g->mine.step>=SJ_APPROACH+i*SJ_PITCH+ARRIVAL_DISTANCE) mask|=BIT(i);
    return mask;
}

void sj_mine_checkpoint(sj_game_t *g, unsigned section)
{
    /* Drop held inputs, assists and in-flight carts together. Keep the local
     * control seat and monotonic tick. Only the track position rolls back. */
    unsigned active=g->active;
    uint32_t tick=g->tick;
    bool advance=g->level==SJ_MINE && section>g->mine.section;
    sj_start(g,g->count,g->level);
    g->active=active;
    g->tick=tick;
    sj_mine_arrange(g,section);
    g->mine.rotating=advance;
    g->elapsed=sj_mine_route(g,section).offset;
}

int sj_mine_action(const sj_game_t *g, unsigned seat, int beat)
{
    if (seat>=g->count) return 0;
    if (g->mine.hung && !g->mine.resuming) {
        int delta=(int)seat+1-g->mine.hung;
        if (!delta) return 3;
        if (g->mine.air[seat]) return 0;
        return delta==1 ? SJ_RIGHT : delta==-1 ? SJ_LEFT : 0;
    }
    if (beat<=position(g,seat)) return 0;
    unsigned index=(unsigned)(beat-position(g,seat)-1);
    const char *const *course=course_for(g);
    if (index>=track_length(course,g->mine.section)) return 0;
    switch (course[g->mine.section-1][index]) {
    case '<': return SJ_LEFT;
    case 'l': case '>': return SJ_RIGHT;
    case 'o': case '_': case 's': return g->mine.resuming ? 0 : 3;
    case 'H': case 'X': return g->mine.resuming ? 0 : 4;
    default: return 0;
    }
}

int sj_mine_beat(const sj_game_t *g, int *due)
{
    int passed=g->mine.step-SJ_APPROACH-SJ_DUCK_RADIUS;
    int interval=sj_mine_interval(g,g->mine.section);
    int beat=passed<=0 ? 1 : 2+(passed-1)/interval;
    int total=(int)(g->count+sj_mine_route(g,g->mine.section).length-1);
    if (beat>total) beat=total;
    *due=SJ_APPROACH+(beat-1)*interval-g->mine.step;
    return beat;
}

/* Return the seat waiting for its spring, or -1 while the train can roll. */
static int lesson_rider(const sj_game_t *g)
{
    enum {
        FIRST_ROCK=SJ_APPROACH+SJ_PITCH, TRY_PEDAL=35,
        /* Even the latest valid jump has landed before we ask for weight. */
        HANDOFF=FIRST_ROCK-SJ_LAST_JUMP+SJ_RISE_TICKS
    };
    if (g->level!=SJ_HEADROOM || g->mine.section!=2) return -1;
    if (g->mine.step==FIRST_ROCK-TRY_PEDAL && !sj_mine_helpers(g,0)) return 0;
    /* On this teaching beat P1 must return the favor, even if P3 is helping. */
    if (g->mine.step==HANDOFF && !(sj_mine_helpers(g,1)&BIT(0))) return 1;
    return -1;
}

bool sj_mine_lesson_stop(const sj_game_t *g)
{
    return lesson_rider(g)>=0;
}

static unsigned pressing(const sj_game_t *g, unsigned seat, unsigned front, unsigned back)
{
    const sj_mine_t *m=&g->mine;
    unsigned sources=0;
    if (seat>=g->count) return 0;
    unsigned pos=(unsigned)position(g,seat);
    if (pos) {
        unsigned i=sj_mine_seat(g,pos-1);
        if (m->lean[i]==front && m->press[i]==SJ_PRIME) sources |= BIT(i);
    }
    if (pos+1<g->count) {
        unsigned i=sj_mine_seat(g,pos+1);
        if (m->lean[i]==back && m->press[i]==SJ_PRIME) sources |= BIT(i);
    }
    return sources;
}

unsigned sj_mine_helpers(const sj_game_t *g, unsigned seat)
{
    return pressing(g,seat,SJ_LEFT,SJ_RIGHT);
}

/* An airborne car is already committed. A pedal facing it now cannot add
 * height. A helper who was leaning the wrong way at launch keeps that cause. */
static unsigned late_pedals(const sj_game_t *g, unsigned i)
{
    unsigned pos=(unsigned)position(g,i), mask=0;
    if (pos) {
        unsigned front=sj_mine_seat(g,pos-1);
        if (g->mine.lean[front]==SJ_LEFT) mask|=BIT(front);
    }
    if (pos+1<g->count) {
        unsigned back=sj_mine_seat(g,pos+1);
        if (g->mine.lean[back]==SJ_RIGHT) mask|=BIT(back);
    }
    return mask & ~g->mine.wrong[i];
}

/* Reconstruct the same signals on host and guests without a second clock.
 * A press counter can reach six AFTER takeoff. Only source confirms a boost. */
sj_mine_feedback_t sj_mine_feedback(const sj_game_t *g, int beat, int due)
{
    sj_mine_feedback_t f={0};
    const sj_mine_t *m=&g->mine;
    if (!m->step || m->hung || g->won) return f;
    for (unsigned i=0;i<g->count;++i) {
        unsigned bit=BIT(i);
        int action=sj_mine_action(g,i,beat);
        if (g->level==SJ_HEADROOM && m->section==2 && beat>1 &&
            due<=SJ_MINE_CUE && due>SJ_RISE_TICKS/2 && !g->retry &&
            !g->players[i].queued && !m->air[i]) {
            int prev=sj_mine_action(g,i,beat-1);
            if (prev==SJ_LEFT || prev==SJ_RIGHT) f.release|=bit;
        }
        /* A tap just before the next stripe can lift a rider straight
         * into the trailing edge of the previous beam. */
        if ((m->beam&bit) && m->air[i] && sj_mine_action(g,i,beat+1)>=3) {
            f.early_jump|=bit;
            continue;
        }
        if (m->rock&bit) {
            if (!m->air[i]) { f.missed|=bit; continue; }
            if (m->air[i]>SJ_RISE_TICKS-SJ_LAST_JUMP) { f.late_jump|=bit; continue; }
            if (m->air[i]<SJ_LAST_JUMP) { f.early_jump|=bit; continue; }
        }
        if (action<3 || !m->air[i] || due < -SJ_DUCK_RADIUS ||
            m->air[i]<due+SJ_RISE_TICKS-SJ_TAKEOFF) continue;
        if (action==4) {
            if (m->source[i]) f.boosted|=bit;
            else {
                f.failed|=bit;
                f.late|=late_pedals(g,i);
            }
        } else if (m->source[i]) f.failed|=bit;
    }
    return f;
}

static void pedal(sj_mine_t *m, unsigned i, unsigned keys)
{
    unsigned dir=keys & (SJ_LEFT|SJ_RIGHT);
    if (dir==(SJ_LEFT|SJ_RIGHT)) dir=m->lean[i];
    if (dir!=m->lean[i] || !dir) m->press[i]=0;
    if (dir && m->press[i]<SJ_PRIME) ++m->press[i];
    m->lean[i]=dir;
}

static void roll(sj_game_t *g, unsigned i, int beat, int due)
{
    sj_mine_t *m=&g->mine;
    sj_player_t *p=&g->players[i];
    p->vy=0;
    if (m->air[i]) {
        /* An early launch reaches the apex up to seven ticks before the
         * stone. Coast across its tip, then descend for the full half-arc.
         * At the latest valid tap the car still lands before the next pedal. */
        int lead=SJ_TAKEOFF-SJ_RISE_TICKS/2;
        bool coast=m->air[i]==SJ_RISE_TICKS/2 && due>=0 && due<lead &&
                   sj_mine_action(g,i,beat)>=3;
        if (!coast) --m->air[i];
        int left=m->air[i];
        int peak=m->source[i] ? 90 : 42;
        int rise=UNIT(peak)*4*left*(SJ_RISE_TICKS-left)/(SJ_RISE_TICKS*SJ_RISE_TICKS);
        int y=UNIT(SJ_RAIL)-rise;
        p->vy=y-p->y;
        p->y=y;
        if (!left) {
            m->source[i]=0;
            m->wrong[i]=0;
            p->contact=SJ_GROUND;
        }
    }
    if (m->air[i]) p->queued=0;
    pedal(m,i,m->air[i] || p->queued ? 0 : p->keys);
    p->face=m->lean[i]==SJ_LEFT ? -1 : 1;
}

static void jump(sj_game_t *g, unsigned i, int beat, int due)
{
    sj_mine_t *m=&g->mine;
    sj_player_t *p=&g->players[i];
    if (!p->queued) return;
    /* A tap on the stripe survives release. At a tall rock, allow the
     * neighbour to finish pressing up to the ideal launch tick. Neither
     * the prompt nor the buffer supplies a missing or reversed pedal. */
    int action=sj_mine_action(g,i,beat);
    /* In 3-1 only, allow a slightly early tap even while the preceding
     * car still owns the cue. There is no low beam to duck on this course. */
    if (g->level==SJ_FIRST_RIDE) {
        int lead=action==3 ? due : due+SJ_PITCH;
        if (lead>SJ_MINE_CUE && lead<=SJ_MINE_CUE+SJ_INTRO_BUFFER &&
            (action==3 || sj_mine_action(g,i,beat+1)==3)) return;
    }
    if (action>=3 && due<=sj_mine_cue(g) && due>SJ_TAKEOFF) return;
    unsigned helpers=sj_mine_helpers(g,i);
    if (action==4 && !helpers && due<=SJ_TAKEOFF && due>SJ_RISE_TICKS/2) return;
    p->queued=0;
    m->source[i]=helpers;
    m->wrong[i]=pressing(g,i,SJ_RIGHT,SJ_LEFT);
    m->air[i]=SJ_RISE_TICKS;
    p->contact=SJ_AIR;
}

static void check_car(sj_game_t *g, unsigned i)
{
    sj_mine_t *m=&g->mine;
    int interval=sj_mine_interval(g,m->section);
    int distance=m->step-SJ_APPROACH-position(g,i)*interval;
    if (distance < -SJ_DUCK_RADIUS) return;
    unsigned index=(distance+SJ_DUCK_RADIUS)/interval;
    int offset=distance-(int)index*interval;
    sj_obstacle_t tile=sj_mine_tile(g,m->section,index);
    if (tile==SJ_MINE_OPEN) return;
    if (tile==SJ_MINE_BEAM) {
        if (offset<=SJ_DUCK_RADIUS && !m->lean[i]) m->beam |= BIT(i);
        return;
    }
    if (offset) return;
    if (tile==SJ_MINE_LAMP) {
        /* A swinging shade can nick the next hat once, never the whole train. */
        bool missed=m->swing ? m->lean[i]!=SJ_RIGHT : !m->lean[i];
        if (missed) m->tilted|=BIT(i);
        m->swing=missed && !m->swing && i+1<g->count;
        return;
    }
    /* Check clearance at the centre, after any buffered takeoff.
     * A boosted arc clearing the small rock intersects the canopy on its way. */
    int height=UNIT(SJ_RAIL)-g->players[i].y;
    bool tall=tile==SJ_MINE_ROCK || tile==SJ_MINE_RAMP;
    int required=tile==SJ_MINE_CORK ? SJ_CORK_HEIGHT : tall ? SJ_ROCK_HEIGHT : SJ_SMALL_HEIGHT;
    if (height<UNIT(required)) {
        m->rock |= BIT(i);
        /* A reversed pedal explains a miss only if a boosted arc would clear it. */
        if (!m->source[i] && height>=UNIT(SJ_SMALL_HEIGHT))
            m->blame |= m->wrong[i];
    } else if (tile==SJ_MINE_ROOF && m->source[i]) {
        m->roof |= BIT(i);
        m->blame |= m->source[i];
    }
}

/* The rescue uses the normal input edges and six-tick levers. No track or
 * airborne clock runs while another car is hanging from the safety cable. */
static void release_levers(sj_game_t *g)
{
    for (unsigned i=0;i<g->count;++i) {
        g->mine.lean[i]=g->mine.press[i]=0;
        g->players[i].queued=0;
    }
}

static bool catch_cart(sj_game_t *g)
{
    sj_mine_t *m=&g->mine;
    if (g->level!=SJ_RUNAWAY || m->section!=SJ_MINE_SECTIONS || m->used ||
        m->beam || m->roof || sj_total(m->rock)!=1) return false;
    unsigned i=0;
    while (i<g->count && !(m->rock&BIT(i))) ++i;
    int due,beat=sj_mine_beat(g,&due);
    if (i==g->count || due || beat<=(int)i ||
        sj_mine_tile(g,m->section,beat-i-1)!=SJ_MINE_RAMP ||
        m->source[i] || !m->air[i] || g->players[i].y>UNIT(SJ_RAIL-SJ_SMALL_HEIGHT)) return false;
    m->hung=i+1;
    m->used=true;
    m->hold=SJ_HOOK_TIME;
    m->rock=m->blame=0;
    release_levers(g);
    return true;
}

static void rescue(sj_game_t *g)
{
    sj_mine_t *m=&g->mine;
    unsigned rider=m->hung-1;
    sj_player_t *p=&g->players[rider];
    bool tap=p->queued;
    for (unsigned i=0;i<g->count;++i) {
        sj_player_t *cart=&g->players[i];
        pedal(m,i,m->air[i] ? 0 : cart->keys);
        cart->queued=0;
    }
    unsigned helpers=sj_mine_helpers(g,rider);
    if (!m->resuming && helpers && tap) {
        /* Commit the new arc once. A helper may now change sides. */
        m->source[rider]=helpers;
        m->wrong[rider]=0;
        m->air[rider]=SJ_RISE_TICKS/2;
        p->y=UNIT(SJ_RAIL-90);
        p->vy=0;
        m->resuming=true;
        m->hold=SJ_RELAUNCH;
        release_levers(g);
    } else if (!--m->hold) {
        if (!m->resuming) {
            m->rock=BIT(rider);
            g->retry=SJ_CRASH;
        }
        m->hung=0;
        m->resuming=false;
    }
}

void sj_mine_step(sj_game_t *g)
{
    sj_mine_t *m=&g->mine;
    if (m->hung) {
        rescue(g);
        return;
    }
    int waiting=lesson_rider(g);
    if (waiting>=0) {
        /* Both stops preserve the waiting jumper's buffered tap. Helpers can
         * land and change pedals without advancing the obstacle or the beat. */
        int due, beat=sj_mine_beat(g,&due);
        for (unsigned i=0;i<g->count;++i) {
            if (i==(unsigned)waiting) continue;
            g->players[i].queued=0;
            roll(g,i,beat,due);
        }
        return;
    }
    if (!m->step) {
        /* A touch-down and release can both arrive before the next host tick. */
        if (!m->depart) return;
        if (g->level==SJ_FIRST_RIDE)
            for (unsigned i=0;i<g->count;++i) g->players[i].queued=0;
        m->depart=0;
    } else if (m->section<SJ_MINE_SECTIONS && m->step==sj_mine_route(g,m->section).end) {
        /* The next approach begins immediately, without an extra stop or a
         * synthetic button press. The last car has cleared the previous beam. */
        sj_mine_checkpoint(g,m->section+1);
    }
    ++m->step;
    if (g->level==SJ_RUNAWAY && m->section==2 && m->step<=SJ_DESCENT) {
        for (unsigned i=0;i<g->count;++i) g->players[i].queued=0;
        return;
    }
    if (m->rotating) {
        if (m->step<SJ_HOIST) {
            /* Cars are coupled to the hoist. A tap here must not turn into
             * an unexpected jump after the hoist lands. */
            for (unsigned i=0; i<g->count; ++i) g->players[i].queued=0;
            return;
        }
        m->rotating=false;
    }

    /* Remove every jumping rider's weight before sampling anyone's spring.
     * Check all cars before stopping, including two hits from the same pedal. */
    int due, beat=sj_mine_beat(g,&due);
    for (unsigned i=0; i<g->count; ++i) roll(g,i,beat,due);
    for (unsigned i=0; i<g->count; ++i) jump(g,i,beat,due);
    for (unsigned i=0; i<g->count; ++i) check_car(g,i);
    if (g->level==SJ_FIRST_RIDE) g->ready=sj_mine_arrivals(g);
    if (m->beam || m->rock || m->roof) {
        if (!catch_cart(g)) g->retry=SJ_CRASH;
    } else if (m->section==SJ_MINE_SECTIONS && m->step==sj_mine_route(g,m->section).end) {
        g->ready=squad(g);
        g->charge=SJ_CHARGE;
        g->lift=SJ_LIFT;
        g->won=true;
    }
}
