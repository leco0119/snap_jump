// SPDX-License-Identifier: Apache-2.0
/* Host-only entry points for tools/sim/duo_codec.py. Every wire field is a
 * byte or an explicit little-endian byte array. No native model layout,
 * object address, padding, local view or floating-point value travels. */
#include <stdlib.h>
#include <string.h>
#include "../../app_game/include/balance.h"
#include "../../app_game/include/winch.h"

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
        struct { uint8_t gear, clock; } reel;
        struct { uint8_t stage, round; } exchange;
    };
    uint8_t tick[4], elapsed[4];
    uint8_t bases;
    union {
        struct { uint8_t plate, ready, far, bells, crossed, wet, upper, crew, falling; };
        struct { uint8_t plate, ready, far, phase, travel, wet, timer, rigging, falling; } meadow;
        /* v3 replaces the grassland mechanisms. Keep the same per-roster
         * packet size so a complete frame can bridge a change of chapter. */
        struct { uint8_t armed, ready, release, net[3], letters[3]; } mail;
        struct { uint8_t swing, ready, x[2], leg, mode, gate, drops, run; } parcel;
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
enum { SJ_MINE_FLAG = 1u << 6, SJ_MINE_CLEAR = 1u << (SJ_MINE-1), SJ_MINE_VERSION = 8,
       SJ_TAIL_LEADS_VERSION = 10, SJ_TRANSFER_VERSION = 11 };
enum { SJ_FIRST_FLAG = 1u << 7, SJ_FIRST_CLEAR = 1u << (SJ_FIRST_RIDE-1) };
/* The primary controller only uses bits 0..2. Carry the two additional
 * marks across every chapter without enlarging the per-roster packets. */
enum { HEAD_MARK=1u<<6, RUN_MARK=1u<<7, HEAD_CLEAR=1u<<(SJ_HEADROOM-1),
       RUN_CLEAR=1u<<(SJ_RUNAWAY-1), SJ_MINE_EXTRA_VERSION=9,
       HOOK_USED=8, HOOK_RETURN=16, HOOK_HOIST=32, HUNG_MASK=7 };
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

/* On the roof the predicted landing follows the airborne hat. Validate its
 * one-based seat before either the live or interpolated view can index it. */
static bool valid_mill_roof(const sj_game_t *g)
{
    const sj_meadow_t *m=&g->meadow;
    if (m->timer>=SJ_MAIL_WIND || g->bridge || g->deck || g->bases || g->plate || g->far ||
        g->lift!=(m->phase==SJ_MILL_SEALED ? SJ_LIFT : 0)) return false;
    if (m->phase==SJ_MILL_FLY)
        return m->carrier && m->carrier<=g->count && m->travel<=SJ_MILL_GLIDE &&
               g->players[m->carrier-1].contact==SJ_AIR;
    if (m->carrier) return false;
    if (m->phase==SJ_MILL_LOST) return m->travel<SJ_MILL_MISS;
    return (m->phase==SJ_MILL_SEEK || m->phase==SJ_MILL_SEALED) && !m->travel;
}

static bool valid_supports(const sj_game_t *g)
{
    if (g->level==SJ_MILL && g->meadow.stage==2 && !valid_mill_roof(g)) return false;
    for (unsigned i = 0; i < g->count; ++i) {
        const sj_player_t *p = &g->players[i];
        if (p->support < -1 || p->support >= (int)g->count ||
            (p->support >= 0) != (p->contact == SJ_SHOULDER)) return false;
        /* Existing contact and takeoff bits carry the fork without a
         * new packet. Neither the perch nor a stomp survives its exit. */
        if (g->level==SJ_RELAY && g->meadow.stage==2 && g->meadow.hook==SJ_TEAL) {
            if (!sj_balance_fork(g) && (p->contact==SJ_STAIR || p->takeoff)) return false;
            if (p->contact==SJ_STAIR && (p->y!=SJ_BAL_TOP*SJ_SUB ||
                abs(p->x-sj_balance_mid(g)*SJ_SUB)>=SJ_BAL_SLOT*SJ_SUB)) return false;
        }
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

/* The widest grassland needs only nine camera bits. Preserve the first
 * assignment in bits 9..14 even before crossing the checkpoint. Fixed-screen
 * follow-ups set bit 15 and replace the camera coordinate with a stage. */
enum { SCENE_BIT=1u<<15, TEAM_SHIFT=9, PAN_MASK=(1u<<TEAM_SHIFT)-1 };
_Static_assert(SJ_MAX+TEAM_SHIFT <= 15, "Too many seats for meadow assignment");
_Static_assert(SJ_RIVER_ORIGIN < (1u<<TEAM_SHIFT), "River pier exceeds meadow camera");

/* Byte 29 holds two independent decisions. The cable powers the first
 * stroke. The bell selects how to read the rest of the crossing. */
enum { RELAY_HOOK_SHIFT=2, RELAY_RIG_MASK=(1u<<RELAY_HOOK_SHIFT)-1,
       RELAY_BELLS=2, RELAY_RUNG=3 };

static bool valid_winch(const sj_game_t *g)
{
    const sj_meadow_t *m=&g->meadow;
    unsigned passengers=((1u<<g->count)-1)^m->team;
    unsigned moving=g->plate | g->bases;
    if ((moving & m->team) || (g->plate & g->bases) ||
        (m->phase>=SJ_WINCH_HOOK && moving!=passengers) ||
        (m->phase!=SJ_WINCH_LAND && g->far!=m->team) ||
        (m->phase!=SJ_WINCH_SLIDE && m->timer) ||
        g->lift!=(m->phase==SJ_WINCH_EXIT ? SJ_LIFT : 0) ||
        (g->won && m->phase!=SJ_WINCH_EXIT)) return false;
    switch (m->phase) {
    case SJ_WINCH_LAND: return m->travel>=SJ_STROKE && !moving;
    case SJ_WINCH_REWIND: return m->travel && !moving;
    case SJ_WINCH_BOARD: return !m->travel && !g->plate;
    case SJ_WINCH_HOOK: return m->travel<=SJ_WINCH_STOP;
    case SJ_WINCH_SLIDE:
        return g->plate==passengers && m->travel==SJ_WINCH_FIRST && m->timer<SJ_WINCH_TICKS;
    case SJ_WINCH_CATCH: return g->plate!=0;
    case SJ_WINCH_HOME: return !g->plate && m->travel<SJ_WINCH_END;
    case SJ_WINCH_EXIT: return !g->plate && m->travel==SJ_WINCH_END;
    default: return false;
    }
}

static bool valid_relay(const sj_game_t *g)
{
    const sj_meadow_t *m=&g->meadow;
    bool rigged=m->stage || g->lift;
    bool rung=m->stage==2 || (m->stage==1 && m->phase==RELAY_RUNG);
    if (m->rig>SJ_TEAL || (m->rig!=0)!=rigged ||
        m->hook>SJ_TEAL || (m->hook!=0)!=rung) return false;
    if (!m->stage) return true;
    if (g->bridge || g->deck) return false;
    if (m->stage==1) {
        if (m->phase>RELAY_RUNG || m->travel>SJ_STROKE || m->travel%2 ||
            m->timer>SJ_HZ/2 || (m->timer && m->phase!=RELAY_BELLS)) return false;
        if (m->phase>=RELAY_BELLS) return m->travel==SJ_STROKE;
        return m->phase ? m->travel<SJ_STROKE : !m->travel;
    }
    if (m->stage!=2 || m->travel>2*SJ_STROKE) return false;
    if (m->hook==SJ_GOLD) return valid_winch(g);
    /* The returning hull still moves two pixels per step. On the log,
     * timer measures the pitch of the hull, with SJ_BAL_LEVEL horizontal. */
    if (m->timer>2*SJ_BAL_LEVEL || (g->won && m->phase!=SJ_BAL_DOCK) ||
        (g->plate & g->far) || ((g->plate | g->far) & ~g->bases)) return false;
    switch (m->phase) {
    case SJ_BAL_RETURN: return m->travel && m->travel<=SJ_STROKE && !(m->travel%2) && !m->timer;
    case SJ_BAL_BOARD: return !m->travel && m->timer<2*SJ_BAL_LEVEL;
    case SJ_BAL_STERN: return m->travel<SJ_STROKE;
    case SJ_BAL_BOW: return m->travel>=SJ_STROKE && m->travel<2*SJ_STROKE;
    case SJ_BAL_DOCK: return m->travel==2*SJ_STROKE;
    default: return false;
    }
}

static void write_meadow(duo_wire_t *w, const sj_game_t *g)
{
    unsigned tag=g->meadow.team<<TEAM_SHIFT;
    if (g->level==SJ_RELAY) w->meadow.rigging=g->meadow.rig | (g->meadow.hook<<RELAY_HOOK_SHIFT);
    if (g->level==SJ_MILL && g->meadow.stage==2) w->meadow.rigging=g->meadow.carrier;
    if (g->meadow.stage) {
        tag|=SCENE_BIT|g->meadow.stage;
        w->meadow.phase=g->meadow.phase;
        w->meadow.travel=g->meadow.travel;
        w->meadow.timer=g->meadow.timer;
    } else tag|=g->camera;
    put_le(w->camera,2,tag);
}

static bool read_meadow(sj_game_t *g, const duo_wire_t *w)
{
    sj_meadow_t *m=&g->meadow;
    unsigned all=(1u<<g->count)-1;
    unsigned tag=read_le(w->camera,2), position=tag&PAN_MASK;
    unsigned team=(tag & ~SCENE_BIT)>>TEAM_SHIFT;
    bool scene=(tag & SCENE_BIT)!=0;
    unsigned final=g->level==SJ_MEADOW ? 0 : g->level==SJ_SHOULDER_ROOM ? 1 : 2;
    unsigned seats=g->level==SJ_SHOULDER_ROOM ? 1 : g->count/2;
    bool assigned=scene || (final && w->charge==SJ_CHARGE);
    if (w->retry>SJ_RETRY || (w->retry!=0)!=(w->wet!=0) ||
        (team|w->plate|w->ready|w->far|w->wet|w->falling)>all ||
        sj_total(team)!=(assigned ? seats : 0)) return false;
    m->team=team;
    g->plate=w->plate;
    g->ready=w->ready;
    g->far=w->far;
    g->wet=w->wet;
    g->falling=w->falling;
    if (!scene) {
        if ((w->bells|w->crossed|w->upper|w->crew)>all ||
            (g->level==SJ_MILL && w->crew!=team)) return false;
        g->camera=(int)position;
        g->bells=w->bells;
        g->crossed=w->crossed;
        g->upper=w->upper;
        if (g->level!=SJ_RELAY) g->crew=w->crew;
        else if ((w->lift!=0)!=assigned) return false;
    } else {
        if (!position || position>final) return false;
        if (g->level==SJ_MILL && position==2) m->carrier=w->meadow.rigging;
        else if (g->level!=SJ_RELAY && w->meadow.rigging) return false;
        g->width=SJ_SIZE;
        g->exit=SJ_SCENE_EXIT;
        m->stage=position;
        m->phase=w->meadow.phase;
        m->travel=w->meadow.travel;
        m->timer=w->meadow.timer;
        /* Keep level-specific progress within the range used by the renderer. */
        if (g->level==SJ_SHOULDER_ROOM && (m->phase>2 || m->travel>24 || m->timer>30)) return false;
        if (g->level==SJ_MILL && m->stage==1 &&
            (m->phase>3 || m->travel>SJ_BASKET_RISE || m->timer)) return false;
    }
    if (g->level==SJ_RELAY) {
        m->rig=w->meadow.rigging&RELAY_RIG_MASK;
        m->hook=w->meadow.rigging>>RELAY_HOOK_SHIFT;
    }
    return !(w->flags&4) || m->stage==final;
}

_Static_assert(SJ_NET_TICKS < 16 && SJ_FLIGHT < 32 && SJ_HIGH_FLIGHT < 32,
               "Mail field exceeds its wire width");
/* The six pad lights leave two bits in SJ v4 for the letter going overhead. */
enum { HIGH_SHIFT=6, LIGHT_MASK=(1u<<HIGH_SHIFT)-1 };

/* SJ v5. Keep both original low pairs of bits so an ordinary exchange
 * still packs identically. The free high bits carry a one-based catcher
 * and the remaining ticks of the airborne express letter. */
enum { EXCHANGE_MASK=3, CATCHER_SHIFT=2, CATCHER_MASK=7,
       BOUNCE_SHIFT=5, BOUNCE_LOW_BITS=6, BOUNCE_MASK=(1<<BOUNCE_LOW_BITS)-1 };
_Static_assert(SJ_MAX<=CATCHER_MASK && SJ_EXPRESS_TIME<=UINT8_MAX, "Express state too wide");

static unsigned mail_version(unsigned level)
{
    return level==SJ_MAIL ? 5 : level==SJ_FIRST_MAIL ? 3 : 4;
}

static void write_mail(duo_wire_t *w, const sj_game_t *g)
{
    w->version = mail_version(g->level);
    if (g->level==SJ_MAIL_LINE) {
        w->spring.launched = g->mail.launched;
        w->spring.seals = g->mail.seals | (g->mail.high << HIGH_SHIFT);
    } else if (sj_reel_enabled(g) || g->mail.returning) {
        /* The rope crew can set the first stop before the last stamp. */
        w->reel.gear = g->mail.parcel.gear;
        w->reel.clock = g->mail.parcel.clock;
    } else if (g->level==SJ_MAIL) {
        w->exchange.stage = g->mail.swap | (g->mail.rescuer << CATCHER_SHIFT) |
                            ((g->mail.bounce >> BOUNCE_LOW_BITS) << BOUNCE_SHIFT);
        w->exchange.round = g->mail.round | ((g->mail.bounce & BOUNCE_MASK) << 2);
    }
    if (g->mail.returning) {
        const sj_parcel_t *box = &g->mail.parcel;
        w->flags |= SJ_REPLY_FLAG;
        /* SJ v4 has two spare bytes on the parcel leg. Zero remains idle.
         * Encode left and right explicitly to avoid signed-byte conversion. */
        w->parcel.swing = box->swing<0 ? 1 : box->swing>0 ? 2 : 0;
        w->parcel.run = box->run;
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

/* Decode only after the letter positions and net masks are known. Use the
 * original C/D owners, even after the catch has changed the later rota. */
static bool read_express(sj_game_t *g, const duo_wire_t *w)
{
    sj_mail_t *m=&g->mail;
    unsigned ticks=((w->exchange.stage >> BOUNCE_SHIFT) << BOUNCE_LOW_BITS) |
                   (w->exchange.round >> 2);
    unsigned catcher=(w->exchange.stage >> CATCHER_SHIFT) & CATCHER_MASK;
    if (!ticks && !catcher) return true;
    if (ticks>SJ_EXPRESS_TIME || (ticks && catcher) || catcher>g->count ||
        !m->round || (m->round==1 && m->swap!=2)) return false;
    unsigned round=m->round;
    m->round=1;
    unsigned sender=sj_mail_owner(g,3), receiver=sj_mail_owner(g,4);
    m->round=round;
    if (ticks) {
        if (round!=1 || !sj_mail_express(g) ||
            ((m->armed|m->release) & ((1u<<sender)|(1u<<receiver)))) return false;
        m->bounce=(uint8_t)ticks;
    } else {
        unsigned letter=g->count<=3 ? 0 : 1;
        if ((catcher!=sender+1 && catcher!=receiver+1) || m->pos[letter]<4 ||
            (round==1 && (m->pos[letter]!=4 || m->flight[letter]))) return false;
        m->rescuer=(uint8_t)catcher;
    }
    return true;
}

/* Mirror the right-hand path into the same progress coordinates as the left.
 * A miss leaves the high letter in the middle, even if the low one has
 * already been posted. The two end switches can also be hit in either order. */
static bool valid_cross(const sj_game_t *g, const duo_wire_t *w)
{
    const sj_mail_t *m=&g->mail;
    enum { LEFT_LIGHT=1, MIDDLE_LIGHT=4, RIGHT_LIGHT=32 };
    if (m->high>2 || (m->seals & ~(LEFT_LIGHT|MIDDLE_LIGHT|RIGHT_LIGHT)) ||
        !!(m->seals&MIDDLE_LIGHT)!=!!m->high || m->pos[2] || m->flight[2]) return false;
    unsigned airborne=0;
    for (unsigned i=0; i<2; ++i) {
        unsigned pos=m->pos[i], flight=m->flight[i];
        if (!pos || (pos==7 && flight)) return false;
        if (i && pos!=7) pos=7-pos;
        bool high=m->high==i+1;
        if (flight>(high && pos==3 ? SJ_HIGH_FLIGHT : SJ_FLIGHT)) return false;
        if (m->high) {
            /* Small teams take both nets straight to the end pads. */
            if (pos<3 || pos==4 || (pos==5 && (high || g->count<6))) return false;
        } else if (pos>3 || (pos==3 && flight)) return false;
        if (pos==1 && !flight)
            airborne |= 1u<<sj_mail_owner(g,i?5:2);
        else if (!(m->seals & (i ? RIGHT_LIGHT : LEFT_LIGHT))) return false;
    }
    if (m->high || (m->pos[0]==3 && m->pos[1]==4)) {
        if (m->high!=2) airborne |= 1u<<sj_mail_owner(g,3);
        if (m->high!=1) airborne |= 1u<<sj_mail_owner(g,4);
        if (m->launched & (m->launched-1)) return false;
    }
    if (m->launched & ~airborne) return false;
    bool finished=m->pos[0]==7 && m->pos[1]==7;
    if (!finished && (g->ready || w->charge)) return false;
    if (finished && (m->armed || m->release || (m->launched&g->ready))) return false;
    return finished==(w->lift==SJ_LIFT);
}

static bool read_mail(sj_game_t *g, const duo_wire_t *w)
{
    sj_mail_t *m = &g->mail;
    unsigned all = (1u << g->count) - 1;
    if (w->retry || (w->flags & 24) || (w->lift && w->lift != SJ_LIFT)) return false;
    if (g->level==SJ_MAIL_LINE) {
        m->launched = w->spring.launched;
        m->seals = w->spring.seals;
        if (m->launched > all) return false;
        if (g->count>=3) {
            m->high = m->seals >> HIGH_SHIFT;
            m->seals &= LIGHT_MASK;
        }
        if (!sj_mail_cross(g) && (m->seals & ~0x15u)) return false;
    } else if (g->level==SJ_MAIL) {
        m->swap = w->exchange.stage & EXCHANGE_MASK;
        m->round = w->exchange.round & EXCHANGE_MASK;
        if (m->swap > 2 || m->round > 3 || (!m->swap != !m->round)) return false;
    } else if (sj_reel_enabled(g)) {
        if (w->reel.gear>2 || (!w->reel.gear && w->reel.clock)) return false;
        if (!(w->flags&SJ_REPLY_FLAG)) {
            if (w->reel.clock) return false;
            m->parcel.gear = w->reel.gear;
        }
    } else if (g->level==SJ_MAIL_RETURN && (w->flags&SJ_REPLY_FLAG)) {
        if (w->reel.gear) return false;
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
        if (w->parcel.swing>2 || w->parcel.run>SJ_CATCH_RUN ||
            (!w->parcel.swing && w->parcel.run) ||
            (w->parcel.swing && (box->gate || box->mode!=SJ_BOX_AIR)) ||
            (box->gate && box->mode>=SJ_BOX_HOOK)) return false;
        box->swing = w->parcel.swing==1 ? -1 : w->parcel.swing==2 ? 1 : 0;
        box->run = w->parcel.run;
        if (box->leg>=sj_parcel_legs(g)) return false;
        box->gear = w->reel.gear;
        box->clock = w->reel.clock;
        if (box->clock>=sj_parcel_period(g) ||
            (sj_reel_enabled(g) && !box->gear && (box->gate || box->swing || box->mode==SJ_BOX_HOOK ||
                               box->mode==SJ_BOX_SETTLE || box->mode==SJ_BOX_DONE))) return false;
        bool done = box->mode==SJ_BOX_DONE;
        return box->x<=SJ_SIZE && box->leg<sj_parcel_legs(g) &&
               box->mode<=SJ_BOX_SETTLE && box->gate<=1 &&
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
    for (unsigned i=0; i<SJ_LETTERS; ++i) {
        m->pos[i] = w->mail.letters[i] >> 5;
        m->flight[i] = w->mail.letters[i] & 31;
    }
    if (sj_mail_cross(g)) return valid_cross(g,w);
    if (g->level==SJ_MAIL_LINE && g->count==3) {
        /* A bypass is locked on release and remains visible after delivery.
         * The skipped pad itself can never occur in that history. */
        unsigned pos=m->pos[0];
        for (unsigned pad=1; pad<=5; pad+=2) {
            bool lit=(m->seals & (1u<<(pad-1)))!=0;
            if (lit && pos<pad) return false;
            if (!lit && (pos>pad || (pos==pad && m->flight[0]))) return false;
            if ((m->high & (1u<<(pad/2))) &&
                (!lit || (pos==pad && !m->flight[0]) || pos==pad+1)) return false;
        }
    }
    if (m->parcel.gear && !sj_reel_ready(g)) return false;
    unsigned taken=0;
    bool finished=true;
    for (unsigned i=0; i<3; ++i) {
        unsigned start = sj_mail_start(g,i), end = sj_mail_end(g,i);
        unsigned pos = m->pos[i], flight = m->flight[i];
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
            unsigned target = flight ? sj_mail_destination(g,i) : pos;
            unsigned reserved = 1u << target;
            if (taken & reserved) return false;
            taken|=reserved;
        }
    }
    if (g->level==SJ_MAIL) {
        if (!read_express(g,w) || (finished && (m->swap!=2 || m->round!=3))) return false;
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
    /* X is derived from the order. Older peers would silently put the
     * right inputs on the wrong carts after the first transfer. */
    if (level==SJ_MINE) return SJ_TAIL_LEADS_VERSION;
    if (level==SJ_RUNAWAY) return SJ_TRANSFER_VERSION;
    return level==SJ_HEADROOM ? SJ_MINE_EXTRA_VERSION : SJ_MINE_VERSION;
}

static void write_mine(duo_wire_t *w, const session_t *s)
{
    const sj_game_t *g=&s->game;
    const sj_mine_t *m=&g->mine;
    w->version=mine_version(g->level);
    w->mine.section=m->section;
    w->mine.rotating=m->rotating;
    w->mine.depart=m->depart;
    if (g->level==SJ_HEADROOM) {
        w->mine.rotating=m->swing;
        w->mine.reserved=m->tilted;
    } else if (g->level==SJ_RUNAWAY) {
        /* v11 stores the first station's choices in the unused base mask.
         * The departure latch is free while stopped at a transfer station. */
        w->bases=m->flips;
        if (sj_mine_transfer(g)) w->mine.depart=m->linked;
        w->mine.rotating=m->hung|(m->used?HOOK_USED:0)|(m->resuming?HOOK_RETURN:0)|
                         (m->rotating?HOOK_HOIST:0);
        w->mine.reserved=m->hold;
    }
    put_le(w->camera,2,m->step);
    w->mine.beam=m->beam;
    w->mine.rock=m->rock;
    w->mine.roof=m->roof;
    w->mine.blame=m->blame;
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
    bool hoist=m->section>1 && m->step && m->step<SJ_HOIST && !g->retry;
    if (g->level==SJ_RUNAWAY) {
        if (flags&HOOK_HOIST) {
            m->rotating=true;
            return flags==HOOK_HOIST && !value && hoist;
        }
        m->hung=flags&HUNG_MASK;
        m->used=(flags&HOOK_USED)!=0;
        m->resuming=(flags&HOOK_RETURN)!=0;
        m->hold=value;
        if (flags || value) {
            if (m->section!=SJ_MINE_SECTIONS || !m->used) return false;
            /* No one can have spent a hook before the first broken rail. */
            unsigned ramp=0;
            unsigned first=sj_mine_approach(g,m->section);
            unsigned interval=sj_mine_interval(g,m->section);
            while (first+ramp*interval<=m->step &&
                   sj_mine_tile(g,m->section,ramp)!=SJ_MINE_RAMP) ++ramp;
            if (first+ramp*interval>m->step) return false;
        }
        if ((flags & ~(HOOK_USED|HOOK_RETURN|HUNG_MASK)) || m->hung>g->count) return false;
        if (!m->hung) return !value && !m->resuming;
        int due,beat=sj_mine_beat(g,&due);
        int index=beat-1-(int)sj_mine_position(g,m->hung-1);
        return !g->retry && !g->won && value && value<=(m->resuming?SJ_RELAUNCH:SJ_HOOK_TIME) &&
               !due && index>=0 && sj_mine_tile(g,m->section,index)==SJ_MINE_RAMP;
    }
    m->rotating=flags!=0;
    return !value && (!flags || (flags==1 && g->level==SJ_MINE && hoist));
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
    unsigned hits=m->beam|m->rock|m->roof;
    m->section=w->mine.section;
    sj_mine_route_t route=sj_mine_route(g,m->section);
    unsigned end=route.end;
    bool intro=g->level==SJ_FIRST_RIDE;
    if (!end || m->step>end) return false;
    bool station=sj_mine_transfer(g);
    if (g->level==SJ_RUNAWAY) {
        m->flips=w->bases;
        g->bases=0;
        if (station) m->linked=w->mine.depart;
        else m->depart=w->mine.depart;
        if ((station && g->retry) || !sj_mine_links_valid(g)) return false;
    } else {
        if (w->bases) return false;
        m->depart=w->mine.depart;
    }
    if ((w->flags&24) ||
        (intro && (m->beam || m->roof || m->blame)) ||
        m->depart>all || (m->depart && m->step) ||
        w->seats.mine.roster!=((g->count<<4)|g->active) ||
        route.offset+m->step!=g->elapsed ||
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
            (station && (a->air || p->vy)) ||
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
    if (g->level==SJ_RELAY && !valid_relay(g)) return -1;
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
    else if (g->level<=SJ_MILL) write_meadow(&w,g);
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
    } else if (!read_meadow(g,&w)) return false;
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
    g->tick = read_le(w.tick, 4);
    g->elapsed = read_le(w.elapsed, 4);
    g->bases = w.bases;
    if (g->level==SJ_RELAY && !valid_relay(g)) return false;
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
            p->landing > 8 || p->takeoff > 2 || p->splash > 38 ||
            (g->level==SJ_MAIL_LINE && p->recoil>SJ_RECOIL+1) ||
            (launched && p->contact!=SJ_AIR)) return false;
    }
    if (g->mail.returning) {
        const sj_parcel_t *box=&g->mail.parcel;
        unsigned base=sj_parcel_base(g,box->leg);
        int bar=sj_parcel_bar(g,box->leg);
        const sj_player_t *p=&g->players[sj_parcel_top(g,box->leg)];
        /* Validate against the decoded clock and contacts, never the previous frame. */
        if (box->mode==SJ_BOX_SETTLE) {
            if (g->players[base].contact!=SJ_GROUND || p->contact!=SJ_SHOULDER ||
                p->support!=(int)base || box->x>=bar || p->x>=bar*SJ_SUB ||
                g->players[base].x>=bar*SJ_SUB) return false;
        } else if (box->mode==SJ_BOX_HOOK || box->mode==SJ_BOX_BOARD ||
                   (box->mode==SJ_BOX_AIR && !box->gate)) {
            sj_hook_t h=sj_parcel_hook(g);
            if (!h.active || g->players[base].contact!=SJ_GROUND ||
                p->contact!=SJ_AIR || p->x/SJ_SUB!=box->x) return false;
            if (box->mode==SJ_BOX_BOARD && box->x<=bar) return false;
            if (box->mode==SJ_BOX_AIR && (box->x>=bar || !box->swing || p->vx*box->swing<0)) return false;
            if (box->mode==SJ_BOX_HOOK && (p->x!=h.x*SJ_SUB || p->y!=SJ_HOOK_FEET*SJ_SUB ||
                                          p->vx || p->vy)) return false;
        }
    }
    return valid_supports(g);
}

int sj_duo_load_v1(const uint8_t *data, size_t size)
{
    session_t next = {0};
    if (!duo_session || !duo_decode(&next, data, size)) return -1;
    next.local_view = duo_session->local_view;
    next.walkthrough = duo_session->walkthrough;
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
    if (sj_balance_fork(a)!=sj_balance_fork(b) ||
        (sj_balance_fork(b) && (a->charge<b->charge || (a->charge && !b->charge))))
        return false;
    if (a->level != b->level || a->meadow.stage != b->meadow.stage ||
        a->meadow.team != b->meadow.team || a->meadow.phase != b->meadow.phase ||
        (b->level==SJ_MILL && b->meadow.stage==2 &&
            (a->meadow.carrier!=b->meadow.carrier ||
             sj_mill_wind(a->meadow.timer)!=sj_mill_wind(b->meadow.timer))) ||
        a->meadow.rig != b->meadow.rig || a->meadow.hook != b->meadow.hook ||
        (a->level==SJ_RELAY && (sj_relay_choice(a)!=sj_relay_choice(b) ||
            a->bases!=b->bases || (a->meadow.stage==1 && !!a->meadow.timer!=!!b->meadow.timer))) ||
        a->mine.section != b->mine.section ||
        a->mine.rotating != b->mine.rotating ||
        a->mine.linked != b->mine.linked || a->mine.flips != b->mine.flips ||
        (b->level==SJ_RUNAWAY && sj_mine_transfer(a)!=sj_mine_transfer(b)) ||
        a->mine.hung != b->mine.hung || a->mine.resuming != b->mine.resuming ||
        a->mine.swing != b->mine.swing || a->mine.tilted != b->mine.tilted ||
        a->mail.returning != b->mail.returning ||
        a->mail.launched != b->mail.launched || a->mail.high != b->mail.high ||
        a->mail.swap != b->mail.swap ||
        a->mail.round != b->mail.round || a->mail.rescuer != b->mail.rescuer ||
        !!a->mail.bounce != !!b->mail.bounce || a->mail.bounce < b->mail.bounce ||
        a->mail.seals != b->mail.seals || a->mail.parcel.mode != b->mail.parcel.mode ||
        a->mail.parcel.leg != b->mail.parcel.leg || a->mail.parcel.gate != b->mail.parcel.gate ||
        a->mail.parcel.swing != b->mail.parcel.swing ||
        a->mail.parcel.gear != b->mail.parcel.gear ||
        a->mail.parcel.clock > b->mail.parcel.clock ||
        (a->mail.parcel.run==SJ_CATCH_RUN)!=(b->mail.parcel.run==SJ_CATCH_RUN) ||
        a->tick >= b->tick || b->tick - a->tick > 8 ||
        a->won || b->won || a->paused || b->paused || a->retry || b->retry ||
        a->falling || b->falling || a->bridge != b->bridge || a->deck != b->deck ||
        a->plate != b->plate || a->far != b->far || a->ready != b->ready ||
        a->crew != b->crew || a->upper != b->upper || a->lift != b->lift ||
        a->crossed != b->crossed || a->bells != b->bells) return false;
    int dt = (int)(b->tick - a->tick);
    /* Sampling an old position with a new beat number can briefly show
     * the previous rider's card just as their neighbour needs to call. */
    if (b->level==SJ_MINE || b->level==SJ_RUNAWAY) {
        int before, now;
        if (sj_mine_beat(a,&before)!=sj_mine_beat(b,&now) ||
            (before>sj_mine_cue(a))!=(now>sj_mine_cue(b))) return false;
    }
    if (b->mail.parcel.clock-a->mail.parcel.clock>dt) return false;
    if (b->level==SJ_MAIL_LINE && b->count>=3) {
        for (unsigned i=0; i<2; ++i) {
            if (a->mail.pos[i]!=b->mail.pos[i] ||
                !!a->mail.flight[i]!=!!b->mail.flight[i] ||
                b->mail.flight[i]>a->mail.flight[i]) return false;
        }
    }
    if (b->mail.returning && sj_parcel_hook(a).dir!=sj_parcel_hook(b).dir) return false;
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
        /* Move the skiff or lift together with its riders. */
        if (view.meadow.stage)
            view.meadow.travel=blend_coord(a->meadow.travel,view.meadow.travel,alpha);
        /* Move the rings, tilted deck and drifting envelope with their riders. */
        if ((view.level==SJ_RELAY || view.level==SJ_MILL) && view.meadow.stage==2)
            view.meadow.timer=blend_coord(a->meadow.timer,view.meadow.timer,alpha);
        if (view.mail.bounce)
            view.mail.bounce=(uint8_t)blend_coord(a->mail.bounce,view.mail.bounce,alpha);
        if (view.level==SJ_MAIL_LINE && view.count>=3) {
            for (unsigned i=0; i<2; ++i)
                view.mail.flight[i]=(uint8_t)blend_coord(a->mail.flight[i],view.mail.flight[i],alpha);
        }
        if (sj_is_mine(view.level)) {
            view.mine.step=(uint16_t)blend_coord(a->mine.step,view.mine.step,alpha);
            view.elapsed=sj_mine_route(&view,view.mine.section).offset+view.mine.step;
        }
        for (unsigned i = 0; i < view.count; ++i) {
            sj_player_t *p = &view.players[i];
            p->x = blend_coord(a->players[i].x, p->x, alpha);
            p->y = blend_coord(a->players[i].y, p->y, alpha);
        }
        if (view.mail.returning) {
            /* Resolve the hook, load and hat at the same instant on the rail. */
            view.tick=a->tick+(uint32_t)blend_coord(0,(int)(view.tick-a->tick),alpha);
            sj_parcel_t *box=&view.mail.parcel;
            box->clock=(uint8_t)blend_coord(a->mail.parcel.clock,box->clock,alpha);
            sj_player_t *p=&view.players[sj_parcel_top(&view,box->leg)];
            if (box->mode==SJ_BOX_HOOK) p->x=sj_parcel_hook(&view).x*SJ_SUB;
            if (box->mode==SJ_BOX_CARRY || box->mode==SJ_BOX_AIR ||
                box->mode==SJ_BOX_HOOK || box->mode==SJ_BOX_BOARD)
                box->x=(uint16_t)(p->x/SJ_SUB);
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
    sj_paint(&view, local_focus(duo_session), out, SJ_SIZE, duo_session->walkthrough,
             duo_session->local_view!=0);
    return 0;
}
