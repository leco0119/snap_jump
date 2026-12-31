// SPDX-License-Identifier: Apache-2.0
/* Host-only entry points for tools/sim/duo_codec.py. Every wire field is a
 * byte or an explicit little-endian byte array. No native model layout,
 * object address, padding, local view or floating-point value travels. */
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t x[2], y[2], vx[2], vy[2];
    uint8_t pose, keys, queued, grace, still, landing, takeoff, splash;
} duo_actor_t;

/* SJ v2 packs fixed-point fields and support seat explicitly. */
typedef struct {
    uint8_t position[4], velocity[2], motion[4];
} crew_actor_t;

/* SJ v8. Section and seat fix x and support. Keep vertical motion and the
 * takeoff decision separate from the pedal's current direction. */
typedef struct {
    uint8_t y[2], vy[2], keys, lean, press, air, source, wrong;
} mine_actor_t;

typedef struct {
    uint8_t magic[2], version, level, flags, cleared, primary;
    uint8_t charge, lift, celebration, retry;
    union {
        uint8_t camera[2]; /* The post office has a fixed camera. */
        struct { uint8_t launched, seals; } spring;
        struct { uint8_t stage, round; } exchange;
    };
    uint8_t tick[4], elapsed[4];
    uint8_t bases;
    union {
        struct { uint8_t plate, ready, far, bells, crossed, wet, upper, crew, falling; };
        /* v3 replaces the grassland mechanisms. Keep the same per-roster
         * packet size so a complete frame can bridge a change of chapter. */
        struct { uint8_t armed, ready, release, net[3], letters[3]; } mail;
        struct { uint8_t reserved, ready, x[2], leg, mode, gate, drops, extra; } parcel;
        struct { uint8_t beam, ready, rock, roof, blame, section, rotating, reserved, depart; } mine;
    };
    union {
        duo_actor_t players[2];  /* SJ v1 is unchanged. */
        struct {
            uint8_t roster;      /* High nibble count, low nibble active seat. */
            crew_actor_t players[SJ_MAX];
        } crew;
        struct { uint8_t roster; mine_actor_t players[SJ_MAX]; } mine;
    } seats;
} duo_wire_t;

enum { SJ_HEADER = 31, SJ_V1_BYTES = 63, SJ_REPLY_FLAG = 1u << 5 };
enum { SJ_MINE_FLAG = 1u << 6, SJ_MINE_CLEAR = 1u << (SJ_MINE-1), SJ_MINE_VERSION = 8 };
enum { SJ_FIRST_FLAG = 1u << 7, SJ_FIRST_CLEAR = 1u << (SJ_FIRST_RIDE-1) };
/* The primary controller only uses bits 0..2. Carry the two additional
 * marks across every chapter without enlarging the per-roster packets. */
enum { HEAD_MARK=1u<<6, RUN_MARK=1u<<7, HEAD_CLEAR=1u<<(SJ_HEADROOM-1),
       RUN_CLEAR=1u<<(SJ_RUNAWAY-1), SJ_MINE_EXTRA_VERSION=9,
       HOOK_USED=8, HOOK_RETURN=16, HUNG_MASK=7 };
_Static_assert(sizeof(mine_actor_t)==10, "Invalid SJ v8 layout");
_Static_assert(sizeof(duo_actor_t) == 16 && offsetof(duo_wire_t, seats) == SJ_HEADER, "Invalid SJ v1 layout");
_Static_assert(sizeof(crew_actor_t) == 10 && sizeof(duo_wire_t) == 92, "Invalid SJ v2 layout");

int sj_snapshot_size_v1(void)
{
    if (!duo_session) return 0;
    unsigned count = duo_session->game.count;
    if (count < SJ_MIN || count > SJ_MAX) return 0;
    return count == 2 ? SJ_V1_BYTES : SJ_HEADER + 1 + (int)count*(int)sizeof(crew_actor_t);
}

static void put_le(uint8_t *out, unsigned size, uint32_t value)
{
    for (unsigned i = 0; i < size; ++i) out[i] = (uint8_t)(value >> (8*i));
}

