/* Local, gust-linked courtyard streaks; no textures or frame buffers.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { LW_WIND_STREAKS = 4, LW_WIND_STEP_MS = 37, LW_WIND_W = 1024, LW_WIND_H = 600 };

typedef struct {
    int16_t x, y, reach, bend;
    uint8_t opacity, shade;
} lw_wind_streak_t;

typedef struct {
    lv_obj_t *object;
    lw_wind_streak_t streak[LW_WIND_STREAKS];
    uint32_t updated;
    unsigned visible;
} lw_wind_view_t;

static uint32_t lw_wind_hash(uint32_t seed)
{
    seed ^= seed >> 16;
    seed *= UINT32_C(0x7feb352d);
    seed ^= seed >> 15;
    seed *= UINT32_C(0x846ca68b);
    return seed ^ (seed >> 16);
}

/* A short tapered pair of strokes stays legible at phone preview size.
 * The tail is upwind of the head. Keep strokes away from the bench center
 * and the bottom navigation. Signed offsets make either direction natural. */
static lw_wind_streak_t lw_wind_streak(unsigned i, unsigned strength,
                                      uint32_t seed, uint32_t age, bool night, bool right)
{
    const uint32_t h = lw_wind_hash(seed ^ ((i + 1u) * UINT32_C(0x9e3779b9)));
    const uint32_t delay = i * 115u + (h & 95u);
    const unsigned life = 1080u + ((h >> 8) & 255u);
    if (age < delay || !strength) return (lw_wind_streak_t){0};
    const uint32_t shot = age - delay;
    if (shot >= life) return (lw_wind_streak_t){0};
    const uint32_t remaining = life - shot;
    const unsigned rise = shot < 180u ? shot : 180u;
    const unsigned fall = remaining < 270u ? remaining : 270u;
    const unsigned fade = rise * fall * strength / (180u * 270u);
    const int dir = right ? 1 : -1;
    const bool on_right = (i & 1u) != 0;
    const int ox = on_right ? 801 + (int)((h >> 20) % 42u) : 167 + (int)((h >> 20) % 51u);
    const int oy = 141 + (int)(i / 2u) * 200 + (int)((h >> 16) & 55u);
    const int travel = (int)(shot * (62u + (h >> 25)) / 1000u);
    return (lw_wind_streak_t){
        .x = (int16_t)(ox + dir * travel),
        .y = (int16_t)(oy - (int)(shot / 160u)),
        .reach = (int16_t)(dir * (49 + (int)((h >> 10) % 25u))),
        .bend = (int16_t)(5 + (h & 4u)),
        .opacity = (uint8_t)(fade * (night ? 202u : 223u) / 255u),
        .shade = (uint8_t)(night ? (on_right ? 1 : 2) : 0)
    };
}

static lv_area_t lw_wind_bounds(const lv_area_t *layer, const lw_wind_streak_t *s)
{
    const int head = layer->x1 + s->x, tail = head - s->reach;
    const int y = layer->y1 + s->y;
    return (lv_area_t){(head < tail ? head : tail) - 3, y - 3,
                       (head > tail ? head : tail) + 3, y + s->bend + 3};
}

static void lw_wind_draw(lv_event_t *event)
{
    static const uint32_t shades[] = {0xffffef, 0xffe0a8, 0xd6eeff};
    const lw_wind_view_t *w = lv_event_get_user_data(event);
    if (!w->visible) return;
    lv_area_t layer;
    lv_obj_get_coords(lv_event_get_target_obj(event), &layer);
    lv_layer_t *draw = lv_event_get_layer(event);
    for (unsigned i = 0; i < LW_WIND_STREAKS; ++i) {
        const lw_wind_streak_t *s = &w->streak[i];
        if (s->opacity < LV_OPA_MIN) continue;
        const int x = layer.x1 + s->x, y = layer.y1 + s->y;
        const int mid = x - s->reach * 2 / 5, tail = x - s->reach;
        lv_draw_line_dsc_t line;
        lv_draw_line_dsc_init(&line);
        line.width = 3u;
        line.round_start = 1u;
        line.round_end = 1u;
        line.color = lv_color_hex(shades[s->shade]);
        line.opa = s->opacity;
        line.p1 = (lv_point_precise_t){x, y};
        line.p2 = (lv_point_precise_t){mid, y + s->bend * 3 / 4};
        lv_draw_line(draw, &line);
        line.width = 2u;
        line.opa = s->opacity * 3u / 5u;
        line.p1 = (lv_point_precise_t){mid, y + s->bend * 3 / 4};
        line.p2 = (lv_point_precise_t){tail, y + s->bend};
        lv_draw_line(draw, &line);
    }
}

static void lw_wind_mount(lw_wind_view_t *w, lv_obj_t *parent, uint32_t now)
{
    w->updated = now - LW_WIND_STEP_MS;
    w->object = lv_obj_create(parent);
    if (!w->object) return;
    lv_obj_remove_style_all(w->object);
    lv_obj_remove_flag(w->object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(w->object, LW_WIND_W, LW_WIND_H);
    lv_obj_add_event_cb(w->object, lw_wind_draw, LV_EVENT_DRAW_MAIN, w);
}

static void lw_wind_update(lw_wind_view_t *w, uint32_t now, unsigned strength,
                           uint32_t seed, uint32_t age, bool night, bool right,
                           unsigned count)
{
    if (!w->object || (!strength && !w->visible)) return;
    /* Clear a vanished gust immediately; otherwise cap updates at ~27 Hz. */
    if (strength && now - w->updated < LW_WIND_STEP_MS) return;
    w->updated = now;
    lv_area_t layer;
    lv_obj_get_coords(w->object, &layer);
    w->visible = 0;
    for (unsigned i = 0; i < LW_WIND_STREAKS; ++i) {
        lw_wind_streak_t *old = &w->streak[i];
        lw_wind_streak_t next = i < count ?
            lw_wind_streak(i, strength, seed, age, night, right) : (lw_wind_streak_t){0};
        if (next.opacity < LV_OPA_MIN) next = (lw_wind_streak_t){0};
        w->visible += next.opacity != 0;
        if (old->x == next.x && old->y == next.y && old->reach == next.reach &&
            old->bend == next.bend && old->opacity == next.opacity && old->shade == next.shade) continue;
        if (old->opacity && next.opacity) {
            /* Reserve one dirty slot, rather than two, when the renderer
             * would join the two streak bounds anyway. Keep long jumps split. */
            const lv_area_t a = lw_wind_bounds(&layer, old);
            const lv_area_t b = lw_wind_bounds(&layer, &next);
            const lv_area_t both = {
                a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1,
                a.x2 > b.x2 ? a.x2 : b.x2, a.y2 > b.y2 ? a.y2 : b.y2
            };
            if (lv_area_get_size(&both) < lv_area_get_size(&a) + lv_area_get_size(&b)) {
                *old = next;
                lv_obj_invalidate_area(w->object, &both);
                continue;
            }
        }
        if (old->opacity) {
            const lv_area_t dirty = lw_wind_bounds(&layer, old);
            lv_obj_invalidate_area(w->object, &dirty);
        }
        *old = next;
        if (old->opacity) {
            const lv_area_t dirty = lw_wind_bounds(&layer, old);
            lv_obj_invalidate_area(w->object, &dirty);
        }
    }
}
