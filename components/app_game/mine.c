// SPDX-License-Identifier: Apache-2.0
#include "rules.h"

enum { ROCK_HEIGHT=70, SMALL_HEIGHT=32 };

/* One entry per coupler. The arrows are suggested pedals for a low beam.
 * Physics only checks actual clearance, so other valid assists still work. */
static const char *const tracks[SJ_MINE_SECTIONS]={"<s>H<", ">H<s>H<", "<s>H<s>H<"};

unsigned sj_mine_length(unsigned section)
{
    if (!section || section>SJ_MINE_SECTIONS) return 0;
    unsigned n=0;
    while (tracks[section-1][n]) ++n;
    return n;
}

unsigned sj_mine_end(unsigned count, unsigned section)
{
    unsigned n=sj_mine_length(section);
    if (!n || count<SJ_MIN || count>SJ_MAX) return 0;
    return SJ_APPROACH+(n+count-2)*SJ_PITCH+SJ_RUNOUT;
}

unsigned sj_mine_offset(unsigned count, unsigned section)
{
    if (!section || section>SJ_MINE_SECTIONS) return 0;
    unsigned offset=0;
    for (unsigned i=1; i<section; ++i) offset+=sj_mine_end(count,i);
    return offset;
}

void sj_mine_checkpoint(sj_game_t *g, unsigned section)
{
    /* Drop held inputs, assists and in-flight carts together. Keep the local
     * control seat and monotonic tick. Only the track position rolls back. */
    unsigned active=g->active;
    uint32_t tick=g->tick;
    sj_start(g,g->count,SJ_MINE);
    g->active=active;
    g->tick=tick;
    g->mine.section=(uint8_t)section;
    g->elapsed=sj_mine_offset(g->count,section);
}

int sj_mine_action(const sj_game_t *g, unsigned seat, int beat)
{
    if (seat>=g->count || beat<=(int)seat) return 0;
    unsigned index=(unsigned)beat-seat-1;
    if (index>=sj_mine_length(g->mine.section)) return 0;
    switch (tracks[g->mine.section-1][index]) {
    case '<': return SJ_LEFT;
    case '>': return SJ_RIGHT;
    case 's': return 3;
    case 'H': return 4;
    default: return 0;
    }
}

int sj_mine_beat(const sj_game_t *g, int *due)
{
    int passed=g->mine.step-SJ_APPROACH-SJ_DUCK_RADIUS;
    int beat=passed<=0 ? 1 : 2+(passed-1)/SJ_PITCH;
    int total=(int)(g->count+sj_mine_length(g->mine.section)-1);
    if (beat>total) beat=total;
    *due=SJ_APPROACH+(beat-1)*SJ_PITCH-g->mine.step;
    return beat;
}

sj_obstacle_t sj_mine_obstacle(unsigned section, unsigned index)
{
    if (index>=sj_mine_length(section)) return SJ_MINE_BEAM;
    char tile=tracks[section-1][index];
    if (tile=='s') return SJ_MINE_ROOF;
    if (tile=='H') return SJ_MINE_ROCK;
    return SJ_MINE_BEAM;
}

static unsigned pressing(const sj_game_t *g, unsigned seat, unsigned front, unsigned back)
{
    const sj_mine_t *m=&g->mine;
    unsigned sources=0;
    if (seat>=g->count) return 0;
    if (seat && m->lean[seat-1]==front && m->press[seat-1]==SJ_PRIME)
        sources |= BIT(seat-1);
    if (seat+1<g->count && m->lean[seat+1]==back && m->press[seat+1]==SJ_PRIME)
        sources |= BIT(seat+1);
    return sources;
}

unsigned sj_mine_helpers(const sj_game_t *g, unsigned seat)
{
    return pressing(g,seat,SJ_LEFT,SJ_RIGHT);
}