static uint32_t read_le(const uint8_t *in, unsigned size)
{
    uint32_t value = 0;
    for (unsigned i = 0; i < size; ++i) value |= (uint32_t)in[i] << (8*i);
    return value;
}

static int velocity(const uint8_t *in)
{
    int n = (int)read_le(in, 2);
    return n >= 32768 ? n - 65536 : n;
}

static bool valid_supports(const sj_game_t *g)
{
    for (unsigned i = 0; i < g->count; ++i) {
        const sj_player_t *p = &g->players[i];
        if (p->support < -1 || p->support >= (int)g->count ||
            (p->support >= 0) != (p->contact == SJ_SHOULDER)) return false;
    }
    /* All indices are in range. Reject loops of any length before installing. */
    for (unsigned i = 0; i < g->count; ++i) {
        unsigned visited = 0;
        for (int at = (int)i; at >= 0; at = g->players[at].support) {
            if (visited & (1u << at)) return false;
            visited |= 1u << at;
        }
    }
    return true;
}

static bool pack_crew_actor(crew_actor_t *a, const sj_player_t *p, unsigned held)
{
    /* x:14, y:13, support+1:3, facing:1, short jump:1. A zero support
     * value means nobody beneath the player, including for seat zero. */
    if ((unsigned)p->x >= (1u << 14) || (unsigned)p->y >= (1u << 13) ||
        p->vx < -64 || p->vx > 63 || p->vy < -256 || p->vy > 255) return false;
    put_le(a->position, 4, (uint32_t)p->x | ((uint32_t)p->y << 14) |
           ((uint32_t)(p->support+1) << 27) | ((uint32_t)(p->face < 0) << 30) |
           ((uint32_t)p->short_jump << 31));
    put_le(a->velocity, 2, (unsigned)(p->vx+64) | ((unsigned)(p->vy+256) << 7));
    put_le(a->motion, 4, p->keys | (held << 3) | ((unsigned)p->contact << 6) |
           (p->queued << 9) | (p->grace << 13) | (p->still << 16) | (p->landing << 19) |
           (p->takeoff << 23) | (p->splash << 25));
    return true;
}

static bool read_crew_actor(sj_player_t *p, unsigned *held, const crew_actor_t *a)
{
    uint32_t xy = read_le(a->position, 4);
    uint32_t speed = read_le(a->velocity, 2);
    uint32_t motion = read_le(a->motion, 4);
    if (motion >> 31) return false; /* Reserved. */
    p->x = (int)(xy & 0x3fff);
    p->y = (int)((xy >> 14) & 0x1fff);
    p->support = (int)((xy >> 27) & 7) - 1;
    p->face = (xy & (1u << 30)) ? -1 : 1;
    p->short_jump = (xy >> 31) != 0;
    p->vx = (int)(speed & 127) - 64;
    p->vy = (int)(speed >> 7) - 256;
    p->keys = motion & 7;
    *held = (motion >> 3) & 7;
    p->contact = (sj_contact_t)((motion >> 6) & 7);
    p->queued = (motion >> 9) & 15;
    p->grace = (motion >> 13) & 7;
    p->still = (motion >> 16) & 7;
    p->landing = (motion >> 19) & 15;
    p->takeoff = (motion >> 23) & 3;
    p->splash = (motion >> 25) & 63;
    return true;
}

_Static_assert(SJ_NET_TICKS < 16 && SJ_FLIGHT < 32, "Mail field exceeds its wire width");

static unsigned mail_version(unsigned level)
{
    return level==SJ_MAIL ? 5 : level==SJ_FIRST_MAIL ? 3 : 4;
}

