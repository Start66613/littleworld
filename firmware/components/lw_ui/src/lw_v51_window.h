/* One openable sash, composited over the live room (not a full-scene movie).
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lw_pixel_utils.h"
#include "src/misc/cache/instance/lv_image_cache.h"

enum { LW_WIN_X = 135, LW_WIN_Y = 0, LW_WIN_W = 88, LW_WIN_H = 241, LW_WIN_MAX = 1024 };
typedef struct {
    lv_obj_t *object, *rain[5];
    lv_image_dsc_t image;
    uint8_t *pixels;
    const lv_image_dsc_t *background;
    int16_t painted, from, amount;
    uint32_t changed, duration, rain_updated;
    bool target, dirty;
} lw_v51_window_t;

static inline unsigned lw_win_min(unsigned a, unsigned b) { return a < b ? a : b; }
static inline unsigned lw_win_max(unsigned a, unsigned b) { return a > b ? a : b; }

static int lw_win_right(int y)
{
    /* Inside edge of the existing curtain and foreground flower bunch. */
    if (y < 57) return 193;
    if (y < 128) return 193 + (y - 57) / 7;
    if (y < 185) return 203 + (y - 128) / 3;
    if (y < 211) return 221;
    return 221 - (y - 211) * 5 / 4;
}

static int lw_win_bar(int i, int x)
{
    if (i == 0) return 40 - (x - LW_WIN_X) / 90;
    if (i == 1) return 115 - (x - LW_WIN_X) / 28;
    return 196 - (x - LW_WIN_X) / 12;
}

static uint16_t lw_win_blend(uint16_t a, uint16_t b, unsigned weight)
{
    const unsigned i = 32u - weight;
    return (uint16_t)(((((a >> 11) * i + (b >> 11) * weight) / 32u) << 11) |
        (((((a >> 5) & 63u) * i + ((b >> 5) & 63u) * weight) / 32u) << 5) |
        ((((a & 31u) * i + (b & 31u) * weight) / 32u)));
}

static uint16_t lw_win_grain(uint16_t wood, unsigned column, int y)
{
    static const int8_t grain[] = {
#include "lw_v51_sash_material.inc"
    };
    const unsigned row = y <= 14 ? 0u : lw_win_min((unsigned)(y - 14), 211u);
    const int tint = grain[row * 6u + column];
    const int r = (int)(wood >> 11) + tint / 2;
    const int g = (int)((wood >> 5) & 63u) + tint;
    const int b = (int)(wood & 31u) + tint / 3;
    return (uint16_t)(((r < 0 ? 0 : r > 31 ? 31 : r) << 11) |
                      ((g < 0 ? 0 : g > 63 ? 63 : g) << 5) |
                       (b < 0 ? 0 : b > 31 ? 31 : b));
}

static uint16_t lw_win_outdoor(const uint16_t *source, unsigned stride, int x, int y)
{
    /* Interpolate only where the old sash's three thin crossbars covered
     * the exterior. The active daylight/weather painting supplies the view. */
    for (unsigned i = 0; i < 3; ++i) {
        const int mid = lw_win_bar((int)i, x);
        const int half = 4 + (i == 2);
        const int top = mid - half, bottom = mid + half;
        if (y > top && y < bottom)
            return lw_win_blend(source[(unsigned)top * stride + x], source[(unsigned)bottom * stride + x],
                                (unsigned)(y - top) * 32u / (unsigned)(bottom - top));
    }
    return source[(unsigned)y * stride + x];
}

