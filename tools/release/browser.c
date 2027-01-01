// SPDX-License-Identifier: Apache-2.0
// Minimal offline binding to the same Host ABI as tools/sim/play.html.
#include "raylib_lite_host_game.h"

static void *game;
static uint16_t pixels[480 * 480];
static char json[4096];

#define EXPORT(name) __attribute__((export_name(#name)))

EXPORT(start) int start(void)
{
    const raylib_lite_host_game_descriptor_v1_t *d = raylib_lite_host_game_v1();
    if (!d || d->width != 480 || d->height != 480 || game) return 0;
    game = raylib_lite_host_game_create_v1("");
    return game ? d->tick_hz : 0;
}

EXPORT(tick) void tick(void)
{
    raylib_lite_host_game_update_v1(game);
}

EXPORT(action) void action(int code)
{
    const raylib_lite_host_input_v1_t e = {
        .type = RAYLIB_LITE_HOST_INPUT_ACTION, .code = code, .pressed = true
    };
    raylib_lite_host_game_input_v1(game, &e);
}

EXPORT(pointer) void pointer(int track, int x, int y, int down)
{
    const raylib_lite_host_input_v1_t e = {
        .type = RAYLIB_LITE_HOST_INPUT_POINTER, .track_id = track, .x = x, .y = y, .pressed = down
    };
    raylib_lite_host_game_input_v1(game, &e);
}

EXPORT(draw) const uint16_t *draw(void)
{
    if (raylib_lite_host_game_render_rgb565_v1(game, pixels, 480)) return NULL;
    return pixels;
}

EXPORT(state) const char *state(void)
{
    int n = raylib_lite_host_game_state_json_v1(game, json, sizeof(json));
    if (n < 0 || (size_t)n >= sizeof(json)) return NULL;
    json[n] = 0;
    return json;
}
