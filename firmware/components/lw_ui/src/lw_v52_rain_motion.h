/* Small procedural water details, aligned to a committed courtyard plate.
 * The painting is not altered: this layer adds moving highlights to it.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdint.h>
#include <string.h>
#include "lvgl.h"
#include "lw_v52_rain_impact.inc"

enum {
    LW_RAIN_BEADS = 2, LW_RAIN_RIPPLES = 4,
    LW_RAIN_RING_W = 36, LW_RAIN_RING_H = 18, LW_RAIN_TICK_MS = 32
};

typedef struct {
    lv_obj_t *obj;
    uint32_t start, interval;
    uint16_t slide_ms, fall_ms;
} lw_rain_bead_t;

typedef struct {
    lv_obj_t *obj;
    uint32_t start;
    uint16_t x, y, life;
    uint8_t frame, alpha;
    bool warm, night, authored;
} lw_rain_ripple_t;

typedef struct {
    lw_rain_bead_t beads[LW_RAIN_BEADS];
    lw_rain_ripple_t rings[LW_RAIN_RIPPLES];
    uint32_t last_update, random, next_ripple_at;
    unsigned visible_drips, visible_ripples;
    bool mounted, wet, umbrella, night, full;
} lw_v52_rain_motion_t;

static uint32_t lw_rain_random(lw_v52_rain_motion_t *rain)
{
    uint32_t v = rain->random;
    v ^= v << 13; v ^= v >> 17; v ^= v << 5;
    return rain->random = v;
}

static void lw_rain_visible(lv_obj_t *obj, bool show)
{
    if (!obj) return;
    const bool hidden = lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN);
    if (show && hidden) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    if (!show && !hidden) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *lw_rain_detail(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    if (!obj) return NULL;
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    return obj;
}

static void lw_rain_stroke(lv_layer_t *layer, lv_draw_line_dsc_t *line,
                           int x0, int y0, int x1, int y1)
{
    if (x0 == x1 && y0 == y1) return;
    line->p1.x = x0; line->p1.y = y0;
    line->p2.x = x1; line->p2.y = y1;
    lv_draw_line(layer, line);
}

static void lw_rain_draw_ring(lv_event_t *event)
{
    const lw_rain_ripple_t *r = lv_event_get_user_data(event);
    if (!r || !r->frame || r->alpha < LV_OPA_MIN) return;
    lv_area_t bounds;
    lv_obj_get_coords(lv_event_get_target_obj(event), &bounds);
    lv_layer_t *layer = lv_event_get_layer(event);
    const uint32_t color = r->warm && r->night ? 0xffce99 : r->night ? 0xa2c3ec : 0xcfe3ef;
    if (r->authored) {
        const unsigned index = r->frame < 17 ? (r->frame - 1u) / 2u : 7u;
        const lv_image_dsc_t *sprite = &lw_rain_impact_frames[index].img;
        const int x = bounds.x1 + lw_rain_impact_frames[index].x;
        const int y = bounds.y1 + lw_rain_impact_frames[index].y;
        lv_area_t area = {x, y, x + sprite->header.w - 1, y + sprite->header.h - 1};
        lv_draw_image_dsc_t image;
        lv_draw_image_dsc_init(&image);
        image.src = sprite;
        image.recolor = lv_color_hex(color);
        lv_draw_image(layer, &image, &area);
        return;
    }
    const int cx = bounds.x1 + LW_RAIN_RING_W / 2, cy = bounds.y1 + LW_RAIN_RING_H / 2;
    const int rx = r->frame, ry = 1 + rx / 4;
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.width = 1;
    line.opa = r->alpha;
    line.color = lv_color_hex(color);
    /* A tiny glassy crown appears where the droplet hits, then spreads as a
     * perspective-flattened ring. Individual line primitives keep clips local. */
    if (rx < 6) {
        lw_rain_stroke(layer, &line, cx - 1, cy, cx - 3, cy - 3);
        lw_rain_stroke(layer, &line, cx + 1, cy, cx + 3, cy - 3);
        lw_rain_stroke(layer, &line, cx, cy - 3, cx, cy - 5);
    }
    const int sx = rx * 3 / 4, sy = (ry + 1) * 3 / 4;
    const int16_t x[9] = {0,sx,rx,sx,0,-sx,-rx,-sx,0};
    const int16_t y[9] = {-ry,-sy,0,sy,ry,sy,0,-sy,-ry};
    for (unsigned i = 0; i < 8; ++i)
        lw_rain_stroke(layer, &line, cx + x[i], cy + y[i], cx + x[i+1], cy + y[i+1]);
}

