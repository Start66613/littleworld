/* SPDX-License-Identifier: MIT */
#include "lw_v52_effects.h"
#include "lw_pixel_utils.h"
#include "lw_v52_weather_art.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <stdio.h>
#include <string.h>

enum { LOOP_COUNT = 4, DROPS = 16, HEADER_BYTES = 48, WIDTH = 1024, HEIGHT = 600 };
typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    const uint8_t *pin;
    char file[96];
    uint32_t requested, motion_ms;
    unsigned w, h, frames, frame_ms, shown, requests;
    int x, y;
    bool header_ready;
} loop_t;
static struct {
    bool courtyard, active, mounted, night;
    lw_env_art_t weather;
    lw_env_quality_t quality;
    uint32_t updated, particle_updated, random;
    lv_obj_t *parent, *flash, *drop[DROPS];
    int16_t x[DROPS], y[DROPS];
    loop_t loop[LOOP_COUNT];
} view;

static unsigned u16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t u32(const uint8_t *p)
{ return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint32_t random_next(void)
{
    uint32_t v = view.random;
    v ^= v << 13; v ^= v >> 17; v ^= v << 5;
    return view.random = v;
}

static void reset_loop(loop_t *loop)
{
    if (loop->object != NULL) {
        lv_image_set_src(loop->object, NULL);
        lv_obj_add_flag(loop->object, LV_OBJ_FLAG_HIDDEN);
    }
    if (loop->pin != NULL) {
        lv_image_cache_drop(&loop->image);
        lw_file_cache_unborrow(lw_v52_weather_art_cache(), loop->pin);
    }
    lv_obj_t *object = loop->object;
    memset(loop, 0, sizeof(*loop));
    loop->object = object;
    loop->shown = UINT32_MAX;
}

static void configure_loop(loop_t *loop, const char *element, int x, int y,
                           lw_env_art_t weather, bool night)
{
    static const char *const names[] = {"clear", "cloudy", "overcast", "rain", "storm"};
    reset_loop(loop);
    loop->x = x; loop->y = y;
    snprintf(loop->file, sizeof(loop->file), "weather/%s-%s-%s-%s.lwfa",
             view.courtyard ? "courtyard" : "room", names[weather], night ? "night" : "day", element);
}

static void reset_particle(unsigned i)
{
    if (view.courtyard) {
        view.x[i] = (int16_t)(random_next() % WIDTH);
        view.y[i] = (int16_t)(random_next() % 330);
    } else {
        view.x[i] = (int16_t)(73 + random_next() % 123);
        view.y[i] = (int16_t)(random_next() % 180);
    }
}

lw_env_state_t *lw_v52_environment(void)
{
    return lw_environment_shared();
}

void lw_v52_effects_mount(lv_obj_t *parent, bool courtyard)
{
    if (!parent) return;
    memset(&view, 0, sizeof(view));
    view.mounted = true;
    view.parent = parent;
    view.courtyard = courtyard;
    view.random = 0x52353232u;
    view.updated = view.particle_updated = lv_tick_get();
    for (unsigned i = 0; i < LOOP_COUNT; ++i) {
        view.loop[i].object = lv_image_create(parent);
        lv_obj_remove_flag(view.loop[i].object, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(view.loop[i].object, LV_OBJ_FLAG_HIDDEN);
        view.loop[i].shown = UINT32_MAX;
    }
    for (unsigned i = 0; i < DROPS; ++i) {
        view.drop[i] = lv_obj_create(parent);
        lv_obj_remove_style_all(view.drop[i]);
        lv_obj_remove_flag(view.drop[i], LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(view.drop[i], i % 3 == 0 ? 2 : 1, courtyard ? 11 : 7);
        lv_obj_set_style_bg_color(view.drop[i], lv_color_hex(i % 3 == 0 ? 0xd9edff : 0xaec8df), 0);
        lv_obj_set_style_bg_opa(view.drop[i], i % 3 == 0 ? LV_OPA_50 : LV_OPA_30, 0);
        lv_obj_add_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN);
        reset_particle(i);
    }
    view.flash = lv_obj_create(parent);
    lv_obj_remove_style_all(view.flash);
    lv_obj_remove_flag(view.flash, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(view.flash, courtyard ? 920 : 35, 0);
    lv_obj_set_size(view.flash, courtyard ? 104 : 195, courtyard ? 180 : 190);
    lv_obj_set_style_bg_color(view.flash, lv_color_hex(0xc5dfff), 0);
    lv_obj_set_style_bg_opa(view.flash, LV_OPA_10, 0);
    lv_obj_add_flag(view.flash, LV_OBJ_FLAG_HIDDEN);
}

static bool load_header(loop_t *loop, lw_file_cache_t *cache)
{
    const uint8_t *header = lw_file_cache_borrow_ready(cache, loop->file, 0, HEADER_BYTES);
    if (!header) {
        if (loop->requests < 2 && (!loop->requests || lv_tick_elaps(loop->requested) >= 3000) &&
            lw_file_cache_prefetch(cache, loop->file, 0, HEADER_BYTES)) {
            loop->requested = lv_tick_get();
            ++loop->requests;
        }
        return false;
    }
    const unsigned frames = u16(header + 28), w = u16(header + 30), h = u16(header + 32);
    const unsigned ms = u16(header + 40);
    const size_t bytes = (size_t)w * h * 3u;
    const bool ok = memcmp(header, "LWFA0001", 8) == 0 && u16(header + 8) == 1 &&
        u16(header + 10) == 1 && frames >= 6 && frames <= 32 && w && h && bytes <= 512u * 1024u &&
        ms >= 20 && ms <= 2000 && u32(header + 44) == HEADER_BYTES &&
        u32(header + 12) == HEADER_BYTES + bytes * frames && loop->x + (int)w <= WIDTH &&
        loop->y + (int)h <= HEIGHT;
    if (ok) {
        loop->w = w; loop->h = h; loop->frames = frames; loop->frame_ms = ms;
        loop->header_ready = true;
        loop->requests = 0;
        lv_obj_set_pos(loop->object, loop->x, loop->y);
    } else {
        loop->requests = 2;
    }
    lw_file_cache_unborrow(cache, header);
    return ok;
}

static void update_loop(loop_t *loop, unsigned index, uint32_t elapsed, const lw_env_state_t *env)
{
    lw_file_cache_t *cache = lw_v52_weather_art_cache();
    if (!cache || !loop->file[0] || (!loop->header_ready && !load_header(loop, cache))) return;
    const float speed = 0.65f + env->wind_speed * 0.00075f;
    const bool reverse = env->wind_dir_deg != LW_ENV_DIR_UNKNOWN && env->wind_dir_deg > 180u;
    loop->motion_ms += (uint32_t)((float)elapsed * speed);
    unsigned frame = (loop->motion_ms / loop->frame_ms + index * 3u) % loop->frames;
    if (reverse) frame = loop->frames - 1u - frame;
    const size_t bytes = (size_t)loop->w * loop->h * 3u;
    const uint32_t offset = HEADER_BYTES + (uint32_t)(bytes * frame);
    if (frame != loop->shown) {
        const uint8_t *pixels = lw_file_cache_borrow_ready(cache, loop->file, offset, bytes);
        if (pixels != NULL) {
            const uint8_t *previous = loop->pin;
            if (previous != NULL) lv_image_cache_drop(&loop->image);
            loop->pin = pixels;
            loop->image = lw_pixel_rgb565_image(pixels, loop->w, loop->h, true);
            lv_image_set_src(loop->object, &loop->image);
            lv_obj_remove_flag(loop->object, LV_OBJ_FLAG_HIDDEN);
            lv_obj_invalidate(loop->object);
            loop->shown = frame;
            if (previous != NULL) lw_file_cache_unborrow(cache, previous);
        } else {
            (void)lw_file_cache_prefetch(cache, loop->file, offset, bytes);
        }
    }
    const unsigned ahead = reverse ?
        (frame + loop->frames - 1u) % loop->frames : (frame + 1u) % loop->frames;
    (void)lw_file_cache_prefetch(cache, loop->file, HEADER_BYTES + bytes * ahead, bytes);
}

static void update_particles(const lw_env_state_t *env)
{
    const unsigned limit = env->quality == LW_ENV_QUALITY_OFF || env->rain < 100u ? 0 :
        env->quality == LW_ENV_QUALITY_REDUCED ? 6u : env->rain > 700u ? DROPS : 10u;
    for (unsigned i = 0; i < DROPS; ++i) {
        if (i >= limit) { lv_obj_add_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN); continue; }
        view.y[i] += (int16_t)(view.courtyard ? 8 + i % 3 : 3 + i % 2);
        view.x[i] += env->wind_dir_deg != LW_ENV_DIR_UNKNOWN && env->wind_dir_deg > 180u ? -1 : 1;
        const bool under_umbrella = view.courtyard && view.x[i] >= 375 && view.x[i] <= 710 &&
                                    view.y[i] >= 125 && view.y[i] <= 430;
        if (under_umbrella || view.y[i] > (view.courtyard ? 535 : 185) ||
            view.x[i] < (view.courtyard ? 0 : 73) || view.x[i] > (view.courtyard ? 1022 : 196)) {
            reset_particle(i);
            view.y[i] = 0;
        }
        lv_obj_set_pos(view.drop[i], view.x[i], view.y[i]);
        lv_obj_remove_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN);
    }
}

void lw_v52_effects_update(lw_env_art_t weather, bool night, bool background_ready)
{
    if (!view.parent) return;
    const lw_env_state_t *env = lw_v52_environment();
    const uint32_t now = lv_tick_get();
    uint32_t elapsed = now - view.updated;
    if (elapsed > 250) elapsed = 250;
    view.updated = now;
    const bool active = background_ready;
    const bool environmental = active && env->quality != LW_ENV_QUALITY_OFF;
    if (view.active != active || view.weather != weather || view.night != night || view.quality != env->quality) {
        view.active = active; view.weather = weather; view.night = night; view.quality = env->quality;
        for (unsigned i = 0; i < LOOP_COUNT; ++i) reset_loop(&view.loop[i]);
        if (environmental) {
            if (view.courtyard) {
                configure_loop(&view.loop[0], "vine", 248, 0, weather, night);
                if (env->quality == LW_ENV_QUALITY_FULL) configure_loop(&view.loop[1], "flowers", 703, 173, weather, night);
                if (env->quality == LW_ENV_QUALITY_FULL && weather >= LW_ENV_ART_RAIN)
                    configure_loop(&view.loop[2], "puddle", 368, 406, weather, night);
            } else {
                configure_loop(&view.loop[0], "curtain", 0, 0, weather, night);
                if (env->quality == LW_ENV_QUALITY_FULL) configure_loop(&view.loop[1], "vine", 793, 0, weather, night);
            }
        }
        /* The newer umbrella plates already contain the seated pair and pets;
         * the older weather couple clips no longer align with those plates. */
        if (active && view.courtyard && weather > LW_ENV_ART_CLEAR && weather < LW_ENV_ART_RAIN)
            configure_loop(&view.loop[3], "couple", 348, 108, weather, night);
    }
    if (active) for (unsigned i = 0; i < LOOP_COUNT; ++i) update_loop(&view.loop[i], i, elapsed, env);
    if (now - view.particle_updated >= 80) {
        view.particle_updated = now;
        if (background_ready) update_particles(env);
        else for (unsigned i = 0; i < DROPS; ++i) lv_obj_add_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN);
    }
    if (environmental && env->thunder_level > 0) lv_obj_remove_flag(view.flash, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(view.flash, LV_OBJ_FLAG_HIDDEN);
}

void lw_v52_effects_unmount(void)
{
    if (!view.parent) return;
    for (unsigned i = 0; i < LOOP_COUNT; ++i) reset_loop(&view.loop[i]);
    memset(&view, 0, sizeof(view));
}

bool lw_v52_effects_mounted(void)
{
    return view.mounted;
}

unsigned lw_v52_effects_loop_count(void)
{
    unsigned count = 0;
    for (unsigned i = 0; i < LOOP_COUNT; ++i) if (view.loop[i].pin != NULL) ++count;
    return count;
}