static void pedal(sj_mine_t *m, unsigned i, unsigned keys)
{
    unsigned dir=keys & (SJ_LEFT|SJ_RIGHT);
    if (dir==(SJ_LEFT|SJ_RIGHT)) dir=m->lean[i];
    if (dir!=m->lean[i] || !dir) m->press[i]=0;
    if (dir && m->press[i]<SJ_PRIME) ++m->press[i];
    m->lean[i]=dir;
}

static void roll(sj_game_t *g, unsigned i)
{
    sj_mine_t *m=&g->mine;
    sj_player_t *p=&g->players[i];
    p->vy=0;
    if (m->air[i]) {
        int left=--m->air[i];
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
    /* Light early enough for a guest to respond. A quick tap on the leading
     * edge survives release, but the pedal is sampled only at real takeoff. */
    if (due<=SJ_JUMP_CUE && due>SJ_TAKEOFF && sj_mine_action(g,i,beat)>=3)
        return;
    p->queued=0;
    m->source[i]=sj_mine_helpers(g,i);
    m->wrong[i]=pressing(g,i,SJ_RIGHT,SJ_LEFT);
    m->air[i]=SJ_RISE_TICKS;
    p->contact=SJ_AIR;
}

static void check_car(sj_game_t *g, unsigned i)
{
    sj_mine_t *m=&g->mine;
    int distance=m->step-SJ_APPROACH-(int)i*SJ_PITCH;
    if (distance < -SJ_DUCK_RADIUS) return;
    unsigned index=(distance+SJ_DUCK_RADIUS)/SJ_PITCH;
    if (index>=sj_mine_length(m->section)) return;
    int offset=distance-(int)index*SJ_PITCH;
    sj_obstacle_t tile=sj_mine_obstacle(m->section,index);
    if (tile==SJ_MINE_BEAM) {
        if (offset<=SJ_DUCK_RADIUS && !m->lean[i]) m->beam |= BIT(i);
        return;
    }
    if (offset) return;
    /* Wheel clearance at the centre gives either arc a -22 .. -8 input window.
     * A boosted arc clearing the small rock intersects the canopy on its way. */
    int height=UNIT(SJ_RAIL)-g->players[i].y;
    if (height<UNIT(tile==SJ_MINE_ROCK ? ROCK_HEIGHT : SMALL_HEIGHT)) {
        m->rock |= BIT(i);
        /* A reversed pedal explains a miss only if a boosted arc would clear it. */
        if (!m->source[i] && height>=UNIT(SMALL_HEIGHT))
            m->blame |= m->wrong[i];
    } else if (tile==SJ_MINE_ROOF && m->source[i]) {
        m->roof |= BIT(i);
        m->blame |= m->source[i];
    }
}

void sj_mine_step(sj_game_t *g)
{
    sj_mine_t *m=&g->mine;
    if (!m->step) {
        /* A touch-down and release can both arrive before the next host tick. */
        if (!m->depart) return;
        m->depart=0;
    } else if (m->section<SJ_MINE_SECTIONS && m->step==sj_mine_end(g->count,m->section)) {
        /* The next approach begins immediately, without an extra stop or a
         * synthetic button press. The last car has cleared the previous beam. */
        sj_mine_checkpoint(g,m->section+1);
    }
    ++m->step;

    /* Remove every jumping rider's weight before sampling anyone's spring.
     * Check all cars before stopping, including two hits from the same pedal. */
    for (unsigned i=0; i<g->count; ++i) roll(g,i);
    int due, beat=sj_mine_beat(g,&due);
    for (unsigned i=0; i<g->count; ++i) jump(g,i,beat,due);
    for (unsigned i=0; i<g->count; ++i) check_car(g,i);
    if (m->beam || m->rock || m->roof) {
        g->retry=SJ_CRASH;
    } else if (m->section==SJ_MINE_SECTIONS && m->step==sj_mine_end(g->count,m->section)) {
        g->ready=squad(g);
        g->charge=SJ_CHARGE;
        g->lift=SJ_LIFT;
        g->won=true;
    }
}
