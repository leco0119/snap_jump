// SPDX-License-Identifier: Apache-2.0
/* Use the real native asset store, Sound facade, decoder and mixer. Only the
 * platform worker and the unused optional flash partition are test doubles. */
#include <assert.h>
#include <stdio.h>
#include "platform_esp_audio.h"
#include "raylib_lite_assets_backend.h"
#include "../../components/app_game_runtime/private/feedback.inc"

struct platform_esp_audio_service { bool ready; };
static platform_esp_audio_service_t worker;
static platform_esp_audio_pull_fn pull;
static void *ctx;
static bool fail_codec;

raylib_lite_result_t platform_esp_audio_service_create(platform_esp_audio_service_t **out)
{ *out=&worker; return RAYLIB_LITE_OK; }
raylib_lite_result_t platform_esp_audio_service_start(platform_esp_audio_service_t *s,
                                                      platform_esp_audio_pull_fn fn,void *user)
{
    if (fail_codec) return RAYLIB_LITE_NOT_READY;
    s->ready=true;
    pull=fn;
    ctx=user;
    return RAYLIB_LITE_OK;
}
bool platform_esp_audio_service_ready(platform_esp_audio_service_t *s)
{ return s && s->ready; }
raylib_lite_result_t platform_esp_audio_service_stop(platform_esp_audio_service_t *s,uint32_t ms)
{ (void)ms; s->ready=false; return RAYLIB_LITE_OK; }
raylib_lite_result_t platform_esp_audio_service_destroy(platform_esp_audio_service_t *s,uint32_t ms)
{ (void)ms; assert(!s->ready); pull=NULL; ctx=NULL; return RAYLIB_LITE_OK; }
void platform_esp_audio_service_lock(void *s) { (void)s; }
void platform_esp_audio_service_unlock(void *s) { (void)s; }
void platform_esp_audio_service_get_stats(platform_esp_audio_service_t *s,platform_esp_audio_stats_t *out)
{ (void)s; *out=(platform_esp_audio_stats_t){0}; }

bool raylib_lite_asset_mmap_is_mounted(void) { return false; }
void raylib_lite_asset_mmap_unmount(void) {}
raylib_lite_result_t raylib_lite_asset_mmap_mount(const raylib_lite_asset_store_config_t *cfg)
{ (void)cfg; return RAYLIB_LITE_NOT_SUPPORTED; }
raylib_lite_result_t raylib_lite_asset_mmap_open(const char *name,raylib_lite_asset_view_t *out)
{ (void)name; (void)out; return RAYLIB_LITE_NOT_FOUND; }
raylib_lite_result_t raylib_lite_asset_mmap_open_id(raylib_lite_asset_id_t id,raylib_lite_asset_view_t *out)
{ (void)id; (void)out; return RAYLIB_LITE_NOT_FOUND; }

static int peak(void)
{
    int16_t samples[60];
    assert(pull && pull(ctx,samples,60)==RAYLIB_LITE_OK);
    int max=0;
    for (unsigned i=0;i<60;i++) {
        int level=samples[i]<0?-samples[i]:samples[i];
        if (level>max) max=level;
    }
    return max;
}

int main(void)
{
    static sj_feedback_t fx;
    fail_codec=true;
    sj_feedback_init(&fx);
    sj_feedback_play(&fx,SJ_FX_WIN);
    assert(!fx.ready && !pull);
    fail_codec=false;
    for (unsigned session=0;session<2;++session) {
        sj_feedback_init(&fx);
        assert(fx.ready && !peak());
        for (unsigned cue=0;cue<SJ_FX_COUNT;++cue) {
            sj_feedback_play(&fx,cue);
            sj_feedback_play(&fx,cue);
            assert(peak()>500);
            raylib_lite_game_audio_stats_t stats;
            raylib_lite_game_audio_get_stats(&stats);
            assert(stats.active_sfx_voices==1 && !stats.voice_steals);
            sj_feedback_mute(&fx,true);
            sj_feedback_play(&fx,cue);
            assert(!peak());
            sj_feedback_mute(&fx,false);
            sj_feedback_play(&fx,cue);
            for (unsigned i=0;i<80;++i) assert(peak()<12000);
            assert(!peak());
        }
        sj_feedback_close(&fx);
        assert(!fx.ready && !pull);
    }
    puts("PASS 4 device effects, single voice, mute, end, codec failure, re-init");
}
