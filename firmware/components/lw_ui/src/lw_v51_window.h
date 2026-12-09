/* One openable sash, composited over the live room (not a full-scene movie).
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lw_pixel_utils.h"
#include "src/misc/cache/instance/lv_image_cache.h"

enum { LW_WIN_X = 135, LW_WIN_Y = 0, LW_WIN_W = 134, LW_WIN_H = 245, LW_WIN_MAX = 1024 };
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
    /* Aperture matte. The upper cusp preserves the curtain and the
     * lower end keeps the foreground flower arrangement completely intact. */
    if (y < 54) return 195;
    if (y < 128) return 195 + (y - 54) / 5;
    if (y < 173) return 209 + (y - 128) / 3;
    if (y < 208) return 225;
    return 225 - (y - 208) * 5 / 4;
}

static int lw_win_bar(int i, int x)
{
    if (i == 0) return 40;
    if (i == 1) return 115 - (x - LW_WIN_X) / 30;
    return 196 - (x - LW_WIN_X) / 12;
}

static int lw_win_lerp(int a, int b, int n, int d)
{
    return a + (b - a) * n / d;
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
        const int half = i == 2 ? 10 : 8;
        const int top = mid - half, bottom = mid + half;
        if (y > top && y < bottom) {
            const unsigned weight = (unsigned)(y - top) * 32u / (unsigned)(bottom - top);
            if (i == 2) {
                /* Mirrored context keeps the foliage's texture; using only
                 * the endpoint rows would smear trees into vertical bands. */
                const int above = 2 * top - y;
                const int below = 2 * bottom - y;
                return lw_win_blend(source[(unsigned)above * stride + x],
                                    source[(unsigned)below * stride + x], weight);
            }
            return lw_win_blend(source[(unsigned)top * stride + x], source[(unsigned)bottom * stride + x],
                                weight);
        }
    }
    return source[(unsigned)y * stride + x];
}

static unsigned lw_win_curtain_matte(int x, int y)
{
    /* The translucent right curtain has the old closed rails painted into
     * it. Remove those narrow shadows too; keep the original vertical
     * folds and do not touch the curtain tie or the stationary left pane. */
    for (int rail = 0; rail < 2; ++rail) {
        const int last_x = rail == 0 ? 261 : 266;
        const int distance = last_x - x;
        const int from_rail = y - lw_win_bar(rail, x);
        const int edge = from_rail < 0 ? -from_rail : from_rail;
        if (distance <= 0 || edge >= 8) continue;
        const unsigned xfade = lw_win_min((unsigned)distance * 48u, 255u);
        const unsigned yfade = edge <= 5 ? 255u : (unsigned)(8 - edge) * 96u;
        return lw_win_min(xfade, yfade);
    }
    return 0;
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
    /* Keep a single connected casement: two full jambs, a top/bottom
     * and three crossbars. The jamb on the hinge side is fixed in the
     * original opening; only the leading edge comes forward. */
    static const int closed_left_y[] = {-4, 40, 115, 195, 239};
    static const int open_left_y[] = {17, 77, 132, 180, 222};
    static const int hinge_y[] = {2, 61, 125, 180, 236};
    for (int y = 0; y < LW_WIN_H; ++y) {
        const int right = lw_win_right(y);
        const int leading = lw_win_lerp(LW_WIN_X, 168 + 9 * y / LW_WIN_H, amount, LW_WIN_MAX);
        const int hinge = 219; /* fixed jamb, mostly behind the right curtain */
        const int span = hinge - leading;
        const uint16_t wood = source[(unsigned)y * stride + 129u];
        for (int x = LW_WIN_X; x < LW_WIN_X + LW_WIN_W; ++x) {
            const unsigned n = (unsigned)(y * LW_WIN_W + x - LW_WIN_X);
            if (x >= right) {
                const unsigned fabric = lw_win_curtain_matte(x, y);
                const unsigned strength = lw_win_min((unsigned)amount * 255u / 140u, 255u);
                if (fabric) pixels[n] = lw_win_outdoor(source, stride, x, y);
                alpha[n] = (uint8_t)(fabric * strength / 255u);
                continue;
            }
            const int edge = x - leading;
            uint16_t color = lw_win_outdoor(source, stride, x, y);
            if (edge >= 0 && x <= hinge) {
                const int upper = lw_win_lerp(lw_win_lerp(closed_left_y[0], open_left_y[0], amount, LW_WIN_MAX),
                                             hinge_y[0], edge, span);
                const int lower = lw_win_lerp(lw_win_lerp(closed_left_y[4], open_left_y[4], amount, LW_WIN_MAX),
                                             hinge_y[4], edge, span);
                if (y >= upper && y <= lower) {
                    /* A mild reflection gives the glazed panel a coherent
                     * silhouette even between its wooden members. */
                    color = lw_win_blend(color, (uint16_t)0xd69a, 2);
                    unsigned grain_col = 6;
                    if (edge < 5) grain_col = (unsigned)edge;
                    if (hinge - x < 4) grain_col = (unsigned)(hinge - x + 1);
                    for (unsigned rail = 0; rail < 5; ++rail) {
                        const int left = lw_win_lerp(closed_left_y[rail], open_left_y[rail], amount, LW_WIN_MAX);
                        const int bar = lw_win_lerp(left, hinge_y[rail], edge, span);
                        const int dy = y - bar;
                        if (dy >= -2 && dy <= 2)
                            grain_col = (unsigned)(dy + 2);
                    }
                    /* The frame itself may not sample scenery, glass, or a
                     * small discontinuous row from the closed crossbar. */
                    if (grain_col < 6) color = lw_win_grain(wood, grain_col, y);
                    if (hinge - x <= 4 && amount > 680 &&
                        ((y >= 179 && y <= 183) || (y >= 198 && y <= 202)))
                        color = lw_win_blend(wood, (uint16_t)0x7b47, 20);
                    if (edge >= 1 && edge <= 4 && y >= 129 && y <= 139 && amount > 480)
                        color = lw_win_blend(wood, (uint16_t)0xd594, y < 132 ? 23u : 12u);
                }
            }
            pixels[n] = color;
            unsigned fade = lw_win_min((unsigned)amount * 255u / 140u, 255u);
            if (y >= 220) {
                /* Feather back into the original bouquet and sill. */
                const unsigned floor = LW_WIN_H - (unsigned)y;
                fade = lw_win_min(fade, floor * 255u / 9u);
            }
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