static void write_mail(duo_wire_t *w, const sj_game_t *g)
{
    w->version = mail_version(g->level);
    if (g->level==SJ_MAIL_LINE) {
        w->spring.launched = g->mail.launched;
        w->spring.seals = g->mail.seals;
    } else if (g->level==SJ_MAIL) {
        w->exchange.stage = g->mail.swap;
        w->exchange.round = g->mail.round;
    }
    if (g->mail.returning) {
        const sj_parcel_t *box = &g->mail.parcel;
        w->flags |= SJ_REPLY_FLAG;
        w->parcel.ready = g->ready;
        put_le(w->parcel.x, 2, box->x);
        w->parcel.leg = box->leg;
        w->parcel.mode = box->mode;
        w->parcel.gate = box->gate;
        w->parcel.drops = box->drops;
        return;
    }
    w->mail.armed = g->mail.armed;
    w->mail.ready = g->ready;
    w->mail.release = g->mail.release;
    for (unsigned i=0; i<3; ++i) {
        w->mail.net[i] = g->mail.net[i*2] | (g->mail.net[i*2+1]<<4);
        w->mail.letters[i] = (g->mail.pos[i]<<5) | g->mail.flight[i];
    }
}

static bool read_mail(sj_game_t *g, const duo_wire_t *w)
{
    sj_mail_t *m = &g->mail;
    unsigned all = (1u << g->count) - 1;
    if (w->retry || (w->flags & 24) || (w->lift && w->lift != SJ_LIFT)) return false;
    if (g->level==SJ_MAIL_LINE) {
        m->launched = w->spring.launched;
        m->seals = w->spring.seals;
        if (m->launched > all || (m->seals & ~0x15u)) return false;
    } else if (g->level==SJ_MAIL) {
        m->swap = w->exchange.stage;
        m->round = w->exchange.round;
        if (m->swap > 2 || m->round > 3 || (!m->swap != !m->round)) return false;
    } else if (read_le(w->camera, 2)) return false;
    if (w->flags & SJ_REPLY_FLAG) {
        *m = (sj_mail_t){.returning=true};
        sj_parcel_t *box = &m->parcel;
        g->ready = w->parcel.ready;
        box->x = (uint16_t)read_le(w->parcel.x, 2);
        box->leg = w->parcel.leg;
        box->mode = w->parcel.mode;
        box->gate = w->parcel.gate;
        box->drops = w->parcel.drops;
        bool done = box->mode==SJ_BOX_DONE;
        return !w->parcel.reserved && !w->parcel.extra && box->x<=SJ_SIZE &&
               box->leg<sj_parcel_legs(g) && box->mode<=SJ_BOX_DONE && box->gate<=1 &&
               done==((w->flags & 4)!=0) && done==(w->lift==SJ_LIFT) &&
               g->ready==(done ? all : 0);
    }
    m->armed = w->mail.armed;
    m->release = w->mail.release;
    g->ready = w->mail.ready;
    if ((m->armed|m->release|g->ready) > all || (m->armed & m->release)) return false;
    for (unsigned i=0; i<SJ_MAX; ++i) {
        m->net[i] = (w->mail.net[i/2] >> (4*(i%2))) & 15;
        if (m->net[i] > SJ_NET_TICKS || (m->net[i] && !(m->armed & (1u<<i)))) return false;
    }
    unsigned taken=0;
    bool finished=true;
    for (unsigned i=0; i<3; ++i) {
        unsigned start = sj_mail_start(g,i), end = sj_mail_end(g,i);
        unsigned pos = m->pos[i] = w->mail.letters[i] >> 5;
        unsigned flight = m->flight[i] = w->mail.letters[i] & 31;
        if (flight > SJ_FLIGHT || (flight && (!pos || pos==7))) return false;
        if (!end) {
            if (pos) return false;
            continue;
        }
        if (!pos && (!i || g->level==SJ_FIRST_MAIL)) return false;
        if (pos == 7) continue;
        finished = false;
        if (!pos) continue;
        if (pos<start || pos>end) return false;
        if (!flight || pos!=end) {
            unsigned target = flight ? pos+1 : pos;
            unsigned reserved = 1u << target;
            if (taken & reserved) return false;
            taken|=reserved;
        }
    }
    if (g->level==SJ_MAIL) {
        if (finished && (m->swap!=2 || m->round!=3)) return false;
        if (m->swap==1) {
            if (m->armed || m->release || g->ready) return false;
            for (unsigned i=0; i<SJ_LETTERS; ++i)
                if (m->flight[i] || m->pos[i]!=sj_mail_stop(g,i)) return false;
        }
    }
    /* The last outbound stamp and the change of direction are one update. */
    if (g->level==SJ_MAIL_RETURN && finished) return false;
    return finished == (w->lift == SJ_LIFT);
}

