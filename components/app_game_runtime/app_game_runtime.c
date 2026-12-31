// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include "include/app_game_runtime.h"
#include "../app_game/include/app_game.h"
#include "../app_game/include/factory.h"
#include "../app_game/include/switch.h"
#include "../app_game/include/works.h"
#include "private/game_config.h"
#include "private/view.h"
#include "raylib_lite_raylib.h"

typedef struct {
    sj_game_t game;
    unsigned primary, seats[SJ_MAX];
    unsigned cleared[SJ_MAX+1];
    bool mine_practice; /* Local simulator input aid. Never part of a multiplayer session. */
    bool factory_practice;
    bool slow_practice;
    uint8_t practice_frame;
#if defined(RAYLIB_LITE_HOST_SIMULATION)
    unsigned local_view; /* One-based. Zero follows the keyboard selection. */
#endif
} session_t;

#if defined(RAYLIB_LITE_HOST_SIMULATION)
/* Like the Host video backend, each loaded simulator DLL owns one live session.
 * Only that session's simulation thread calls the snapshot entry points. */
static session_t *duo_session;

static unsigned local_focus(const session_t *s)
{
    return s->local_view && s->local_view <= s->game.count ? s->local_view - 1 : s->game.active;
}

#include "private/duo_codec.inc"
#endif

static void clear_keys(session_t *s)
{
    s->primary = 0;
    for (unsigned i = 0; i < SJ_MAX; ++i) s->seats[i] = 0;
}

static void start(session_t *s, unsigned n, unsigned level)
{
    clear_keys(s);
    if (!sj_is_mine(level)) s->mine_practice=false;
    if (level<SJ_FACTORY) s->factory_practice=false;
    if (!s->mine_practice) s->slow_practice=false;
    s->practice_frame=0;
    sj_start(&s->game,n,level);
}

static void reset(session_t *s, unsigned n)
{
    start(s,n,s->game.level);
}

static int initialize(void *value, const char *asset_root)
{
    (void)asset_root;
#if defined(RAYLIB_LITE_HOST_SIMULATION)
    if (duo_session) return -1;
    duo_session = value;
#endif
    start(value, SJ_MIN, SJ_MEADOW);
    InitWindow(SJ_SIZE, SJ_SIZE, GAME_NAME);
    SetTargetFPS(SJ_HZ);
    return 0;
}

static void shutdown(void *value)
{
#if defined(RAYLIB_LITE_HOST_SIMULATION)
    if (duo_session == value) duo_session = NULL;
#else
    (void)value;
#endif
}

static void sync_keys(session_t *s, unsigned seat)
{
    sj_keys(&s->game,seat,s->seats[seat] | (seat==s->game.active?s->primary:0));
}

static void pause_game(session_t *s, bool paused)
{
    clear_keys(s);
    sj_pause(&s->game,paused);
}

