/* Winter seated couple: local garment deformation, not a moving backdrop.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lw_pixel_utils.h"
#include <string.h>
#include "src/misc/cache/instance/lv_image_cache.h"

enum { YARD_BREATH_W = 1024, YARD_BREATH_H = 600, YARD_BREATH_PATCHES = 2 };
typedef struct {
    int x, y, w, h, center;
    uint32_t period_ms, phase_ms;
} yard_breath_rect_t;

static const yard_breath_rect_t yard_breath_rect[YARD_BREATH_PATCHES] = {
    {423, 243, 111, 68, 484, 4190u, 0u},
    {537, 243,  94, 68, 582, 4820u, 1840u},
};

typedef struct {
    lv_obj_t *image;
    lv_image_dsc_t source;
    uint8_t *pixels;
    int level;
    bool visible, tried;
} yard_breath_actor_t;

typedef struct {
    const uint8_t *checked_data;
    yard_breath_actor_t actor[YARD_BREATH_PATCHES];
    bool compatible, checked_night;
} yard_breath_t;

static uint16_t yard_breath_read(const uint8_t *src)
{
    return (uint16_t)(src[0] | (unsigned)src[1] << 8);
}

/* Reject custom/older cards with a different painting. This only hashes
 * ~14K pixels on a plate change and never reads the image header as pixels. */
static bool yard_breath_compatible(const lv_image_dsc_t *plate)
{
    if (!plate || !plate->data || plate->header.cf != LV_COLOR_FORMAT_RGB565 ||
        plate->header.w != YARD_BREATH_W || plate->header.h != YARD_BREATH_H ||
        plate->header.stride != YARD_BREATH_W * 2u ||
        plate->data_size < YARD_BREATH_W * YARD_BREATH_H * 2u) return false;
    uint32_t hash = UINT32_C(2166136261);
    for (unsigned i = 0; i < YARD_BREATH_PATCHES; ++i) {
        const yard_breath_rect_t *r = &yard_breath_rect[i];
        for (int y = r->y; y < r->y + r->h; ++y) {
            const uint8_t *row = plate->data + (y * YARD_BREATH_W + r->x) * 2;
            for (int x = 0; x < r->w; ++x)
                hash = (hash ^ yard_breath_read(row + x * 2)) * UINT32_C(16777619);
        }
    }
    return hash == UINT32_C(0x7b4cc5df) || hash == UINT32_C(0x2378e021);
}