static unsigned mine_version(unsigned level)
{
    return level==SJ_HEADROOM || level==SJ_RUNAWAY ? SJ_MINE_EXTRA_VERSION : SJ_MINE_VERSION;
}

static void write_mine(duo_wire_t *w, const session_t *s)
{
    const sj_game_t *g=&s->game;
    const sj_mine_t *m=&g->mine;
    w->version=mine_version(g->level);
    w->mine.section=m->section;
    w->mine.rotating=m->rotating;
    if (g->level==SJ_HEADROOM) {
        w->mine.rotating=m->swing;
        w->mine.reserved=m->tilted;
    } else if (g->level==SJ_RUNAWAY) {
        w->mine.rotating=m->hung|(m->used?HOOK_USED:0)|(m->resuming?HOOK_RETURN:0);
        w->mine.reserved=m->hold;
    }
    put_le(w->camera,2,m->step);
    w->mine.beam=m->beam;
    w->mine.rock=m->rock;
    w->mine.roof=m->roof;
    w->mine.blame=m->blame;
    w->mine.depart=m->depart;
    w->seats.mine.roster=(g->count<<4)|g->active;
    for (unsigned i=0; i<g->count; ++i) {
        const sj_player_t *p=&g->players[i];
        mine_actor_t *a=&w->seats.mine.players[i];
        put_le(a->y,2,p->y);
        put_le(a->vy,2,(uint32_t)p->vy);
        a->keys=p->keys|(s->seats[i]<<3)|(p->queued<<6)|((p->face<0)<<7);
        a->lean=m->lean[i];
        a->press=m->press[i];
        a->air=m->air[i];
        a->source=m->source[i];
        a->wrong=m->wrong[i];
    }
}

/* Bytes 28 and 29 are level-specific. Validate before using a rescue seat
 * as an index or allowing a restored timer to run. */
static bool read_mine_event(sj_game_t *g, const duo_wire_t *w)
{
    sj_mine_t *m=&g->mine;
    unsigned flags=w->mine.rotating, value=w->mine.reserved;
    if (g->level==SJ_HEADROOM) {
        unsigned passed=m->step<SJ_APPROACH ? 0 : 1+(m->step-SJ_APPROACH)/SJ_PITCH;
        if (passed>g->count) passed=g->count;
        if (flags>1 || value>=(1u<<passed) || ((flags||value) && m->section!=1)) return false;
        if (flags && (!passed || passed==g->count || !(value&(1u<<(passed-1))))) return false;
        m->swing=flags!=0;
        m->tilted=value;
        return true;
    }
    if (g->level==SJ_RUNAWAY) {
        m->hung=flags&HUNG_MASK;
        m->used=(flags&HOOK_USED)!=0;
        m->resuming=(flags&HOOK_RETURN)!=0;
        m->hold=value;
        if ((flags|value) && (m->section!=SJ_MINE_SECTIONS ||
            m->step<SJ_APPROACH+SJ_FAST_PITCH || !m->used)) return false;
        if ((flags & ~(HOOK_USED|HOOK_RETURN|HUNG_MASK)) || m->hung>g->count) return false;
        if (!m->hung) return !value && !m->resuming;
        int due,beat=sj_mine_beat(g,&due);
        return !g->retry && !g->won && value && value<=(m->resuming?SJ_RELAUNCH:SJ_HOOK_TIME) &&
               !due && beat>=m->hung && sj_mine_tile(g,m->section,beat-m->hung)==SJ_MINE_RAMP;
    }
    m->rotating=flags!=0;
    return !value && (!flags || (flags==1 && g->level==SJ_MINE && m->section>1 &&
            m->step && m->step<SJ_HOIST && !g->retry));
}