static void input(void *value, const raylib_lite_game_input_v1_t *event)
{
    session_t *s = value;
    sj_game_t *g = &s->game;
    if (!event) return;
    int code = event->code;
    if (g->retry && code >= 0 && code < 3 && event->type == RAYLIB_LITE_GAME_INPUT_ACTION) return;
    if (event->type == RAYLIB_LITE_GAME_INPUT_CONTROL) {
        switch (code) {
        case RAYLIB_LITE_GAME_CONTROL_PAUSE: pause_game(s,true); break;
        case RAYLIB_LITE_GAME_CONTROL_RESUME: pause_game(s,false); break;
        case RAYLIB_LITE_GAME_CONTROL_RESET: reset(s,g->count); break;
        default: break;
        }
        return;
    }
    if (event->type != RAYLIB_LITE_GAME_INPUT_ACTION) return;
    if (code >= 0 && code < 3) {
        unsigned bit = 1U << code;
        s->primary = event->pressed ? s->primary | bit : s->primary & ~bit;
        sync_keys(s,g->active);
    } else if (event->pressed) {
        bool mail_level = code>=ACTION_MAIL_FIRST && code<=ACTION_MAIL_LAST;
        bool mine_level = code>=ACTION_FIRST_RIDE && code<=ACTION_RUNAWAY;
        bool factory_level = code>=ACTION_FACTORY && code<=ACTION_FREIGHT_PRACTICE;
        bool practice = code==ACTION_MINE_PRACTICE || code==ACTION_FIRST_PRACTICE ||
                        code==ACTION_HEAD_PRACTICE || code==ACTION_RUN_PRACTICE;
        if (g->retry && code!=ACTION_RESET && (code<ACTION_COUNT+SJ_MIN || code>ACTION_COUNT+SJ_MAX)
            && (code<=ACTION_LEVEL || code>=ACTION_NEXT) && !mail_level && !mine_level &&
            !practice && !factory_level) return;
        if (code == ACTION_RESET) reset(s,g->count);
        else if (code == ACTION_PAUSE) pause_game(s,!g->paused);
        else if (code>ACTION_LEVEL && code<ACTION_NEXT)
            start(s,g->count,(unsigned)(code-ACTION_LEVEL));
        else if (mail_level) start(s,g->count,SJ_FIRST_MAIL+(unsigned)(code-ACTION_MAIL_FIRST));
        else if (mine_level) {
            s->mine_practice=false;
            start(s,g->count,SJ_FIRST_RIDE+code-ACTION_FIRST_RIDE);
        }
        else if (code==ACTION_NEXT && g->won)
            start(s,g->count,g->level==SJ_RUNAWAY || g->level==SJ_FREIGHT ? SJ_MEADOW:g->level+1);
        else if (code>=ACTION_CANCEL && code<ACTION_CANCEL+(int)g->count) {
            unsigned seat=(unsigned)(code-ACTION_CANCEL);
            s->seats[seat]=0;
            if (seat==g->active) s->primary=0;
            if (sj_is_mail(g->level)) sj_mail_cancel(g,seat);
            else if (g->level>=SJ_FACTORY) g->players[seat].keys=g->players[seat].queued=0;
            else if (sj_is_mine(g->level)) {
                g->mine.depart&=~(1u<<seat);
                g->players[seat].keys=g->players[seat].queued=0;
                g->mine.lean[seat]=g->mine.press[seat]=0;
            }
            else sync_keys(s,seat);
        }
        else if (code >= ACTION_COUNT+SJ_MIN && code <= ACTION_COUNT+SJ_MAX)
            reset(s,(unsigned)(code-ACTION_COUNT));
#if defined(RAYLIB_LITE_HOST_SIMULATION)
        else if (factory_level && !s->local_view) {
            unsigned slot=(unsigned)(code-ACTION_FACTORY);
            s->factory_practice=(slot&1)!=0;
            start(s,g->count,SJ_FACTORY+slot/2);
        }
        else if (code==ACTION_MINE_SPEED && s->mine_practice && !s->local_view) {
            s->slow_practice=!s->slow_practice;
            s->practice_frame=0;
        }
        else if (practice && !s->local_view) {
            s->mine_practice=true;
            start(s,g->count,code==ACTION_FIRST_PRACTICE ? SJ_FIRST_RIDE :
                  code==ACTION_HEAD_PRACTICE ? SJ_HEADROOM : code==ACTION_RUN_PRACTICE ? SJ_RUNAWAY : SJ_MINE);
        }
        /* The Host discards session storage on a native hot reload. A
         * launcher can restore each chapter's four display marks before
         * ticking a fresh room. Never advance or win a room this way. */
        else if (code>=ACTION_SESSION_MARKS && code<ACTION_SESSION_MARKS+16 && !g->tick)
            s->cleared[g->count]|=(unsigned)(code-ACTION_SESSION_MARKS);
        else if (code>=ACTION_POST_MARKS && code<ACTION_POST_MARKS+16 && !g->tick)
            s->cleared[g->count]|=(unsigned)(code-ACTION_POST_MARKS)<<4;
        else if (code==ACTION_MINE_MARK && !g->tick)
            s->cleared[g->count]|=1u<<(SJ_MINE-1);
        else if (code==ACTION_FIRST_MARK && !g->tick)
            s->cleared[g->count]|=1u<<(SJ_FIRST_RIDE-1);
        else if (code==ACTION_HEAD_MARK && !g->tick)
            s->cleared[g->count]|=1u<<(SJ_HEADROOM-1);
        else if (code==ACTION_RUN_MARK && !g->tick)
            s->cleared[g->count]|=1u<<(SJ_RUNAWAY-1);
        else if (code>=ACTION_LOCAL_VIEW && code<ACTION_LOCAL_VIEW+(int)g->count)
            s->local_view=(unsigned)(code-ACTION_LOCAL_VIEW)+1;
#endif
        else if (code >= ACTION_SEAT && code < ACTION_SEAT+(int)g->count) {
            unsigned prev = g->active;
            g->active = (unsigned)(code-ACTION_SEAT);
            sync_keys(s,prev);
            sync_keys(s,g->active);
        } else if (code >= ACTION_KEYS && code < ACTION_KEYS+(int)g->count*ACTION_STRIDE) {
            unsigned seat = (unsigned)(code-ACTION_KEYS)/ACTION_STRIDE;
            s->seats[seat] = (unsigned)(code-ACTION_KEYS)%ACTION_STRIDE;
            sync_keys(s,seat);
        }
    }
}