static void lw_v52_rain_motion_mount(lw_v52_rain_motion_t *rain, lv_obj_t *parent)
{
    if (!parent) return;
    memset(rain, 0, sizeof(*rain));
    rain->mounted = true;
    rain->random = lv_tick_get() ^ 0x5caf17daU;
    if (!rain->random) rain->random = 37u;
    for (unsigned i = 0; i < LW_RAIN_RIPPLES; ++i) {
        lw_rain_ripple_t *ring = &rain->rings[i];
        ring->obj = lw_rain_detail(parent);
        if (!ring->obj) continue;
        lv_obj_set_size(ring->obj, LW_RAIN_RING_W, LW_RAIN_RING_H);
        lv_obj_add_event_cb(ring->obj, lw_rain_draw_ring, LV_EVENT_DRAW_MAIN, ring);
    }
    for (unsigned i = 0; i < LW_RAIN_BEADS; ++i) {
        lw_rain_bead_t *bead = &rain->beads[i];
        bead->obj = lw_rain_detail(parent);
        if (!bead->obj) continue;
        lv_obj_set_size(bead->obj, 2, 2);
        lv_obj_set_style_radius(bead->obj, 1, 0);
        lv_obj_set_style_bg_opa(bead->obj, LV_OPA_80, 0);
    }
}

static void lw_v52_rain_motion_unmount(lw_v52_rain_motion_t *rain)
{
    if (!rain->mounted) return;
    for (unsigned i = 0; i < LW_RAIN_RIPPLES; ++i)
        if (rain->rings[i].obj) lv_obj_delete(rain->rings[i].obj);
    for (unsigned i = 0; i < LW_RAIN_BEADS; ++i)
        if (rain->beads[i].obj) lv_obj_delete(rain->beads[i].obj);
    memset(rain, 0, sizeof(*rain));
}

static void lw_rain_clear(lw_v52_rain_motion_t *rain, uint32_t now)
{
    for (unsigned i = 0; i < LW_RAIN_RIPPLES; ++i) {
        rain->rings[i].frame = 0;
        lw_rain_visible(rain->rings[i].obj, false);
    }
    for (unsigned i = 0; i < LW_RAIN_BEADS; ++i) {
        rain->beads[i].start = now + 85u + i * 410u;
        rain->beads[i].interval = 0;
        lw_rain_visible(rain->beads[i].obj, false);
    }
    rain->visible_drips = rain->visible_ripples = 0;
    rain->last_update = now - LW_RAIN_TICK_MS;
    rain->next_ripple_at = now + 120u;
}

static void lw_v52_rain_motion_rebase(lw_v52_rain_motion_t *rain, uint32_t now)
{
    if (rain->mounted && rain->wet) lw_rain_clear(rain, now);
}

static void lw_rain_render_bead(lw_v52_rain_motion_t *rain, unsigned i,
                                uint32_t now, unsigned strength)
{
    /* The measured red umbrella on all four weather plates. Each bead follows
     * the top of one outer rib, hangs from its tip, then falls outside the
     * seating silhouette, fading before passing the bench back. */
    static const lv_point_t path[LW_RAIN_BEADS][7] = {
        {{452,63},{438,69},{422,80},{410,91},{398,104},{385,119},{376,128}},
        {{631,65},{646,72},{661,82},{674,94},{687,107},{700,120},{710,133}}
    };
    lw_rain_bead_t *b = &rain->beads[i];
    if (!b->obj) return;
    const uint32_t age = now - b->start;
    if ((int32_t)age < 0) return;
    if (b->interval == 0) {
        b->slide_ms = (uint16_t)(550u + lw_rain_random(rain) % 480u);
        b->fall_ms = (uint16_t)(375u + lw_rain_random(rain) % 140u);
        b->interval = b->slide_ms + b->fall_ms + 150u +
                       (strength >= 700 ? 380u : 1150u) + lw_rain_random(rain) % 820u;
    }
    if (age >= b->slide_ms + b->fall_ms + 150u) {
        lw_rain_visible(b->obj, false);
        if (age >= b->interval) { b->start = now; b->interval = 0; }
        return;
    }
    int x, y, height = 2;
    lv_opa_t opacity = LV_OPA_80;
    if (age < b->slide_ms) {
        const unsigned index = age * 6u / b->slide_ms;
        const unsigned t = age * 6u % b->slide_ms;
        const lv_point_t a = path[i][index], c = path[i][index + 1];
        x = a.x + (c.x - a.x) * (int)t / b->slide_ms;
        y = a.y + (c.y - a.y) * (int)t / b->slide_ms;
    } else {
        x = path[i][6].x;
        y = path[i][6].y + 1;
        if (age > b->slide_ms + 150u) {
            const unsigned falling = age - b->slide_ms - 150u;
            x += i == 0 ? -1 - (int)(falling * 4u / b->fall_ms) :
                           2 + (int)(falling * 9u / b->fall_ms);
            y += (int)(75u * falling * falling / ((uint32_t)b->fall_ms * b->fall_ms));
            height = 3 + (int)(falling * 5u / b->fall_ms);
            opacity = (lv_opa_t)(220u - falling * 165u / b->fall_ms);
        } else {
            height = 3;
        }
    }
    lv_obj_set_pos(b->obj, x, y);
    lv_obj_set_size(b->obj, 2, height);
    lv_obj_set_style_bg_opa(b->obj, opacity, 0);
    lw_rain_visible(b->obj, true);
    ++rain->visible_drips;
}