static bool read_mine(session_t *s, const duo_wire_t *w)
{
    sj_game_t *g=&s->game;
    sj_mine_t *m=&g->mine;
    unsigned all=(1u<<g->count)-1;
    m->step=(uint16_t)read_le(w->camera,2);
    m->beam=w->mine.beam;
    m->rock=w->mine.rock;
    m->roof=w->mine.roof;
    m->blame=w->mine.blame;
    m->depart=w->mine.depart;
    unsigned hits=m->beam|m->rock|m->roof;
    m->section=w->mine.section;
    sj_mine_route_t route=sj_mine_route(g,m->section);
    unsigned end=route.end;
    bool intro=g->level==SJ_FIRST_RIDE;
    if (!end || (w->flags&24) || w->bases ||
        (intro && (m->beam || m->roof || m->blame)) ||
        m->depart>all || (m->depart && m->step) ||
        w->seats.mine.roster!=((g->count<<4)|g->active) ||
        route.offset+m->step!=g->elapsed || m->step>end ||
        g->won!=(m->section==SJ_MINE_SECTIONS && m->step==end) ||
        (hits|m->blame)>all || (m->beam&m->rock) || ((m->beam|m->rock)&m->roof) ||
        (!hits && m->blame) || (!!hits!=!!g->retry) || g->retry>SJ_CRASH ||
        g->ready!=sj_mine_arrivals(g) || g->lift!=(g->won?SJ_LIFT:0) ||
        g->charge!=(g->won?SJ_CHARGE:0)) return false;
    sj_mine_arrange(g,m->section);
    if (!read_mine_event(g,w)) return false;
    for (unsigned pos=0; pos<g->count; ++pos) {
        unsigned i=sj_mine_seat(g,pos);
        const mine_actor_t *a=&w->seats.mine.players[i];
        unsigned neighbors=pos ? 1u<<sj_mine_seat(g,pos-1) : 0;
        if (pos+1<g->count) neighbors|=1u<<sj_mine_seat(g,pos+1);
        sj_player_t *p=&g->players[i];
        p->y=(int)read_le(a->y,2);
        p->vy=velocity(a->vy);
        if (a->press>SJ_PRIME || a->lean>SJ_RIGHT || (!!a->press!=!!a->lean) ||
            (i+1==m->hung && (!a->air || (!!a->source!=m->resuming))) ||
            (intro && (a->lean || a->source || a->wrong || (a->keys&3))) ||
            a->air>SJ_RISE_TICKS || (a->air && a->lean) ||
            ((a->source|a->wrong)&~neighbors) || (a->source&a->wrong) ||
            (!a->air && (a->source || a->wrong || p->y!=SJ_RAIL*SJ_SUB)) ||
            p->y>SJ_RAIL*SJ_SUB || abs(p->vy)>12*SJ_SUB) return false;
        p->contact=a->air?SJ_AIR:SJ_GROUND;
        p->face=(a->keys&128)?-1:1;
        p->keys=a->keys&7;
        p->queued=(a->keys>>6)&1;
        s->seats[i]=(a->keys>>3)&7;
        m->lean[i]=a->lean;
        m->press[i]=a->press;
        m->air[i]=a->air;
        m->source[i]=a->source;
        m->wrong[i]=a->wrong;
    }
    return true;
}