#if defined(RAYLIB_LITE_HOST_SIMULATION)
#include "private/factory_practice.inc"

/* Supply ordinary input to the other carts only, one tick before simulation.
 * The player must start/restart the train and perform every one of their moves. */
static void practice_inputs(sj_game_t *g)
{
    if (!g->mine.step || g->retry || g->paused || g->won || g->mine.rotating) return;
    int due, beat=sj_mine_beat(g,&due);
    --due;
    for (unsigned i=0; i<g->count; ++i) {
        if (i==g->active) continue;
        int action=sj_mine_action(g,i,beat);
        unsigned keys=0;
        if (g->mine.hung && !g->mine.resuming) {
            /* Let the human do the rescue if sitting beside the victim.
             * The victim has to release first, like a physical controller. */
            if (i+1==g->mine.hung) {
                if (sj_mine_helpers(g,i) && !(g->players[i].keys&SJ_JUMP)) keys=SJ_JUMP;
            } else if (!sj_mine_action(g,g->active,beat) || g->active+1==g->mine.hung)
                keys=(unsigned)action;
        } else if (action>=3) {
            if (due==SJ_RISE_TICKS/2) keys=SJ_JUMP;
        } else if (due<=sj_mine_cue(g) && due>=-SJ_DUCK_RADIUS) {
            keys=(unsigned)action;
        }
        sj_keys(g,i,keys);
    }
}
#endif

/* Stop with the front wheel on the stripe and the obstacle still visible.
 * An early tap already in the jump buffer needs no second tap. */
static bool waiting_for_jump(const session_t *s)
{
    enum { FIRST_STOP=38 };
    const sj_game_t *g=&s->game;
    if (!s->mine_practice || (g->level!=SJ_FIRST_RIDE && g->level!=SJ_HEADROOM) || g->paused || g->retry ||
        g->won || g->players[g->active].queued || g->mine.air[g->active]) return false;
    int due, beat=sj_mine_beat(g,&due);
    return due==FIRST_STOP && sj_mine_action(g,g->active,beat)>=3;
}

static void update(void *value)
{
    session_t *s=value;
    unsigned previous=s->game.mine.section;
    bool held=s->game.mine.hung!=0;
#if defined(RAYLIB_LITE_HOST_SIMULATION)
    if (waiting_for_jump(s)) return;
    /* Advance three full simulation steps per four host frames. Input edges
     * stay queued through a skipped frame. Multiplayer never enters this path. */
    if (s->mine_practice && s->slow_practice && !s->game.paused && !s->game.won &&
        ++s->practice_frame==4) {
        s->practice_frame=0;
        return;
    }
    if (s->mine_practice) practice_inputs(&s->game);
    if (s->factory_practice) factory_inputs(&s->game);
#endif
    sj_update(&s->game);
    /* The rescue consumes jump taps. Keep physical directions held across
     * the three green lights so a rescuer can duck without a second press. */
    if (s->game.retry || previous!=s->game.mine.section || (!held && s->game.mine.hung)) clear_keys(s);
    if (s->game.won && !s->mine_practice && !s->factory_practice)
        s->cleared[s->game.count]|=1u<<(s->game.level-1);
}

static int render(void *value)
{
    BeginDrawing();
    int width = 0, height = 0;
    size_t stride = 0;
    uint16_t *pixels = raylib_lite_raylib_frame_available() ?
                       raylib_lite_raylib_get_framebuffer(&width,&height,&stride) : NULL;
    int ok = pixels && width >= SJ_SIZE && height >= SJ_SIZE && stride >= SJ_SIZE;
    session_t *s = value;
#if defined(RAYLIB_LITE_HOST_SIMULATION)
    /* Local arrows must not select an input seat or change the shared world hash. */
    unsigned focus = local_focus(s);
#else
    unsigned focus = s->game.active;
#endif
    if (ok) sj_paint(&s->game,focus,pixels,stride);
    EndDrawing();
    return ok?0:-1;
}