static void lw_rain_spawn_ring(lw_v52_rain_motion_t *rain, uint32_t now, unsigned strength)
{
    /* Fixed centers on exposed stone/water; jitter stays inside each puddle.
     * No strikes in front of the pair, bench, flowerpots, or exit controls. */
    static const lv_point_t sites[] = {
        {244,406}, {277,467}, {300,473}, {435,472}, {478,469},
        {580,481}, {715,477}, {749,520}, {801,524}, {551,568}, {386,564}
    };
    const unsigned cap = rain->full ? LW_RAIN_RIPPLES : 2;
    for (unsigned i = 0; i < cap; ++i) {
        lw_rain_ripple_t *r = &rain->rings[i];
        if (r->frame || !r->obj) continue;
        const lv_point_t p = sites[lw_rain_random(rain) % (sizeof(sites)/sizeof(sites[0]))];
        r->x = (uint16_t)(p.x - 6 + lw_rain_random(rain) % 13u);
        r->y = (uint16_t)(p.y - 2 + lw_rain_random(rain) % 5u);
        r->start = now;
        r->life = (uint16_t)(430u + lw_rain_random(rain) % 270u);
        r->frame = 1;
        r->warm = r->x > 650u;
        r->night = rain->night;
        r->authored = rain->full;
        lv_obj_set_pos(r->obj, r->x - LW_RAIN_RING_W / 2, r->y - LW_RAIN_RING_H / 2);
        break;
    }
    rain->next_ripple_at = now + (rain->full ? strength >= 700 ? 185u : 320u : 560u) +
                           lw_rain_random(rain) % 240u;
}

static void lw_v52_rain_motion_update(lw_v52_rain_motion_t *rain, bool wet_visible, bool full,
                                      bool umbrella_present, bool night, unsigned strength, uint32_t now)
{
    if (!rain->mounted) return;
    if (wet_visible != rain->wet || (wet_visible &&
        (umbrella_present != rain->umbrella || night != rain->night || full != rain->full))) {
        lw_rain_clear(rain, now);
        rain->wet = wet_visible;
        rain->umbrella = umbrella_present;
        rain->night = night;
        rain->full = full;
        for (unsigned i = 0; i < LW_RAIN_BEADS; ++i) if (rain->beads[i].obj)
            lv_obj_set_style_bg_color(rain->beads[i].obj,
                lv_color_hex(night ? (i == 0 ? 0xb8d7fe : 0xffd8ae) : 0xdeedfb), 0);
    }
    if (!wet_visible || now - rain->last_update < LW_RAIN_TICK_MS) return;
    rain->last_update = now;
    rain->visible_drips = rain->visible_ripples = 0;
    if ((int32_t)(now - rain->next_ripple_at) >= 0) lw_rain_spawn_ring(rain, now, strength);
    for (unsigned i = 0; i < LW_RAIN_RIPPLES; ++i) {
        lw_rain_ripple_t *r = &rain->rings[i];
        if (!r->frame || !r->obj) continue;
        const uint32_t age = now - r->start;
        if (age >= r->life) {
            r->frame = 0;
            lw_rain_visible(r->obj, false);
            continue;
        }
        r->frame = (uint8_t)(2u + 14u * age / r->life);
        r->alpha = (uint8_t)(150u - 129u * age / r->life);
        lw_rain_visible(r->obj, true);
        lv_obj_invalidate(r->obj);
        ++rain->visible_ripples;
    }
    if (umbrella_present)
        for (unsigned i = 0; i < (full ? LW_RAIN_BEADS : 1); ++i)
            lw_rain_render_bead(rain, i, now, strength);
}
