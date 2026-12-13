/* SPDX-License-Identifier: MIT */
#include "lw_v52_effects.h"
#include "lw_v6_runtime.h"
#include "lw_lwfa.h"
#include "lw_v52_loop_clock.h"
#include "lw_v52_gust_clock.h"
#include "lw_v52_wind_view.h"
#include "lw_v52_glass_water.h"
#include "lw_v52_snow_view.h"
#include "lw_v52_rain_motion.h"
#include "lw_v52_lantern_water.h"
#include "lw_pixel_utils.h"
#include "lw_v52_weather_art.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <stdio.h>
#include <string.h>

enum { LOOP_COUNT = 3, PLANTS = 2, DROPS = 22, HEADER_BYTES = LWFA_HEADER_BYTES + LWFA_RECORD_BYTES, WIDTH = 1024, HEIGHT = 600 };
static const struct { int x, y, w, h; } plant_rects[PLANTS] = {
    {298, 24, 90, 74}, /* hanging ivy tips, clear of the window, bench and faces */
    {766, 229, 86, 44}, /* flowers above the right flowerpot, not the bench */
};
typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    const uint8_t *pin;
    char file[96];
    uint32_t requested, motion, waiting_since, frame_requested;
    unsigned w, h, frames, frame_ms, shown, requests, queued_frame;
    int x, y;
    bool header_ready, waiting;
    unsigned steps;
    uint8_t visibility;
} loop_t;
typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    uint8_t *pixels;
    int last_bend;
} plant_t;
static struct {
    bool courtyard, active, mounted, night, wet_room_plate, loops_enabled;
    bool room_window, streamed_room_window, room_glass_active;
    const lv_image_dsc_t *room_plate;
    glass_water_t glass;
    lw_snow_view_t snow;
    bool winter_plate;
    lw_env_art_t weather;
    lw_env_quality_t quality;
    uint32_t updated, particle_updated, random;
    lv_obj_t *parent, *flash, *drop[DROPS];
    int16_t x[DROPS], y[DROPS];
    uint8_t drop_shift[DROPS];
    lw_v52_gust_t gust;
    lw_wind_view_t wind;
    lw_v52_rain_motion_t rain;
    lw_glint_t glint;
    unsigned gust_strength, gust_count, rain_ticks;
    bool gust_active, umbrella, water_aligned;
    loop_t loop[LOOP_COUNT];
    plant_t plant[PLANTS];
    const lv_image_dsc_t *plate;
    lw_env_art_t plate_art;
    lv_opa_t tint_opa;
    uint32_t plant_phase, plant_updated;
} view;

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
    loop->shown = loop->queued_frame = UINT32_MAX;
}

static void configure_loop(loop_t *loop, const char *element, int x, int y,
                           lw_env_art_t weather, bool night)
{
    static const char *const names[] = {"clear", "cloudy", "overcast", "rain", "storm"};
    reset_loop(loop);
    loop->x = x; loop->y = y;
    if ((view.courtyard || view.room_window) &&
        (loop == &view.loop[0] || loop == &view.loop[1]))
        lv_obj_set_style_image_opa(loop->object, LV_OPA_TRANSP, 0);
    snprintf(loop->file, sizeof(loop->file), "weather/%s-%s-%s-%s.lwfa",
             view.courtyard ? "courtyard" : "room", names[weather], night ? "night" : "day", element);
}