int sj_duo_pack_v1(uint8_t *out, size_t size)
{
    const session_t *s = duo_session;
    if (!s || !out || !size || size != (size_t)sj_snapshot_size_v1() || !valid_supports(&s->game)) return -1;
    const sj_game_t *g = &s->game;
    if (g->level>=SJ_FACTORY) return -1; /* Local-only. No two-axis wire format yet. */
    bool duo = g->count == 2;
    duo_wire_t w = {
        .magic = {'S','J'}, .version = duo ? 1 : 2, .level = g->level,
        .flags = (duo ? g->active : 0) | (g->paused << 1) | (g->won << 2) |
                 ((g->bridge != 0) << 3) | ((g->deck != 0) << 4),
        .cleared = s->cleared[g->count], .primary = s->primary,
        .charge = g->charge, .lift = g->lift, .celebration = g->celebration, .retry = g->retry,
        .bases = g->bases, .plate = g->plate, .ready = g->ready, .far = g->far,
        .bells = g->bells, .crossed = g->crossed, .wet = g->wet, .upper = g->upper,
        .crew = g->crew, .falling = g->falling,
    };
    if (s->cleared[g->count]&SJ_MINE_CLEAR) w.flags|=SJ_MINE_FLAG;
    if (s->cleared[g->count]&SJ_FIRST_CLEAR) w.flags|=SJ_FIRST_FLAG;
    if (s->cleared[g->count]&HEAD_CLEAR) w.primary|=HEAD_MARK;
    if (s->cleared[g->count]&RUN_CLEAR) w.primary|=RUN_MARK;
    if (sj_is_mail(g->level)) write_mail(&w,g);
    else put_le(w.camera, 2, g->camera);
    put_le(w.tick, 4, g->tick);
    put_le(w.elapsed, 4, g->elapsed);
    if (sj_is_mine(g->level)) {
        write_mine(&w,s);
        memcpy(out,&w,size);
        return 0;
    }
    if (!duo) w.seats.crew.roster = (g->count << 4) | g->active;
    for (unsigned i = 0; i < g->count; ++i) {
        const sj_player_t *p = &g->players[i];
        if (!duo) {
            if (!pack_crew_actor(&w.seats.crew.players[i], p, s->seats[i])) return -1;
            continue;
        }
        duo_actor_t *a = &w.seats.players[i];
        /* The only possible carrier in a two-seat room is the other player. */
        put_le(a->x, 2, p->x);
        put_le(a->y, 2, p->y);
        put_le(a->vx, 2, (uint32_t)p->vx);
        put_le(a->vy, 2, (uint32_t)p->vy);
        a->pose = p->contact | ((p->face < 0) << 3) | (p->short_jump << 4);
        a->keys = p->keys | (s->seats[i] << 3);
        a->queued = p->queued;
        a->grace = p->grace;
        a->still = p->still;
        a->landing = p->landing;
        a->takeoff = p->takeoff;
        a->splash = p->splash;
    }
    memcpy(out, &w, size);
    return 0;
}

/* Decode into scratch storage first. Even a packet with a valid transport
 * checksum cannot install invalid indices, cyclic supports or huge positions. */