static uint16_t yard_breath_mix(uint16_t a, uint16_t b, unsigned f)
{
    const unsigned inv = 256u - f;
    const unsigned r = ((a >> 11) * inv + (b >> 11) * f + 128u) >> 8;
    const unsigned g = (((a >> 5) & 63u) * inv + ((b >> 5) & 63u) * f + 128u) >> 8;
    const unsigned bl = ((a & 31u) * inv + (b & 31u) * f + 128u) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

static uint16_t yard_breath_sample(const uint8_t *plate, int x_q8, int y_q8)
{
    const int x = x_q8 >> 8, y = y_q8 >> 8;
    const unsigned fx = (unsigned)x_q8 & 255u, fy = (unsigned)y_q8 & 255u;
    const uint8_t *row = plate + (y * YARD_BREATH_W + x) * 2;
    const uint16_t top = yard_breath_mix(yard_breath_read(row), yard_breath_read(row + 2u), fx);
    row += YARD_BREATH_W * 2u;
    const uint16_t bottom = yard_breath_mix(yard_breath_read(row), yard_breath_read(row + 2u), fx);
    return yard_breath_mix(top, bottom, fy);
}

static void yard_breath_frame(yard_breath_actor_t *actor, const uint8_t *plate,
                              unsigned person, int level)
{
    /* Row guides follow the cardigan and coat. Feather to the bench and
     * keep collar/face boundary, braid, hands and every shoe stationary. */
    static const int guides[YARD_BREATH_PATCHES][6][3] = {
        {{248,451,510},{256,442,520},{267,435,525},{282,425,532},{297,424,532},{310,423,533}},
        {{248,551,608},{256,548,613},{267,545,615},{282,539,617},{297,538,623},{310,538,629}},
    };
    const yard_breath_rect_t *r = &yard_breath_rect[person];
    uint8_t *dst = actor->pixels;
    unsigned span = 0;
    for (int j = 0; j < r->h; ++j) {
        const int y = r->y + j;
        const uint8_t *src = plate + (y * YARD_BREATH_W + r->x) * 2;
        memcpy(dst, src, (size_t)r->w * 2u);
        if (y >= 249 && y < 307 && level) {
            while (span < 4u && y >= guides[person][span + 1u][0]) ++span;
            const int *a = guides[person][span], *b = guides[person][span + 1u];
            const int t = y - a[0], duration = b[0] - a[0];
            const int l = a[1] + (b[1] - a[1]) * t / duration;
            const int r_edge = a[2] + (b[2] - a[2]) * t / duration;
            const int vertical = y < 260 ? (y - 248) * 256 / 12 : (307 - y) * 256 / 47;
            for (int x = l + 1; x < r_edge; ++x) {
                if (person == 1u && y < 286 && x >= 605 + (y - 249) / 7) continue;
                const int edge = x - l < r_edge - x ? x - l : r_edge - x;
                const int soft = edge >= 8 ? 256 : edge * 32;
                const int strength = level * vertical * soft / 65536;
                /* Inverse mapping: lift the chest and push the cloth out
                 * around its centerline as it rises. No sprite translation. */
                if (!strength) continue;
                const int xq = x * 256 - (x - r->center) * strength / 105;
                const int yq = y * 256 + strength;
                const uint16_t px = yard_breath_sample(plate, xq, yq);
                dst[(x-r->x)*2] = (uint8_t)px;
                dst[(x-r->x)*2+1] = (uint8_t)(px >> 8);
            }
        }
        dst += r->w * 2;
    }
}

static int yard_breath_level(const yard_breath_rect_t *r, uint32_t elapsed)
{
    /* Rounded peak, slower exhale and a quiet resting pause. Quantize
     * sub-pixels so identical frames never dirty the display. */
    static const uint8_t cycle[] = {0, 10, 36, 78, 125, 167, 195, 204,
                                    194, 171, 136, 102, 67, 39, 17, 0, 0, 0};
    const unsigned t = ((elapsed + r->phase_ms) % r->period_ms) *
                       ((unsigned)sizeof(cycle) - 1u) * 256u / r->period_ms;
    const unsigned i = t >> 8, f = t & 255u;
    const unsigned q = (cycle[i] * (256u - f) + cycle[i + 1u] * f) >> 8;
    return (int)(q * 2u) & ~31;
}

static void yard_breath_hide(yard_breath_t *state)
{
    for (unsigned i = 0; i < YARD_BREATH_PATCHES; ++i) {
        yard_breath_actor_t *a = &state->actor[i];
        if (a->visible) lv_obj_add_flag(a->image, LV_OBJ_FLAG_HIDDEN);
        a->visible = false;
    }
}

static void yard_breath_step(yard_breath_t *state, lv_obj_t *parent, lv_obj_t *backdrop,
                             const lv_image_dsc_t *plate, bool day_night, bool full,
                             uint32_t elapsed)
{
    if (!full || !plate) { yard_breath_hide(state); return; }
    const bool new_source = state->checked_data != plate->data || state->checked_night != day_night;
    if (new_source) {
        state->checked_data = plate->data;
        state->checked_night = day_night;
        state->compatible = yard_breath_compatible(plate);
        for (unsigned i = 0; i < YARD_BREATH_PATCHES; ++i) {
            state->actor[i].level = -1;
            if (!state->actor[i].image) state->actor[i].tried = false;
        }
    }
    if (!state->compatible) { yard_breath_hide(state); return; }

    for (unsigned i = 0; i < YARD_BREATH_PATCHES; ++i) {
        yard_breath_actor_t *a = &state->actor[i];
        const yard_breath_rect_t *r = &yard_breath_rect[i];
        if (!a->tried) {
            a->tried = true;
            a->pixels = lw_pixel_alloc((size_t)r->w * (size_t)r->h * 2u);
            if (!a->pixels) continue;
            a->image = lv_image_create(parent);
            if (!a->image) { free(a->pixels); a->pixels = NULL; continue; }
            a->source = lw_pixel_rgb565_image(a->pixels, (unsigned)r->w, (unsigned)r->h, false);
            lv_obj_remove_flag(a->image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(a->image, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_pos(a->image, r->x, r->y);
            /* Behind pets/puffs/heart; immediately above the source plate. */
            lv_obj_move_to_index(a->image, lv_obj_get_index(backdrop) + 1);
        }
        if (!a->image) continue;
        const lv_opa_t opacity = lv_obj_get_style_image_recolor_opa(backdrop, 0);
        if (!a->visible || lv_obj_get_style_image_recolor_opa(a->image, 0) != opacity) {
            lv_obj_set_style_image_recolor(a->image, lv_obj_get_style_image_recolor(backdrop, 0), 0);
            lv_obj_set_style_image_recolor_opa(a->image, opacity, 0);
        }
        const int level = yard_breath_level(r, elapsed);
        if (a->level != level) {
            yard_breath_frame(a, plate->data, i, level);
            if (!lv_image_get_src(a->image)) lv_image_set_src(a->image, &a->source);
            lv_obj_invalidate(a->image);
            a->level = level;
        }
        if (!a->visible) lv_obj_remove_flag(a->image, LV_OBJ_FLAG_HIDDEN);
        a->visible = true;
    }
}

static void yard_breath_release(yard_breath_t *state)
{
    for (unsigned i = 0; i < YARD_BREATH_PATCHES; ++i) {
        yard_breath_actor_t *a = &state->actor[i];
        if (a->image) {
            lv_image_set_src(a->image, NULL);
            lv_image_cache_drop(&a->source);
        }
        free(a->pixels);
        a->pixels = NULL;
    }
}