static void reset_particle(unsigned i)
{
    if (view.courtyard) {
        view.x[i] = (int16_t)(random_next() % WIDTH);
        view.y[i] = (int16_t)(random_next() % 330);
    } else {
        view.x[i] = (int16_t)(78 + random_next() % 108);
        view.y[i] = (int16_t)(20 + random_next() % 157);
    }
    view.drop_shift[i] = (uint8_t)(random_next() % 5u);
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
    view.random = 0x52353232u ^ (lv_tick_get() | 1u);
    view.gust.random = view.random ^ 0x9e3779b9u;
    view.updated = view.particle_updated = lv_tick_get();
    if (courtyard) lw_glint_mount(&view.glint,parent);
    for (unsigned i = 0; i < LOOP_COUNT; ++i) {
        view.loop[i].object = lv_image_create(parent);
        lv_obj_remove_flag(view.loop[i].object, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(view.loop[i].object, LV_OBJ_FLAG_HIDDEN);
        view.loop[i].shown = UINT32_MAX;
    }
    if (courtyard) for (unsigned i = 0; i < PLANTS; ++i) {
        view.plant[i].object = lv_image_create(parent);
        lv_image_set_antialias(view.plant[i].object, false);
        lv_obj_remove_flag(view.plant[i].object, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(view.plant[i].object, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(view.plant[i].object, plant_rects[i].x, plant_rects[i].y);
        view.plant[i].last_bend = INT32_MIN;
    }
    for (unsigned i = 0; i < DROPS; ++i) {
        view.drop[i] = lv_obj_create(parent);
        lv_obj_remove_style_all(view.drop[i]);
        lv_obj_remove_flag(view.drop[i], LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(view.drop[i], i % 4 == 0 ? 2 : 1,
                        courtyard ? 11 + (int)(i % 7u) : 5 + (int)(i % 4u));
        lv_obj_set_style_bg_color(view.drop[i], lv_color_hex(i % 3 == 0 ? 0xd9edff : 0xaec8df), 0);
        lv_obj_set_style_bg_opa(view.drop[i], i % 3 == 0 ? LV_OPA_50 : LV_OPA_30, 0);
        lv_obj_add_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN);
        reset_particle(i);
    }
    if (courtyard) {
        lw_wind_mount(&view.wind, parent, view.updated);
        lw_v52_rain_motion_mount(&view.rain, parent);
    }
    else gw_mount(&view.glass, parent);
    lw_snow_mount(&view.snow, parent, courtyard);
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
    const lwfa_record_t clip = lwfa_record_read(header + LWFA_HEADER_BYTES);
    const unsigned frames = clip.frames, w = clip.width, h = clip.height, ms = clip.duration;
    lwfa_header_t info;
    uint32_t frame_bytes;
    const bool ok = frames >= 6 && frames <= 32 && w && h &&
        ms >= 20 && ms <= 2000 && clip.offset == HEADER_BYTES &&
        loop->x + (int)w <= WIDTH && loop->y + (int)h <= HEIGHT &&
        lwfa_header(header, HEADER_BYTES, 0, 1, &info) == LWFA_OK &&
        lwfa_frame_span(info, clip, &frame_bytes) == LWFA_OK && frame_bytes <= 512u * 1024u &&
        info.length == HEADER_BYTES + frame_bytes * frames;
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
    /* Keep sub-ms fractions instead of rounding wind motion down at each UI tick. */
    const bool wind = (view.courtyard || view.room_window) && index < PLANTS;
    const uint32_t speed = wind ? 7500u + 34u * view.gust_strength + 5u * env->wind_speed : LW_V52_LOOP_ONE;
    const bool reverse = wind && env->wind_dir_deg != LW_ENV_DIR_UNKNOWN && env->wind_dir_deg > 180u;
    const uint32_t period = loop->frame_ms * LW_V52_LOOP_ONE;
    loop->motion = lw_v52_loop_advance(loop->motion, period, elapsed, speed);
    const size_t bytes = (size_t)loop->w * loop->h * 3u;
    unsigned frame = loop->shown == UINT32_MAX ? index % loop->frames : loop->shown;
    if (loop->shown != UINT32_MAX)
        frame = (frame + (reverse ? loop->frames - 1u : 1u)) % loop->frames;
    const uint32_t offset = HEADER_BYTES + (uint32_t)(bytes * frame);
    /* Do not advance a clock-derived frame index past pending reads. The
     * next request remains the same until it can actually be presented. */
    if (loop->shown == UINT32_MAX || loop->motion >= period) {
        const uint8_t *pixels = lw_file_cache_borrow_ready(cache, loop->file, offset, bytes);
        if (pixels != NULL) {
            const uint8_t *previous = loop->pin;
            if (previous != NULL) lv_image_cache_drop(&loop->image);
            loop->pin = pixels;
            loop->image = lw_pixel_rgb565_image(pixels, loop->w, loop->h, true);
            lv_image_set_src(loop->object, &loop->image);
            if (!wind || view.gust_strength) lv_obj_remove_flag(loop->object, LV_OBJ_FLAG_HIDDEN);
            lv_obj_invalidate(loop->object);
            loop->shown = frame;
            loop->motion = previous == NULL || loop->waiting ? 0u : loop->motion - period;
            if (previous != NULL) {
                ++loop->steps;
                lw_file_cache_unborrow(cache, previous);
            }
        }
    }
    if (loop->shown != frame &&
        (loop->shown == UINT32_MAX || loop->motion >= period)) {
        /* Keep the due sequential page on an I/O miss and discard wall
         * time spent waiting for it; the next frame gets its own duration. */
        loop->motion = period;
        if (!loop->waiting) {
            loop->waiting_since = lv_tick_get();
            loop->waiting = true;
        } else if (lv_tick_elaps(loop->waiting_since) >= 2500u) {
            /* A valid header can precede a truncated frame payload. Don't
             * retain a frozen first frame or read the failed offset forever. */
            reset_loop(loop);
            return;
        }
    } else {
        loop->waiting = false;
    }
    const unsigned ahead = loop->shown == frame ?
        (frame + (reverse ? loop->frames - 1u : 1u)) % loop->frames : frame;
    if (loop->queued_frame != ahead || lv_tick_elaps(loop->frame_requested) >= 150u) {
        if (lw_file_cache_prefetch(cache, loop->file, HEADER_BYTES + bytes * ahead, bytes)) {
            loop->queued_frame = ahead;
            loop->frame_requested = lv_tick_get();
        }
    }
}

void lw_v52_effects_courtyard_plate(const lv_image_dsc_t *plate, lw_env_art_t art,
                                   lv_color_t tint, lv_opa_t opacity)
{
    if (!view.mounted || !view.courtyard || !plate) return;
    if (view.plate == plate && view.plate_art == art && view.tint_opa == opacity) return;
    view.plate = plate;
    view.glint.lantern = lw_glint_lit(plate);
    /* V6 lights its own empty bench; it must never select an umbrella,
     * splash map, pet or baked couple from a compatibility painting. */
    view.glint.stone = view.glint.lantern && opacity==24 && art>=LW_ENV_ART_RAIN &&
        lv_color_eq(tint,lv_color_hex(0x3b5278)) && lw_v6_active() && lw_glint_stone(plate);
    view.plate_art = art;
    view.tint_opa = opacity;
    for (unsigned i = 0; i < PLANTS; ++i) {
        plant_t *plant = &view.plant[i];
        plant->last_bend = INT32_MIN;
        lv_obj_add_flag(plant->object, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_image_recolor(plant->object, tint, 0);
        lv_obj_set_style_image_recolor_opa(plant->object, opacity, 0);
    }
}

static int plant_edge(int p, int dimension)
{
    const int opposite = dimension - 1 - p;
    const int d = p < opposite ? p : opposite;
    return d > 16 ? 16 : d;
}

/* An older SD has only a painted scene. Bend small, feathered rectangles
 * sampled from that actual plate so weather and lantern colors still match.
 * The authored wind loop supersedes each corresponding rectangle as soon as
 * it is ready. A missing optional file can never leave the garden frozen. */
static void update_plant(unsigned i, bool visible, int bend)
{
    plant_t *plant = &view.plant[i];
    if (!visible || !view.plate || view.plate->header.cf != LV_COLOR_FORMAT_RGB565) {
        lv_obj_add_flag(plant->object, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const int x = plant_rects[i].x, y = plant_rects[i].y;
    const int w = plant_rects[i].w, h = plant_rects[i].h;
    if (!plant->pixels) {
        plant->pixels = lw_pixel_alloc((size_t)w * h * 3u);
        if (!plant->pixels) return;
        uint8_t *alpha = plant->pixels + (size_t)w * h * 2u;
        for (int row = 0; row < h; ++row) for (int col = 0; col < w; ++col) {
            alpha[row * w + col] = (uint8_t)(plant_edge(col, w) * plant_edge(row, h) * 255 / 256);
        }
        plant->image = lw_pixel_rgb565_image(plant->pixels, w, h, true);
        lv_image_set_src(plant->object, &plant->image);
    }
    if (plant->last_bend != bend) {
        uint16_t *dst = (uint16_t *)plant->pixels;
        const uint16_t *src = (const uint16_t *)view.plate->data;
        int first = h, last = -1;
        for (int row = 0; row < h; ++row) {
            /* Ivy is rooted above; the flower stems are rooted below. */
            const int reach = i == 0 ? row : h - 1 - row;
            const int shift = bend * reach / (h - 1);
            if (plant->last_bend != INT32_MIN && shift == plant->last_bend * reach / (h - 1)) continue;
            memcpy(dst + row * w, src + (y + row) * WIDTH + x + shift, (size_t)w * 2u);
            if (row < first) first = row;
            last = row;
        }
        lv_image_cache_drop(&plant->image);
        plant->last_bend = bend;
        if (last >= first) {
            lv_area_t dirty;
            lv_obj_get_coords(plant->object, &dirty);
            dirty.y2 = dirty.y1 + last;
            dirty.y1 += first;
            lv_obj_invalidate_area(plant->object, &dirty);
        }
    }
    lv_obj_remove_flag(plant->object, LV_OBJ_FLAG_HIDDEN);
}

static void update_plants(const lw_env_state_t *env, bool environmental, uint32_t now)
{
    if (!view.courtyard) return;
    const unsigned step_ms = env->quality == LW_ENV_QUALITY_REDUCED ? 220u : 170u;
    const uint32_t elapsed = now - view.plant_updated;
    for (unsigned i = 0; i < PLANTS; ++i) {
        if (!environmental || !view.gust_strength || view.loop[i].pin != NULL ||
            (i > 0 && env->quality != LW_ENV_QUALITY_FULL)) {
            lv_obj_add_flag(view.plant[i].object, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (elapsed < step_ms) return;
    view.plant_updated = now;
    if (!environmental || !view.gust_strength) return;
    view.plant_phase += (elapsed > 250u ? 250u : elapsed) * (550u + env->wind_speed);
    /* Phase offsets avoid making the two plants move in lockstep. The
     * eased triangular wave avoids a sudden snap at either turnaround. */
    const unsigned peak = (env->quality == LW_ENV_QUALITY_REDUCED ? 3u : 6u) +
                          (env->wind_speed + env->wind_gust) / 450u;
    const unsigned amplitude = (peak * view.gust_strength + 127u) / 255u;
    for (unsigned i = 0; i < PLANTS; ++i) {
        const unsigned phase = ((view.plant_phase >> 15) + i * 22u) & 63u;
        const int rising = phase < 32u ? (int)phase : 63 - (int)phase;
        const int wave = (rising * rising * (93 - 2 * rising)) / (31 * 31) - 15;
        const int direction = env->wind_dir_deg <= 180u || env->wind_dir_deg == LW_ENV_DIR_UNKNOWN ? 1 : -1;
        update_plant(i, environmental && (i == 0 || env->quality == LW_ENV_QUALITY_FULL) &&
                        view.loop[i].pin == NULL, (int)amplitude * wave * direction / 15);
    }
}

/* Use the same advance for rendering and invalidation. Occlusion, resets
 * and random draws stay in the original simulation, in their original order. */
static lv_point_t rain_advance(const lw_env_state_t *env,unsigned i,unsigned ms)
{
    const int sign=env->wind_dir_deg!=LW_ENV_DIR_UNKNOWN && env->wind_dir_deg>180u?-1:1;
    const unsigned speed=view.courtyard?17u+i%11u:4u+i%5u;
    const int drift=view.courtyard?1+(int)(view.gust_strength/110u+view.drop_shift[i]/3u):0;
    return (lv_point_t){sign*drift,(int)(speed*ms/50u)};
}

static void rain_prepare_damage(const lw_env_state_t *env,unsigned ms)
{
    lw_weather_damage_t d={0};
    for (unsigned i=0;i<DROPS;++i) {
        if (lv_obj_has_flag(view.drop[i],LV_OBJ_FLAG_HIDDEN)) continue;
        const lv_point_t delta=rain_advance(env,i,ms);
        lw_damage_move(&d,view.drop[i],delta.x,delta.y);
    }
    lw_damage_prepare(&d);
}

static void update_particles(const lw_env_state_t *env, unsigned ms)
{
    const bool glass_occupies_window = !view.courtyard && (view.room_glass_active || view.room_window);
    const unsigned limit = glass_occupies_window ? 0 : !view.courtyard ?
        (env->quality == LW_ENV_QUALITY_REDUCED ? 5u : 9u) :
        env->quality == LW_ENV_QUALITY_REDUCED ? 9u : env->rain > 700u ? DROPS : 17u;
    if (limit) ++view.rain_ticks;
    for (unsigned i = 0; i < DROPS; ++i) {
        if (i >= limit) { lv_obj_add_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN); continue; }
        const lv_point_t delta=rain_advance(env,i,ms);
        view.y[i]+=(int16_t)delta.y;
        view.x[i]+=(int16_t)delta.x;
        const int x = view.x[i], y = view.y[i];
        if (y > (view.courtyard ? 570 : 184) || x < 0 || x > 1022) {
            reset_particle(i);
            view.y[i] = (int16_t)(view.courtyard ? -(int)(random_next() % 95u) : 20);
        }
        /* Rain behind the real canopy/bench remains masked until the drop
         * naturally falls out of the occluded area; don't teleport it to the top. */
        const int from_peak = x - 542;
        const bool covered = view.courtyard && view.umbrella &&
            x >= 366 && x <= 719 && y + 16 >= 43 + from_peak * from_peak / 325 && y <= 440;
        if (covered || view.y[i] < 0) {
            lv_obj_add_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        if (view.courtyard)
            lw_glint_drop(&view.glint,view.drop[i],i,view.x[i],view.y[i],
                          env->night && env->quality==LW_ENV_QUALITY_FULL);
        lv_obj_set_pos(view.drop[i], view.x[i], view.y[i]);
        lv_obj_remove_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN);
    }
}

void lw_v52_effects_courtyard_wet_layout(bool umbrella, bool water_aligned)
{
    if (!view.courtyard) return;
    view.umbrella = umbrella;
    view.water_aligned = water_aligned;
}

void lw_v52_effects_room_window(bool open)
{
    if (view.mounted && !view.courtyard && view.room_window != open) {
        view.room_window = open;
        lw_v52_gust_reset(&view.gust, lv_tick_get());
    }
}

void lw_v52_effects_room_wet_plate(const lv_image_dsc_t *plate, bool ready)
{
    if (view.mounted && !view.courtyard) {
        view.wet_room_plate = ready;
        view.room_plate = plate;
    }
}

void lw_v52_effects_snow_plate(bool present)
{
    view.winter_plate = present;
}

unsigned lw_v52_effects_glass_steps(void)
{
    return !view.courtyard && view.room_glass_active ? view.glass.steps : 0;
}

lw_v52_glass_sample_t lw_v52_effects_glass_sample(void)
{
    return (lw_v52_glass_sample_t){
        .beads = view.glass.bead_count, .right = view.glass.right_count,
        .trails = view.glass.streak_count, .merges = view.glass.merges, .glides = view.glass.glides};
}

lw_env_state_t lw_v52_effects_present_weather(const lw_env_state_t *intent, lw_env_art_t art, bool night)
{
    lw_env_state_t out = *intent;
    if (art != intent->art) {
        /* Retaining a visible rain plate during a slow rain/storm swap
         * retains rain, but not a strike from a different plate. */
        const bool wet = art >= LW_ENV_ART_RAIN;
        out.rain = wet ? 450u : 0u;
        if (!wet) {
            out.wetness = 0;
            out.puddles = 0;
        }
        out.thunder = false;
        out.thunder_level = 0;
    }
    /* On the same model tick as a change to clear, continuous values can
     * still be from the previous weather. Never use stale rain or thunder. */
    if (art < LW_ENV_ART_RAIN) out.rain = 0;
    if (art != LW_ENV_ART_STORM) {
        out.thunder = false;
        out.thunder_level = 0;
    }
    out.art = art;
    out.night = night;
    return out;
}

void lw_v52_effects_rebase(uint32_t suspended_ms)
{
    if (!view.parent) return;
    view.updated = view.particle_updated = view.plant_updated = lv_tick_get();
    if (view.gust.armed) view.gust.started += suspended_ms;
    if (view.courtyard) {
        view.wind.updated = view.updated - LW_WIND_STEP_MS;
        lw_v52_rain_motion_rebase(&view.rain, view.updated);
        view.glint.begun += suspended_ms;
        view.glint.updated = view.updated;
    }
    else view.glass.clock = view.updated - GLASS_DELAY;
    for (unsigned i = 0; i < LOOP_COUNT; ++i) {
        loop_t *loop = &view.loop[i];
        loop->requested += suspended_ms;
        loop->frame_requested += suspended_ms;
        if (loop->waiting) loop->waiting_since += suspended_ms;
    }
}

void lw_v52_effects_update(const lw_env_state_t *env, bool background_ready, bool stream_frames)
{
    if (!view.parent) return;
    const lw_env_art_t weather = env->art;
    const bool night = env->night;
    const uint32_t now = lv_tick_get();
    uint32_t elapsed = now - view.updated;
    if (elapsed > 250) elapsed = 250;
    view.updated = now;
    const bool active = background_ready;
    const bool environmental = active && env->quality != LW_ENV_QUALITY_OFF;
    /* Tinted fallback plates must not retain old, untinted authored patches. */
    const bool loops_enabled = environmental && (!view.courtyard || view.tint_opa == LV_OPA_TRANSP);
    const bool snowing = environmental && env->sky == LW_ENV_SKY_SNOW;
    if (view.active != active || view.weather != weather || view.night != night ||
        view.snow.active != snowing ||
        view.quality != env->quality || view.loops_enabled != loops_enabled ||
        view.streamed_room_window != view.room_window) {
        view.streamed_room_window = view.room_window;
        view.active = active; view.weather = weather; view.night = night; view.quality = env->quality;
        view.loops_enabled = loops_enabled;
        for (unsigned i = 0; i < LOOP_COUNT; ++i) reset_loop(&view.loop[i]);
        if (loops_enabled) {
            if (view.courtyard) {
                /* The legacy wet rectangles contain rain painted into every
                 * frame. Keep dry authored loops, but in rain deform the
                 * clean plate locally and use transparent impact sprites. */
                if (weather < LW_ENV_ART_RAIN && env->sky != LW_ENV_SKY_SNOW && !view.winter_plate) {
                    configure_loop(&view.loop[0], "vine", 248, 0, weather, night);
                    if (env->quality == LW_ENV_QUALITY_FULL)
                        configure_loop(&view.loop[1], "flowers", 703, 173, weather, night);
                }
            } else {
                /* Only the curtain at the hinged window responds to a gust.
                 * Room plants and furniture are never animated by this switch. */
                if (view.room_window && weather < LW_ENV_ART_RAIN)
                    configure_loop(&view.loop[0], "curtain", 0, 0, weather, night);

            }
        }
    }
    if (!view.courtyard)
        view.room_glass_active = gw_update(&view.glass, view.room_plate,
            environmental && view.wet_room_plate && env->rain >= 100u,
            view.room_window, night, env->quality == LW_ENV_QUALITY_FULL, env->rain, now);
    /* Old whole-couple weather patches painted over both heads. Faces come
     * from the current backdrop instead; only independent wind/water layers
     * remain, using the art that's actually visible, not what is loading. */
    if ((view.courtyard || view.room_window) && environmental) {
        view.gust_strength = lw_v52_gust_step(&view.gust, now, weather == LW_ENV_ART_STORM);
        if (view.gust_strength && !view.gust_active) ++view.gust_count;
    } else {
        view.gust_strength = 0;
        lw_v52_gust_reset(&view.gust, now);
    }
    view.gust_active = view.gust_strength != 0;
    if (loops_enabled) {
        for (unsigned i = 0; i < LOOP_COUNT; ++i) {
            loop_t *loop = &view.loop[i];
            if ((view.courtyard || view.room_window) && i < PLANTS) {
                const uint8_t opacity = view.gust_strength > 235u ? LV_OPA_COVER :
                    (uint8_t)(view.gust_strength & ~31u);
                if (opacity != loop->visibility) {
                    loop->visibility = opacity;
                    lv_obj_set_style_image_opa(loop->object, opacity, 0);
                }
                if (!view.gust_active) {
                    if (loop->pin) lv_obj_add_flag(loop->object, LV_OBJ_FLAG_HIDDEN);
                    loop->waiting = false;
                    continue; /* No decorative frame reads during calm spells. */
                }
                if (loop->pin) lv_obj_remove_flag(loop->object, LV_OBJ_FLAG_HIDDEN);
            }
            if (stream_frames) update_loop(loop, i, elapsed, env);
            else loop->waiting = false;
        }
    }
    update_plants(env, environmental && !view.winter_plate, now);
    if (view.courtyard) {
        const bool right = env->wind_dir_deg == LW_ENV_DIR_UNKNOWN ? (view.gust.random & 1u) != 0 :
                           env->wind_dir_deg <= 180u;
        const unsigned count = env->quality == LW_ENV_QUALITY_FULL && env->rain < 100u ?
                               LW_WIND_STREAKS : 2u;
        lw_wind_update(&view.wind, now, view.gust_strength, view.gust.random,
                       now - view.gust.started, night, right, count);
    }
    lw_snow_update(&view.snow, environmental && env->sky == LW_ENV_SKY_SNOW,
                   env->quality == LW_ENV_QUALITY_FULL, view.winter_plate, night, view.gust_strength, now);
    if (!environmental || env->rain < 100u) {
        for (unsigned i = 0; i < DROPS; ++i) lv_obj_add_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN);
        view.particle_updated = now;
    } else if (now - view.particle_updated >= (view.courtyard ? 45u : 65u)) {
        const unsigned dt = now - view.particle_updated;
        view.particle_updated = now;
        const unsigned ms=dt>140u?140u:dt;
        if (view.courtyard && env->quality==LW_ENV_QUALITY_FULL)
            rain_prepare_damage(env,ms);
        update_particles(env,ms);
    }
    if (view.courtyard)
        lw_v52_rain_motion_update(&view.rain, environmental && weather >= LW_ENV_ART_RAIN &&
                                  env->rain >= 100u && view.water_aligned,
                                  env->quality == LW_ENV_QUALITY_FULL, view.umbrella && view.water_aligned,
                                  night, env->rain, now);
    if (view.courtyard)
        lw_glint_update(&view.glint,view.plate,&view.rain,
                        environmental && env->quality==LW_ENV_QUALITY_FULL &&
                        view.umbrella && ((view.water_aligned && view.tint_opa==LV_OPA_TRANSP) ||
                                          (!view.water_aligned && view.glint.stone)) &&
                        weather>=LW_ENV_ART_RAIN && view.plate_art==weather && env->rain>=100u && !snowing,
                        weather==LW_ENV_ART_STORM,night,now);
    if (environmental && env->thunder_level > 0) lv_obj_remove_flag(view.flash, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(view.flash, LV_OBJ_FLAG_HIDDEN);
}

lw_v52_effects_sample_t lw_v52_effects_sample(void)
{
    lw_v52_effects_sample_t out = {.art = view.weather, .active = view.active,
                                  .night = view.night, .updated = view.updated,
                                  .gust_strength = view.gust_strength, .gust_count = view.gust_count,
                                  .wind_streaks = view.wind.visible,
                                  .rain_ticks = view.rain_ticks, .snow = view.snow.flakes_visible, .breaths = view.snow.breaths,
                                  .umbrella_drips = view.rain.visible_drips, .ripples = view.rain.visible_ripples};
    if (!view.parent) return out;
    out.flash = !lv_obj_has_flag(view.flash, LV_OBJ_FLAG_HIDDEN);
    for (unsigned i = 0; i < DROPS; ++i)
        out.drops += !lv_obj_has_flag(view.drop[i], LV_OBJ_FLAG_HIDDEN);
    return out;
}

void lw_v52_effects_unmount(void)
{
    if (!view.parent) return;
    if (view.courtyard) {
        if (view.wind.object) lv_obj_delete(view.wind.object);
        lw_v52_rain_motion_unmount(&view.rain);
        lw_glint_release(&view.glint);
    }
    else gw_release(&view.glass);
    for (unsigned i = 0; i < LOOP_COUNT; ++i) reset_loop(&view.loop[i]);
    for (unsigned i = 0; i < PLANTS; ++i) {
        plant_t *plant = &view.plant[i];
        if (!plant->pixels) continue;
        lv_image_set_src(plant->object, NULL);
        lv_image_cache_drop(&plant->image);
        free(plant->pixels);
    }
    memset(&view, 0, sizeof(view));
}

unsigned lw_v52_effects_plant_steps(void)
{
    return view.courtyard ? view.loop[0].steps + view.loop[1].steps : 0;
}

unsigned lw_v52_effects_plant_fallbacks(void)
{
    unsigned count = 0;
    if (view.courtyard) for (unsigned i = 0; i < PLANTS; ++i)
        if (!lv_obj_has_flag(view.plant[i].object, LV_OBJ_FLAG_HIDDEN)) ++count;
    return count;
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
