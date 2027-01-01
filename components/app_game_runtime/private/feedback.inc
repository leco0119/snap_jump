// SPDX-License-Identifier: Apache-2.0
/* The browser owns Host sound. On Board the module owns four handles, and the
 * engine retains the read-only clip bytes in its process-lifetime registry. */
enum { SJ_FX_TAP, SJ_FX_JUMP, SJ_FX_RETRY, SJ_FX_WIN, SJ_FX_COUNT };

#if defined(RAYLIB_LITE_HOST_SIMULATION)
typedef struct { bool muted; } sj_feedback_t;
static inline void sj_feedback_init(sj_feedback_t *f) { f->muted=false; }
static inline void sj_feedback_mute(sj_feedback_t *f,bool muted) { f->muted=muted; }
static inline void sj_feedback_play(sj_feedback_t *f,unsigned cue) { (void)f; (void)cue; }
static inline void sj_feedback_close(sj_feedback_t *f) { (void)f; }
#else
#include "raylib_lite_assets.h"
#include "raylib_lite_game_audio.h"
#include "feedback_data.inc"

typedef struct {
    Sound clips[SJ_FX_COUNT];
    bool ready, muted;
} sj_feedback_t;

static void sj_feedback_close(sj_feedback_t *f)
{
    if (!f->ready) return;
    for (unsigned i=0;i<SJ_FX_COUNT;++i) {
        if (!f->clips[i].frameCount) continue;
        raylib_lite_game_audio_stop_sound(f->clips[i]);
        raylib_lite_game_audio_unload_sound(f->clips[i]);
        f->clips[i]=(Sound){0};
    }
    raylib_lite_game_audio_close();
    f->ready=false;
}

static bool sj_feedback_register(const char *name,const uint8_t *data,size_t size)
{
    raylib_lite_result_t result=raylib_lite_asset_register_memory(name,data,size);
    if (result==RAYLIB_LITE_OK) return true;
    /* A second initialization may reuse our bank, never a conflicting ID. */
    raylib_lite_asset_view_t view;
    if (result!=RAYLIB_LITE_INVALID_STATE ||
        raylib_lite_asset_open(name,&view)!=RAYLIB_LITE_OK) return false;
    bool same=view.data==data && view.size==size;
    raylib_lite_asset_release(&view);
    return same;
}

static void sj_feedback_init(sj_feedback_t *f)
{
    static const struct { const char *name; const uint8_t *data; size_t bytes; } bank[]={
        [SJ_FX_TAP]={"sj_tap.sound",sj_fx_tap,sizeof sj_fx_tap},
        [SJ_FX_JUMP]={"sj_jump.sound",sj_fx_jump,sizeof sj_fx_jump},
        [SJ_FX_RETRY]={"sj_retry.sound",sj_fx_retry,sizeof sj_fx_retry},
        [SJ_FX_WIN]={"sj_win.sound",sj_fx_win,sizeof sj_fx_win},
    };
    if (f->ready) return;
    raylib_lite_game_audio_init();
    if (!raylib_lite_game_audio_ready()) {
        raylib_lite_game_audio_close();
        return;
    }
    f->ready=true;
    for (unsigned i=0;i<SJ_FX_COUNT;++i) {
        if (sj_feedback_register(bank[i].name,bank[i].data,bank[i].bytes))
            f->clips[i]=raylib_lite_game_audio_load_sound(bank[i].name);
        if (!f->clips[i].frameCount) {
            sj_feedback_close(f);
            return;
        }
    }
}

static void sj_feedback_mute(sj_feedback_t *f,bool muted)
{
    f->muted=muted;
    if (f->ready && muted)
        for (unsigned i=0;i<SJ_FX_COUNT;++i) raylib_lite_game_audio_stop_sound(f->clips[i]);
}

static void sj_feedback_play(sj_feedback_t *f,unsigned cue)
{
    if (!f->ready || f->muted || cue>=SJ_FX_COUNT) return;
    if (!raylib_lite_game_audio_is_sound_playing(f->clips[cue]))
        raylib_lite_game_audio_play_sound(f->clips[cue]);
}
#endif