static bool duo_decode(session_t *s, const uint8_t *data, size_t size)
{
    duo_wire_t w = {0};
    if (!data || !size || size != (size_t)sj_snapshot_size_v1()) return false;
    memcpy(&w, data, size);
    unsigned count = duo_session->game.count;
    unsigned all = (1u << count)-1;
    bool duo = count == 2;
    if (!duo && (((unsigned)w.seats.crew.roster >> 4) != count || (w.seats.crew.roster & 15u) >= count ||
                 (w.flags & 1))) return false;
    bool mail = sj_is_mail(w.level);
    bool mine = sj_is_mine(w.level);
    unsigned version = mine ? mine_version(w.level) : mail ? mail_version(w.level) : duo ? 1 : 2;
    unsigned progress = w.cleared | ((w.flags&SJ_MINE_FLAG) ? SJ_MINE_CLEAR : 0);
    if (w.flags&SJ_FIRST_FLAG) progress|=SJ_FIRST_CLEAR;
    if (w.primary&HEAD_MARK) progress|=HEAD_CLEAR;
    if (w.primary&RUN_MARK) progress|=RUN_CLEAR;
    w.primary &= ~(HEAD_MARK|RUN_MARK);
    w.flags &= ~(SJ_MINE_FLAG|SJ_FIRST_FLAG);
    if (w.magic[0] != 'S' || w.magic[1] != 'J' || w.version != version ||
        (!mine && !mail && (w.level < SJ_MEADOW || w.level > SJ_MILL)) ||
        w.flags > (w.level==SJ_MAIL_RETURN ? 63 : 31) ||
        w.primary > 7 || w.charge > SJ_CHARGE || w.lift > SJ_LIFT ||
        w.celebration > 3*SJ_HZ || w.bases > all) return false;
    sj_game_t *g = &s->game;
    sj_start(g, count, w.level); /* Derive width and exit from the versioned map. */
    if (mail) {
        if (!read_mail(g, &w)) return false;
    } else if (mine) {
        g->ready=w.mine.ready;
    } else {
        if (w.retry > SJ_RETRY || (w.retry != 0) != (w.wet != 0) ||
            ((unsigned)w.bases | w.plate | w.ready | w.far | w.bells | w.crossed | w.wet |
             w.upper | w.crew | w.falling) > all) return false;
        g->plate = w.plate;
        g->ready = w.ready;
        g->far = w.far;
        g->bells = w.bells;
        g->crossed = w.crossed;
        g->wet = w.wet;
        g->upper = w.upper;
        g->crew = w.crew;
        g->falling = w.falling;
    }
    g->active = duo ? (w.flags & 1) : (w.seats.crew.roster & 15);
    g->paused = (w.flags & 2) != 0;
    g->won = (w.flags & 4) != 0;
    g->bridge = (w.flags & 8) ? SJ_SPAN : 0;
    g->deck = (w.flags & 16) ? SJ_SPAN : 0;
    s->cleared[count] = progress;
    s->primary = w.primary;
    g->charge = w.charge;
    g->lift = w.lift;
    g->celebration = w.celebration;
    g->retry = w.retry;
    g->camera = (mail || mine) ? 0 : (int)read_le(w.camera, 2);
    g->tick = read_le(w.tick, 4);
    g->elapsed = read_le(w.elapsed, 4);
    g->bases = w.bases;
    if (g->camera > g->width-SJ_SIZE || (g->paused && (g->retry || g->won)) ||
        (g->won && (g->ready != all || g->retry || g->lift != SJ_LIFT))) return false;
    if (mine) return read_mine(s,&w);
    for (unsigned i = 0; i < count; ++i) {
        sj_player_t *p = &g->players[i];
        if (duo) {
            const duo_actor_t *a = &w.seats.players[i];
            if (a->pose > 31 || a->keys > 63) return false;
            p->x = (int)read_le(a->x, 2);
            p->y = (int)read_le(a->y, 2);
            p->vx = velocity(a->vx);
            p->vy = velocity(a->vy);
            p->contact = (sj_contact_t)(a->pose & 7);
            p->support = p->contact == SJ_SHOULDER ? 1-(int)i : -1;
            p->face = (a->pose & 8) ? -1 : 1;
            p->short_jump = (a->pose & 16) != 0;
            p->keys = a->keys & 7;
            s->seats[i] = a->keys >> 3;
            p->queued = a->queued;
            p->grace = a->grace;
            p->still = a->still;
            p->landing = a->landing;
            p->takeoff = a->takeoff;
            p->splash = a->splash;
        } else if (!read_crew_actor(p, &s->seats[i], &w.seats.crew.players[i])) {
            return false;
        }
        bool launched = (g->mail.launched & (1u<<i)) != 0;
        if (p->x > g->width*SJ_SUB || p->y > SJ_SIZE*SJ_SUB ||
            abs(p->vx) > 4*SJ_SUB || p->vy>10*SJ_SUB || p->vy < -(launched?SJ_SPRING_SPEED:10*SJ_SUB) ||
            p->contact > SJ_DECK || p->queued > 8 || p->grace > 5 || p->still > 4 ||
            p->landing > 8 || p->takeoff > 2 || p->splash > 38) return false;
    }
    return valid_supports(g);
}

int sj_duo_load_v1(const uint8_t *data, size_t size)
{
    session_t next = {0};
    if (!duo_session || !duo_decode(&next, data, size)) return -1;
    next.local_view = duo_session->local_view;
    for (unsigned n = SJ_MIN; n <= SJ_MAX; ++n) {
        if (n != next.game.count) next.cleared[n] = duo_session->cleared[n];
    }
    *duo_session = next;
    return 0;
}

