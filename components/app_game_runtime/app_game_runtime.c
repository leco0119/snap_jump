// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include "include/app_game_runtime.h"
#include "../app_game/include/app_game.h"
#include "private/game_config.h"
#include "private/view.h"
#include "raylib_lite_raylib.h"

typedef struct {
    sj_game_t game;
    unsigned primary, seats[SJ_MAX];
    unsigned cleared[SJ_MAX+1];
} session_t;

static void clear_keys(session_t *s)
{
    s->primary = 0;
    for (unsigned i = 0; i < SJ_MAX; ++i) s->seats[i] = 0;
}

static void start(session_t *s, unsigned n, unsigned level)
{
    clear_keys(s);
    sj_start(&s->game,n,level);
}

static void reset(session_t *s, unsigned n)
{
    start(s,n,s->game.level);
}

static int initialize(void *value, const char *asset_root)
{
    (void)asset_root;
    start(value, SJ_MIN, SJ_MEADOW);
    InitWindow(SJ_SIZE, SJ_SIZE, GAME_NAME);
    SetTargetFPS(SJ_HZ);
    return 0;
}

static void shutdown(void *value)
{
    (void)value;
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
        if (g->retry && code!=ACTION_RESET && (code<ACTION_COUNT+SJ_MIN || code>ACTION_COUNT+SJ_MAX)
            && (code<=ACTION_LEVEL || code>=ACTION_NEXT)) return;
        if (code == ACTION_RESET) reset(s,g->count);
        else if (code == ACTION_PAUSE) pause_game(s,!g->paused);
        else if (code>ACTION_LEVEL && code<ACTION_NEXT)
            start(s,g->count,(unsigned)(code-ACTION_LEVEL));
        else if (code==ACTION_NEXT && g->won) start(s,g->count,g->level%SJ_MILL+1);
        else if (code >= ACTION_COUNT+SJ_MIN && code <= ACTION_COUNT+SJ_MAX)
            reset(s,(unsigned)(code-ACTION_COUNT));
#if defined(RAYLIB_LITE_HOST_SIMULATION)
        /* The Host discards session storage on a native hot reload. A
         * launcher can restore the previous four display marks before
         * ticking a fresh room. Never advance or win a room this way. */
        else if (code>=ACTION_SESSION_MARKS && code<ACTION_SESSION_MARKS+16 && !g->tick)
            s->cleared[g->count]|=(unsigned)(code-ACTION_SESSION_MARKS);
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

static void update(void *value)
{
    session_t *s=value;
    sj_update(&s->game);
    if (s->game.retry) clear_keys(s);
    if (s->game.won) s->cleared[s->game.count]|=1u<<(s->game.level-1);
}

static int render(void *value)
{
    BeginDrawing();
    int width = 0, height = 0;
    size_t stride = 0;
    uint16_t *pixels = raylib_lite_raylib_frame_available() ?
                       raylib_lite_raylib_get_framebuffer(&width,&height,&stride) : NULL;
    int ok = pixels && width >= SJ_SIZE && height >= SJ_SIZE && stride >= SJ_SIZE;
    if (ok) sj_paint(&((session_t *)value)->game,pixels,stride);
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