static void lw_win_render(lw_v51_window_t *w)
{
    if (!w->object || !w->background || (!w->dirty && w->painted == w->amount)) return;
    const lv_image_dsc_t *background = w->background;
    const bool valid = background->header.cf == LV_COLOR_FORMAT_RGB565 &&
        background->header.w >= LW_WIN_X + LW_WIN_W && background->header.h >= LW_WIN_H;
    if (w->amount == 0 || !valid) {
        if (!lv_obj_has_flag(w->object, LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_invalidate(w->object);
            lv_obj_add_flag(w->object, LV_OBJ_FLAG_HIDDEN);
            lv_image_set_src(w->object, NULL);
            lv_image_cache_drop(&w->image);
        }
        w->painted = 0; w->dirty = false;
        return;
    }
    if (!w->pixels) {
        w->pixels = lw_pixel_alloc((size_t)LW_WIN_W * LW_WIN_H * 3u);
        if (!w->pixels) return;
        w->image = lw_pixel_rgb565_image(w->pixels, LW_WIN_W, LW_WIN_H, true);
    }
    if (lv_image_get_src(w->object) == NULL) lv_image_set_src(w->object, &w->image);
    uint16_t *pixels = (uint16_t *)w->pixels;
    uint8_t *alpha = w->pixels + (size_t)LW_WIN_W * LW_WIN_H * 2u;
    const uint16_t *source = (const uint16_t *)background->data;
    const unsigned stride = background->header.stride / 2u;
    const int amount = w->amount;
    for (int y = 0; y < LW_WIN_H; ++y) {
        const int right = lw_win_right(y);
        const int open_edge = 175 + 7 * y / LW_WIN_H;
        const int leading = LW_WIN_X + (open_edge - LW_WIN_X) * amount / LW_WIN_MAX;
        const int span = 222 - leading;
        for (int x = LW_WIN_X; x < LW_WIN_X + LW_WIN_W; ++x) {
            const unsigned n = (unsigned)(y * LW_WIN_W + x - LW_WIN_X);
            if (x >= right) { alpha[n] = 0; continue; }
            const int edge = x - leading;
            uint16_t color = lw_win_outdoor(source, stride, x, y);
            const int projected_top = (int)amount * 15 / LW_WIN_MAX - edge / 3;
            const int projected_sill = 240 - (int)amount * 19 / LW_WIN_MAX + edge / 3;
            if (edge >= 0 && y >= projected_top && y <= projected_sill) {
                const unsigned scale = (unsigned)lw_win_min((unsigned)edge, (unsigned)lw_win_max((unsigned)span, 1));
                const int src_x = LW_WIN_X + (int)(scale * (unsigned)(222 - LW_WIN_X) /
                                    lw_win_max((unsigned)span, 1u));
                for (int i = 0; i < 3; ++i) {
                    static const int lean[] = {31, 18, -16};
                    const int tilt = (lean[i] - 6 * edge / span) * amount / LW_WIN_MAX;
                    const int bar_y = lw_win_bar(i, x) + tilt;
                    const int thick = 2 + (i == 2);
                    if (y >= bar_y - thick && y <= bar_y + thick) {
                        const int old_y = lw_win_bar(i, src_x) + y - bar_y;
                        color = source[(unsigned)old_y * stride + (unsigned)src_x];
                        break;
                    }
                }
                if (edge < 6 && amount > 32) {
                    /* The AI-generated bevel relief is lit with wood sampled
                     * from this actual day/night/weather plate. */
                    const uint16_t wood = source[(unsigned)y * stride + 127u + (unsigned)edge];
                    const uint16_t textured = lw_win_grain(wood, (unsigned)edge, y);
                    color = edge == 0 ? lw_win_blend(color, textured, 28) : textured;
                }
                if (amount > 450 && (y < projected_top + 4 || y > projected_sill - 4))
                    color = lw_win_grain(source[(unsigned)y * stride + 131u], 2u, y);
                if (edge < 5 && y >= 127 && y < 141 && amount > 480) {
                    const uint16_t brass = lw_win_grain(source[115u * stride + 128u], 2u, y);
                    color = lw_win_blend(color, brass, 26u);
                }
            }
            pixels[n] = color;
            unsigned fade = lw_win_min((unsigned)amount * 255u / 100u, 255u);
            if (x == LW_WIN_X || x == right - 1 || y == LW_WIN_H - 1) fade /= 2;
            alpha[n] = (uint8_t)fade;
        }
    }
    lv_image_cache_drop(&w->image);
    lv_obj_remove_flag(w->object, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(w->object);
    w->painted = w->amount; w->dirty = false;
}

static inline void lw_win_tick(lw_v51_window_t *w, uint32_t now)
{
    if (w->duration) {
        const uint32_t dt = now - w->changed;
        if (dt >= w->duration) {
            w->amount = w->target ? LW_WIN_MAX : 0;
            w->duration = 0;
        } else {
            const int t = (int)(dt * LW_WIN_MAX / w->duration);
            const int eased = t * t * (3072 - 2 * t) / 1048576;
            const int dest = w->target ? LW_WIN_MAX : 0;
            w->amount = (int16_t)(w->from + (dest - w->from) * eased / LW_WIN_MAX);
        }
    }
    lw_win_render(w);
}

static inline void lw_win_toggle(lw_v51_window_t *w, uint32_t now)
{
    if (!w->background) return;
    lw_win_tick(w, now);
    w->from = w->amount;
    w->target = !w->target;
    w->changed = now;
    const unsigned travel = (unsigned)(w->target ? LW_WIN_MAX - w->amount : w->amount);
    w->duration = 90u + travel * 285u / LW_WIN_MAX;
}

static inline void lw_win_rain_bind(lw_v51_window_t *w, lv_obj_t *parent)
{
    for (unsigned i = 0; i < 5; ++i) {
        lv_obj_t *drop = w->rain[i] = lv_obj_create(parent);
        if (!drop) continue;
        lv_obj_remove_style_all(drop);
        lv_obj_remove_flag(drop, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(drop, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_size(drop, 1, 7 + (int32_t)(i % 3u));
        lv_obj_set_style_bg_color(drop, lv_color_hex(0xb8dcf2), 0);
        lv_obj_set_style_bg_opa(drop, (i % 2u) ? LV_OPA_50 : LV_OPA_70, 0);
    }
}

static inline void lw_win_outside_rain(lw_v51_window_t *w, bool wet, uint32_t now)
{
    const bool visible = wet && w->amount >= LW_WIN_MAX * 3 / 4 && w->pixels != NULL;
    if (visible && now - w->rain_updated < 50u) return;
    w->rain_updated = now;
    for (unsigned i = 0; i < 5; ++i) {
        lv_obj_t *drop = w->rain[i];
        if (!drop) continue;
        if (!visible) { lv_obj_add_flag(drop, LV_OBJ_FLAG_HIDDEN); continue; }
        const uint32_t fall = now / (10u + i * 2u) + i * 39u;
        const int x = 141 + (int)((i * 17u + fall / 185u * 7u) % 40u);
        const int y = 5 + (int)(fall % 180u);
        lv_obj_set_pos(drop, x, y);
        lv_obj_remove_flag(drop, LV_OBJ_FLAG_HIDDEN);
    }
}

static inline void lw_win_release(lw_v51_window_t *w)
{
    if (w->pixels) {
        lv_image_set_src(w->object, NULL);
        lv_image_cache_drop(&w->image);
        free(w->pixels);
        w->pixels = NULL;
    }
    w->background = NULL;
}