static bool continuous_motion(const sj_game_t *a, const sj_game_t *b)
{
    /* Never blend across retries, a missing span, a jump/landing or a change
     * of support. A large gap could conceal any of those events. */
    if (a->level != b->level || a->mine.section != b->mine.section ||
        a->mine.rotating != b->mine.rotating ||
        a->mine.hung != b->mine.hung || a->mine.resuming != b->mine.resuming ||
        a->mine.swing != b->mine.swing || a->mine.tilted != b->mine.tilted ||
        a->mail.returning != b->mail.returning ||
        a->mail.launched != b->mail.launched || a->mail.swap != b->mail.swap ||
        a->mail.round != b->mail.round ||
        a->mail.seals != b->mail.seals || a->mail.parcel.mode != b->mail.parcel.mode ||
        a->mail.parcel.leg != b->mail.parcel.leg || a->mail.parcel.gate != b->mail.parcel.gate ||
        a->tick >= b->tick || b->tick - a->tick > 8 ||
        a->won || b->won || a->paused || b->paused || a->retry || b->retry ||
        a->falling || b->falling || a->bridge != b->bridge || a->deck != b->deck ||
        a->plate != b->plate || a->far != b->far || a->ready != b->ready ||
        a->crew != b->crew || a->upper != b->upper || a->lift != b->lift ||
        a->crossed != b->crossed || a->bells != b->bells) return false;
    int dt = (int)(b->tick - a->tick);
    for (unsigned i = 0; i < b->count; ++i) {
        const sj_player_t *p = &a->players[i], *q = &b->players[i];
        if (sj_is_mine(b->level) && (a->mine.lean[i]!=b->mine.lean[i] ||
            a->mine.source[i]!=b->mine.source[i] ||
            (a->mine.press[i]==SJ_PRIME)!=(b->mine.press[i]==SJ_PRIME))) return false;
        if (p->support != q->support || p->contact != q->contact ||
            q->landing > p->landing || q->splash > p->splash || q->vy < p->vy ||
            abs(q->x-p->x) > 8*dt*SJ_SUB || abs(q->y-p->y) > 10*dt*SJ_SUB) return false;
    }
    return true;
}

static int blend_coord(int a, int b, double alpha)
{
    return (int)(a + (b-a)*alpha + 0.5);
}

int sj_duo_smooth_v1(const uint8_t *data, size_t size, double alpha, uint16_t *out, size_t capacity)
{
    session_t previous = {0};
    if (!duo_session || !out || capacity < SJ_SIZE*SJ_SIZE ||
        !(alpha >= 0 && alpha <= 1) || !duo_decode(&previous, data, size)) return -1;
    const sj_game_t *a = &previous.game;
    sj_game_t view = duo_session->game;
    if (alpha < 1 && continuous_motion(a, &view)) {
        view.camera = blend_coord(a->camera, view.camera, alpha);
        if (sj_is_mine(view.level)) {
            view.mine.step=(uint16_t)blend_coord(a->mine.step,view.mine.step,alpha);
            view.elapsed=sj_mine_route(&view,view.mine.section).offset+view.mine.step;
        }
        for (unsigned i = 0; i < view.count; ++i) {
            sj_player_t *p = &view.players[i];
            p->x = blend_coord(a->players[i].x, p->x, alpha);
            p->y = blend_coord(a->players[i].y, p->y, alpha);
        }
        /* Anchor every rider to the root even when seat order is unrelated to
         * tower height. Interpolating each level independently can round apart. */
        for (unsigned i = 0; i < view.count; ++i) {
            sj_player_t *p = &view.players[i];
            int root = (int)i, depth = 0;
            while (view.players[root].support >= 0) {
                root = view.players[root].support;
                ++depth;
            }
            p->y = view.players[root].y - depth*SJ_HAT*SJ_SUB;
        }
    }
    sj_paint(&view, local_focus(duo_session), out, SJ_SIZE);
    return 0;
}