static uint32_t state_hash(const void *value)
{
    return sj_hash(&((const session_t *)value)->game);
}

static int state_json(const void *value, char *out, size_t cap)
{
    const sj_game_t *g = &((const session_t *)value)->game;
    if (!out || !cap) return -1;
    int len = snprintf(out,cap,
        "{\"phase\":\"%s\",\"count\":%u,\"active\":%u,\"tick\":%lu,\"elapsed\":%lu,"
        "\"level\":%u,\"cleared\":%u,\"far\":%u,\"bridge\":%u,\"deck\":%u,"
        "\"falling\":%u,\"retry\":%u,"
        "\"bells\":%u,\"crossed\":%u,\"wet\":%u,\"upper\":%u,\"crew\":%u,\"exit\":%d,"
        "\"camera\":%d,\"plate\":%u,\"bases\":%u,\"ready\":%u,\"charge\":%u,"
        "\"lift\":%u,\"unlocked\":%s,\"state_hash\":\"%08lx\",\"players\":[",
        g->won?"won":g->retry?"retry":g->paused?"paused":"playing",g->count,g->active,(unsigned long)g->tick,
        (unsigned long)g->elapsed,g->level,((const session_t *)value)->cleared[g->count],
        g->far,g->bridge,g->deck,g->falling,g->retry,g->bells,g->crossed,g->wet,g->upper,g->crew,g->exit,
        g->camera,g->plate,g->bases,g->ready,g->charge,g->lift,
        g->lift==SJ_LIFT?"true":"false",(unsigned long)sj_hash(g));
    if (len<0 || (size_t)len>=cap) return -1;
    for (unsigned i=0; i<g->count; i++) {
        const sj_player_t *p=&g->players[i];
        int n=snprintf(out+len,cap-(size_t)len,
            "%s{\"x\":%d,\"y\":%d,\"floor\":%d,\"support\":%d,\"keys\":%u,\"vx\":%d,\"vy\":%d}",
            i?",":"",p->x/SJ_SUB,p->y/SJ_SUB,(int)p->contact,p->support,p->keys,p->vx,p->vy);
        if (n<0 || (size_t)n>=cap-(size_t)len) return -1;
        len+=n;
    }
    if (g->level>=SJ_SWITCH) {
        const sj_works_t *w=&g->works;
        /* Show the same jump window the helpers see. Never inject this
         * suggestion into the selected seat's input queue. */
        unsigned cue=sj_works_room(g)->keys(g,g->active);
        int edge=0;
        unsigned hold=0;
        if (g->level==SJ_SWITCH) {
            bool lower=(w->team&(1u<<g->active))!=0;
            edge=sw_end(lower)-sw_world(w,g->players[g->active].x/SJ_SUB);
            hold=sw_hold(w);
        }
        int n=snprintf(out+len,cap-(size_t)len,
            "],\"factory\":{\"practice\":%s,\"camera_y\":%d,\"stage\":%u,\"timer\":%u,"
            "\"team\":%u,\"held\":%u,\"done\":%u,\"misses\":%u,\"flags\":%u,"
            "\"x\":%d,\"y\":%d,\"travel\":%d,\"speed\":%d,\"direction\":%d,\"target\":%d,\"cue\":%u,"
            "\"edge\":%d,\"hold\":%u}}",
            ((const session_t *)value)->factory_practice?"true":"false",g->factory.camera_y,
            w->stage,w->timer,w->team,w->held,w->done,w->misses,w->flags,
            w->x,w->y,w->travel,w->speed,w->direction,w->target,cue,edge,hold);
        return n<0 || (size_t)n>=cap-(size_t)len ? -1 : len+n;
    }
    if (g->level==SJ_FACTORY) {
        const sj_factory_t *f=&g->factory;
        fg_force_t force=fg_forces(g);
        unsigned across=0;
#if defined(RAYLIB_LITE_HOST_SIMULATION)
        for (unsigned i=0;i<g->count;++i) if (factory_across(g,i)) across|=1u<<i;
#endif
        int n=snprintf(out+len,cap-(size_t)len,
            "],\"factory\":{\"practice\":%s,\"phase\":%u,\"camera_y\":%d,\"box\":%d,\"slot\":%d,"
            "\"drop\":%d,\"haul\":%d,\"rise\":%d,\"left\":%u,\"right\":%u,\"buttons\":%u,"
            "\"pads\":%u,\"car_x\":%d,\"car_y\":%d,\"steps\":%d,\"across\":%u,"
            "\"pushers\":%u,\"required\":%u,"
            "\"opposing\":%u,\"net\":%d,\"slip_ticks\":%u,\"speed_pct\":%d}}",
            ((const session_t *)value)->factory_practice?"true":"false",(unsigned)f->phase,
            f->camera_y,f->box_x,FG_SLOT,f->drop,f->haul,FG_RISE,f->left,f->right,f->buttons,
            fg_pads(g),fg_car_x(f),fg_car_y(f),FG_STEPS,across,
            force.pushers,fg_required(g),force.opposing,fg_net(force),
            f->slip_ticks,f->speed_pct);
        return n<0 || (size_t)n>=cap-(size_t)len ? -1 : len+n;
    }
    if (sj_is_mine(g->level)) {
        const sj_mine_t *m=&g->mine;
        int total=(int)(g->count+sj_mine_route(g,m->section).length-1);
        int due, beat=sj_mine_beat(g,&due);
        sj_mine_feedback_t f=sj_mine_feedback(g,beat,due);
        int n=snprintf(out+len,cap-(size_t)len,
            "],\"mine\":{\"section\":%u,\"step\":%u,\"beat\":%d,\"total\":%d,\"due\":%d,"
            "\"cue\":%d,\"last_jump\":%d,\"rotating\":%s,\"practice\":%s,\"intro\":%s,\"waiting\":%s,"
            "\"level\":%u,\"interval\":%d,\"lesson\":%s,\"tilted\":%u,\"swing\":%s,"
            "\"hung\":%u,\"hold\":%u,\"used\":%s,\"resuming\":%s,\"helpers\":%u,"
            "\"beam\":%u,\"rock\":%u,\"roof\":%u,\"blame\":%u,\"slow\":%s,"
            "\"boosted\":%u,\"failed\":%u,\"late\":%u,\"missed\":%u,"
            "\"early_jump\":%u,\"late_jump\":%u,\"release\":%u",
            m->section,m->step,beat,total,due,sj_mine_cue(g),SJ_LAST_JUMP,m->rotating?"true":"false",
            ((const session_t *)value)->mine_practice?"true":"false",
            g->level==SJ_FIRST_RIDE?"true":"false",waiting_for_jump(value)?"true":"false",
            g->level,sj_mine_interval(g,m->section),sj_mine_lesson_stop(g)?"true":"false",
            m->tilted,m->swing?"true":"false",m->hung,m->hold,m->used?"true":"false",
            m->resuming?"true":"false",m->hung?sj_mine_helpers(g,m->hung-1):0,
            m->beam,m->rock,m->roof,m->blame,((const session_t *)value)->slow_practice?"true":"false",
            f.boosted,f.failed,f.late,f.missed,f.early_jump,f.late_jump,f.release);
        if (n<0 || (size_t)n>=cap-(size_t)len) return -1;
        len+=n;
        uint8_t action[SJ_MAX]={0}, order[SJ_MAX]={0}, queued[SJ_MAX]={0}, next[SJ_MAX]={0};
        for (unsigned i=0; i<g->count; ++i) {
            order[i]=(uint8_t)sj_mine_seat(g,i);
            queued[i]=(uint8_t)g->players[i].queued;
            if (g->level==SJ_MINE && beat<total && !g->retry && !m->rotating && m->step)
                next[i]=(uint8_t)sj_mine_action(g,i,beat+1);
        }
        if (due>=-SJ_DUCK_RADIUS)
            for (unsigned i=0; i<g->count; ++i) action[i]=(uint8_t)sj_mine_action(g,i,beat);
        const uint8_t *rows[]={m->lean,m->press,m->air,m->source,m->wrong,action,order,queued,next};
        static const char *names[]={"lean","press","air","source","wrong","action","order","queued","next"};
        for (unsigned j=0; j<sizeof(rows)/sizeof(*rows); ++j) {
            n=snprintf(out+len,cap-(size_t)len,",\"%s\":[",names[j]);
            if (n<0 || (size_t)n>=cap-(size_t)len) return -1;
            len+=n;
            for (unsigned i=0; i<g->count; ++i) {
                n=snprintf(out+len,cap-(size_t)len,"%u%c",rows[j][i],i+1==g->count?']':',');
                if (n<0 || (size_t)n>=cap-(size_t)len) return -1;
                len+=n;
            }
        }
        if ((size_t)len+3>cap) return -1;
        out[len++]='}'; out[len++]='}'; out[len]=0;
        return len;
    }
    if (sj_is_mail(g->level)) {
        const sj_mail_t *m=&g->mail;
        int n=snprintf(out+len,cap-(size_t)len,
            "],\"mail\":{\"net\":[%u,%u,%u,%u,%u,%u],\"pos\":[%u,%u,%u],"
            "\"flight\":[%u,%u,%u],\"end\":[%u,%u,%u],\"armed\":%u,\"release\":%u,"
            "\"launched\":%u,\"seals\":%u,\"spring\":%u,\"swap\":%u,"
            "\"owners\":[%u,%u,%u,%u,%u,%u],"
            "\"start\":[%u,%u,%u],\"returning\":%s,\"net_ticks\":%u,\"flight_ticks\":%u,\"pad\":[",
            m->net[0],m->net[1],m->net[2],m->net[3],m->net[4],m->net[5],
            m->pos[0],m->pos[1],m->pos[2],m->flight[0],m->flight[1],m->flight[2],
            sj_mail_end(g,0),sj_mail_end(g,1),sj_mail_end(g,2),m->armed,m->release,
            m->launched,m->seals,sj_mail_spring(g),m->swap,
            sj_mail_owner(g,1),sj_mail_owner(g,2),sj_mail_owner(g,3),
            sj_mail_owner(g,4),sj_mail_owner(g,5),sj_mail_owner(g,6),
            sj_mail_start(g,0),sj_mail_start(g,1),sj_mail_start(g,2),m->returning?"true":"false",
            SJ_NET_TICKS,SJ_FLIGHT);
        if (n<0 || (size_t)n>=cap-(size_t)len) return -1;
        len+=n;
        for (unsigned i=0; i<g->count; ++i) {
            n=snprintf(out+len,cap-(size_t)len,"%s%d",i?",":"",sj_mail_pad(g,i));
            if (n<0 || (size_t)n>=cap-(size_t)len) return -1;
            len+=n;
        }
        if ((size_t)len+4>cap) return -1;
        out[len++]=']';
        if (g->level==SJ_MAIL) {
            n=snprintf(out+len,cap-(size_t)len,
                ",\"round\":%u,\"stops\":[%u,%u,%u],\"targets\":[",
                m->round,sj_mail_stop(g,0),sj_mail_stop(g,1),sj_mail_stop(g,2));
            if (n<0 || (size_t)n>=cap-(size_t)len) return -1;
            len+=n;
            for (unsigned i=0; i<g->count; ++i) {
                n=snprintf(out+len,cap-(size_t)len,"%s%u",i?",":"",sj_mail_target(g,i));
                if (n<0 || (size_t)n>=cap-(size_t)len) return -1;
                len+=n;
            }
            if ((size_t)len+4>cap) return -1;
            out[len++]=']';
        }
        if (m->returning) {
            const sj_parcel_t *b=&m->parcel;
            unsigned legs=sj_parcel_legs(g), j=b->leg+1;
            n=snprintf(out+len,cap-(size_t)len,
                ",\"box\":{\"x\":%u,\"leg\":%u,\"legs\":%u,\"mode\":%u,\"gate\":%u,\"drops\":%u,"
                "\"base\":%u,\"top\":%u,\"bar\":%d,\"next_base\":%d,\"next_top\":%d}",
                b->x,b->leg,legs,b->mode,b->gate,b->drops,sj_parcel_base(g,b->leg),
                sj_parcel_top(g,b->leg),sj_parcel_bar(g,b->leg),
                j<legs?(int)sj_parcel_base(g,j):-1,j<legs?(int)sj_parcel_top(g,j):-1);
            if (n<0 || (size_t)n+3>cap-(size_t)len) return -1;
            len+=n;
        }
        out[len++]='}'; out[len++]='}'; out[len]=0;
        return len;
    }
    if ((size_t)len+3>cap) return -1;
    out[len++]=']'; out[len++]='}'; out[len]=0;
    return len;
}

static const raylib_lite_game_module_v1_t module = {
    .descriptor = {
        RAYLIB_LITE_GAME_MODULE_ABI_V1, GAME_NAME, GAME_NAME, SJ_SIZE, SJ_SIZE, SJ_HZ, 2
    },
    .state_size = sizeof(session_t),
    .initialize = initialize, .shutdown = shutdown, .input = input,
    .update = update, .render = render,
    .state_hash = state_hash, .state_json = state_json,
};

const raylib_lite_game_module_v1_t *app_game_runtime_module(void)
{
    return &module;
}
