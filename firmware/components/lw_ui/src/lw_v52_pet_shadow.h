/* Little World pet ground shadows. SPDX-License-Identifier: MIT */
#pragma once

#include <stdlib.h>
#include <string.h>

#include "lw_pixel_utils.h"
#include "lw_v52_lighting.h"
#include "src/misc/cache/instance/lv_image_cache.h"

/* A bounded A8 floor decal, rather than a framebuffer pass or another
 * copy of a sprite. Foot contact plus a softer projection from the
 * dominant direct fixture. The sprite and normal-map pass are untouched. */
enum { LW_PSH_W = 112, LW_PSH_H = 48 };
typedef struct {
    int rx, ry, cx, cy, stretch, contact, cast;
} lw_pet_shadow_shape_t;

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    uint8_t *mask;
    lw_pet_shadow_shape_t previous;
    int x, y, left, top;
    bool visible, valid, no_memory;
} lw_pet_shadow_t;

static inline void lw_pet_shadow_mount(lw_pet_shadow_t *s, lv_obj_t *parent)
{
    s->object = lv_image_create(parent);
    if (!s->object) return;
    s->image = (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8,
                   .w = LW_PSH_W, .h = LW_PSH_H, .stride = LW_PSH_W},
        .data_size = LW_PSH_W * LW_PSH_H, .data = s->mask
    };
    lv_obj_remove_flag(s->object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_image_recolor(s->object, lv_color_hex(0x211a1c), 0);
    lv_obj_set_style_image_recolor_opa(s->object, LV_OPA_COVER, 0);
    lv_obj_add_flag(s->object, LV_OBJ_FLAG_HIDDEN);
}

static inline void lw_pet_shadow_hide(lw_pet_shadow_t *s)
{
    if (!s->visible) return;
    lv_obj_add_flag(s->object, LV_OBJ_FLAG_HIDDEN);
    s->visible = false;
}

static inline void lw_pet_shadow_release(lw_pet_shadow_t *s)
{
    if (s->object) lv_image_set_src(s->object, NULL);
    if (s->image.data) lv_image_cache_drop(&s->image);
    free(s->mask);
    memset(s, 0, sizeof(*s));
}

static inline int lw_psh_soft(int value, int opacity)
{
    if (value >= 256) return 0;
    /* Quadratic penumbra, gently feathered down to zero. */
    const int edge = 256 - value;
    return (edge * edge * opacity + 32768) >> 16;
}

static inline lw_pet_shadow_shape_t lw_pet_shadow_shape(int x, int y, int width, int height,
                                                        int lift, int contact,
                                                        const lw_light_scene_t *light, unsigned direct)
{
    if (lift < 0) lift = 0;
    if (lift > 64) lift = 64;
    lift /= 4; /* Reuse the mask during subpixel changes in apparent height. */
    lw_pet_shadow_shape_t s = {.rx = width + lift / 2, .ry = height + lift / 4,
                               .contact = contact * (18 - lift) / 18};
    int strongest = 0;
    for (unsigned i = 0; i < light->lamp_count && i < 3u; ++i) {
        if (!(direct & (1u << i))) continue;
        const lw_light_point_t *p = &light->lamp[i];
        const int dx = x - p->x, dy = y - p->y;
        const int radius = p->radius;
        if (radius <= 0 || abs(dx) >= radius || abs(dy) >= radius) continue;
        const int d2 = dx * dx + dy * dy, r2 = radius * radius;
        if (d2 >= r2) continue;
        const int score = (int)p->intensity * ((r2 - d2) * 128 / r2) / 128;
        if (score < 12 || score <= strongest) continue;
        strongest = score;
        const int length = abs(dx) + abs(dy) + p->depth / 3 + 1;
        /* X and Y are foreshortened differently on the painted floor. */
        s.cx = ((dx * (17 + lift / 2) / length) / 2) * 2;
        s.cy = ((dy * ((height <= 6 ? 6 : 11) + lift / 4) / length) / 2) * 2;
        s.stretch = abs(s.cx) / 2;
    }
    const int cast = (strongest > 480 ? 44 : strongest / 11) + (strongest > 0 ? 9 : 0);
    s.cast = (cast * (24 - lift) * (contact < 40 ? contact : 40) / 960) & ~3;
    return s;
}

static inline void lw_pet_shadow_paint(lw_pet_shadow_t *sprite, lw_pet_shadow_shape_t s)
{
    const int crx = s.rx + 5 + s.stretch, cry = s.ry + 2;
    const int contact_x = 65536 / (s.rx * s.rx), contact_y = 65536 / (s.ry * s.ry);
    const int cast_x = 65536 / (crx * crx), cast_y = 65536 / (cry * cry);
    int left = -s.rx, right = s.rx;
    int top = -s.ry, bottom = s.ry;
    if (s.cast) {
        if (s.cx - crx < left) left = s.cx - crx;
        if (s.cx + crx > right) right = s.cx + crx;
        if (s.cy - cry < top) top = s.cy - cry;
        if (s.cy + cry > bottom) bottom = s.cy + cry;
    }
    /* Crop transparent margin before touching LVGL's dirty-region list. */
    const int width = ((right - left + 1) + 3) & ~3;
    const int height = bottom - top + 1;
    if (width > LW_PSH_W || height > LW_PSH_H) return;
    sprite->left = left;
    sprite->top = top;
    sprite->image.header.w = sprite->image.header.stride = (unsigned)width;
    sprite->image.header.h = (unsigned)height;
    sprite->image.data_size = (unsigned)(width * height);
    int nonzero_left = width, nonzero_right = -1, nonzero_top = height, nonzero_bottom = -1;
    for (int py = 0; py < height; ++py) {
        const int y = py + top;
        const int co_y = y * y * contact_y;
        const int cdy = y - s.cy;
        const int ca_y = cdy * cdy * cast_y;
        for (int px = 0; px < width; ++px) {
            const int x = px + left;
            const int ground = lw_psh_soft((x * x * contact_x + co_y) >> 8, s.contact);
            const int cdx = x - s.cx;
            const int dark = s.cast ? lw_psh_soft((cdx * cdx * cast_x + ca_y) >> 8, s.cast) : 0;
            const int alpha = ground + dark - ground * dark / 255;
            sprite->mask[py * width + px] = alpha > 5 ? (uint8_t)alpha : 0;
            if (alpha > 5) {
                if (px < nonzero_left) nonzero_left = px;
                if (px > nonzero_right) nonzero_right = px;
                if (py < nonzero_top) nonzero_top = py;
                nonzero_bottom = py;
            }
        }
    }
    if (nonzero_right < 0) return;
    const int w = (nonzero_right - nonzero_left + 4) & ~3;
    const int h = nonzero_bottom - nonzero_top + 1;
    for (int py = 0; py < h; ++py) {
        const int count = nonzero_right - nonzero_left + 1;
        memmove(sprite->mask + py * w, sprite->mask + (py + nonzero_top) * width + nonzero_left,
                (size_t)count);
        memset(sprite->mask + py * w + count, 0, (size_t)(w - count));
    }
    sprite->left += nonzero_left;
    sprite->top += nonzero_top;
    sprite->image.header.w = sprite->image.header.stride = (unsigned)w;
    sprite->image.header.h = (unsigned)h;
    sprite->image.data_size = (unsigned)(w * h);
}

static inline void lw_pet_shadow_update(lw_pet_shadow_t *s, int x, int y, int width, int height,
                                         int lift, int contact, const lw_light_scene_t *light, unsigned direct)
{
    if (!s->object) return;
    if (x < -32 || x > 1056 || y < 0 || y > 628) { lw_pet_shadow_hide(s); return; }
    if (!s->mask) {
        if (s->no_memory) return;
        s->mask = lw_pixel_alloc(LW_PSH_W * LW_PSH_H);
        if (!s->mask) { s->no_memory = true; return; }
        s->image.data = s->mask;
    }
    const lw_pet_shadow_shape_t next = lw_pet_shadow_shape(x, y, width, height, lift, contact, light, direct);
    const bool changed = !s->valid || memcmp(&s->previous, &next, sizeof(next)) != 0;
    const int old_x = s->x + s->left, old_y = s->y + s->top;
    bool source_reset = false;
    if (changed) {
        const unsigned w = s->image.header.w, h = s->image.header.h;
        if (s->valid) lv_image_cache_drop(&s->image);
        lw_pet_shadow_paint(s, next);
        source_reset = !s->valid || w != s->image.header.w || h != s->image.header.h;
        if (source_reset) lv_image_set_src(s->object, &s->image);
        s->previous = next;
        s->valid = true;
    }
    const int new_x = x + s->left, new_y = y + s->top;
    if (!s->visible || old_x != new_x || old_y != new_y)
        lv_obj_set_pos(s->object, new_x, new_y);
    else if (changed && !source_reset) lv_obj_invalidate(s->object);
    if (!s->visible) lv_obj_remove_flag(s->object, LV_OBJ_FLAG_HIDDEN);
    s->x = x;
    s->y = y;
    s->visible = true;
}
