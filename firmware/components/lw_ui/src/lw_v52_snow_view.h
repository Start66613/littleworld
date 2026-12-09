/* Scene-local snow and cold breaths, with no new frame buffers. SPDX-License-Identifier: MIT */
#pragma once
#include "lvgl.h"

enum { LW_SNOW_FLAKES = 22, LW_SNOW_PUFFS = 4, LW_SNOW_SUBPIXEL = 16 };
typedef struct {
    lv_obj_t *flakes[LW_SNOW_FLAKES], *puffs[LW_SNOW_PUFFS];
    int16_t x[LW_SNOW_FLAKES], y[LW_SNOW_FLAKES]; /* sixteenth-pixel positions */
    uint8_t phase[LW_SNOW_FLAKES];
    uint32_t seed, last, breathe, next_breath;
    bool courtyard, active, exhaling, winter_plate, night;
    unsigned breaths, flakes_visible;
} lw_snow_view_t;

static uint32_t snow_draw(lw_snow_view_t *s)
{
    s->seed = s->seed * UINT32_C(1664525) + UINT32_C(1013904223);
    return s->seed >> 8;
}

static lv_obj_t *snow_dot(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    if (!o) return NULL;
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(0xeaf4ff), 0);
    return o;
}

/* Use the same 22 objects for three depths. Interleaving keeps depth in
 * the first nine objects, which is the low-effects budget. */
static unsigned snow_depth(unsigned i)
{
    return i % 6u == 0 ? 2u : i % 3u == 1 ? 1u : 0u;
}

static int snow_side(bool courtyard, unsigned i)
{
    if (!courtyard) return i % 4u == 0 ? 2 : 1;
    const unsigned depth = snow_depth(i);
    return depth == 2u ? (i % 12u == 0 ? 9 : 8) : depth == 1u ? 6 : 3;
}

static void snow_reset_flake(lw_snow_view_t *s, unsigned i, bool initial)
{
    const int x = s->courtyard ? (int)(snow_draw(s) % 1024u) :
                                 85 + (int)(snow_draw(s) % 103u);
    const int y = initial ? (int)(snow_draw(s) % (s->courtyard ? 600u : 186u)) :
                            -10 - (int)(snow_draw(s) % 28u);
    s->x[i] = (int16_t)(x * LW_SNOW_SUBPIXEL);
    s->y[i] = (int16_t)(y * LW_SNOW_SUBPIXEL);
    s->phase[i] = (uint8_t)(snow_draw(s) % 64u);
}

static void lw_snow_mount(lw_snow_view_t *s, lv_obj_t *parent, bool courtyard)
{
    s->courtyard = courtyard;
    s->seed = lv_tick_get() ^ UINT32_C(0x5e5a1431);
    const unsigned cap = courtyard ? LW_SNOW_FLAKES : 11u;
    for (unsigned i = 0; i < cap; ++i) {
        s->flakes[i] = snow_dot(parent);
        if (!s->flakes[i]) continue;
        const int side = snow_side(courtyard, i);
        lv_obj_set_size(s->flakes[i], side, side);
        if (courtyard) {
            const unsigned depth = snow_depth(i);
            lv_obj_set_style_bg_color(s->flakes[i], lv_color_hex(depth ? 0xf7fcff : 0xe3efff), 0);
            lv_obj_set_style_bg_opa(s->flakes[i], depth == 2u ? LV_OPA_90 : depth ? LV_OPA_80 : LV_OPA_70, 0);
            /* A soft cool rim separates only the nearest flakes from the
             * bright plaster and snow-covered ground, without a blur layer. */
            if (depth == 2u) {
                lv_obj_set_style_border_width(s->flakes[i], 1, 0);
                lv_obj_set_style_border_color(s->flakes[i], lv_color_hex(0xb3cbe3), 0);
                lv_obj_set_style_border_opa(s->flakes[i], LV_OPA_40, 0);
            }
        } else {
            lv_obj_set_style_bg_opa(s->flakes[i], LV_OPA_60, 0);
        }
    }
    if (courtyard) for (unsigned i = 0; i < LW_SNOW_PUFFS; ++i) s->puffs[i] = snow_dot(parent);
}

static void lw_snow_hide(lw_snow_view_t *s)
{
    if (!s->active) return;
    for (unsigned i = 0; i < LW_SNOW_FLAKES; ++i)
        if (s->flakes[i]) lv_obj_add_flag(s->flakes[i], LV_OBJ_FLAG_HIDDEN);
    for (unsigned i = 0; i < LW_SNOW_PUFFS; ++i)
        if (s->puffs[i]) lv_obj_add_flag(s->puffs[i], LV_OBJ_FLAG_HIDDEN);
    s->active = s->exhaling = false;
    s->flakes_visible = 0;
}

static void lw_snow_update(lw_snow_view_t *s, bool enabled, bool full, bool winter_plate,
                           bool night, unsigned wind, uint32_t now)
{
    if (!enabled) { lw_snow_hide(s); return; }
    if (!s->active || s->winter_plate != winter_plate || s->night != night) {
        lw_snow_hide(s);
        s->active = true;
        s->winter_plate = winter_plate; s->night = night;
        for (unsigned i = 0; i < LW_SNOW_FLAKES; ++i) snow_reset_flake(s, i, true);
        s->next_breath = now + 450u + snow_draw(s) % 850u;
    }
    const uint32_t elapsed = now - s->last;
    if (elapsed < 40u) return;
    const int dt = elapsed > 95u ? 95 : (int)elapsed;
    s->last = now;
    const unsigned cap = s->courtyard ? (full ? LW_SNOW_FLAKES : 9u) : (full ? 11u : 5u);
    s->flakes_visible = 0;
    for (unsigned i = 0; i < LW_SNOW_FLAKES; ++i) {
        lv_obj_t *o = s->flakes[i];
        if (!o) continue;
        if (i >= cap) { lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); continue; }
        const unsigned depth = snow_depth(i);
        /* Per-depth speed and smooth, phase-shifted drift rather than a
         * synchronized left/right step. A capped delta skips catch-up after
         * a long frame; positions wrap only once on this bounded step. */
        const unsigned speed = s->courtyard ? 19u + depth * 17u + i % 7u : 15u + i % 5u;
        const unsigned drift = wind > 600u ? 600u : wind;
        const unsigned turn = (unsigned)((now / (19u + i % 11u) + s->phase[i]) % 64u);
        const int sway = (int)(turn < 32u ? turn : 63u - turn) - 16;
        const int wind_px16 = ((int)drift * (s->courtyard ? 2 + (int)depth : 1) / 30);
        s->x[i] += (int16_t)(wind_px16 * dt / 50);
        s->y[i] += (int16_t)((int)speed * dt / 50);
        if (s->y[i] >= (s->courtyard ? 609 : 187) * LW_SNOW_SUBPIXEL)
            snow_reset_flake(s, i, false);
        const int left = s->courtyard ? -24 : 85;
        const int width = s->courtyard ? 1072 : 103;
        if (s->x[i] >= (left + width) * LW_SNOW_SUBPIXEL)
            s->x[i] -= (int16_t)(width * LW_SNOW_SUBPIXEL);
        const int x = s->x[i] / LW_SNOW_SUBPIXEL +
                      sway * (s->courtyard ? 1 + (int)depth : 1) / 3;
        const int y = s->y[i] / LW_SNOW_SUBPIXEL;
        /* Snow is outdoors: fit the actual two glass apertures, including
         * the flake's footprint, and never paint over mullions or curtains. */
        const int side = snow_side(s->courtyard, i);
        const bool masked = !s->courtyard &&
            (s->y[i] < 0 || x + side > 189 || y + side > 187 ||
             (x + side > 119 && x <= 136) ||
             (y + side > 36 && y <= 45) ||
             (y + side > 110 && y <= 121) || x < (y < 92 ? 85 - y / 12 : 75 - (y - 92) / 4));
        if (s->y[i] < 0 || masked) { lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); continue; }
        lv_obj_set_pos(o,x,y);
        lv_obj_remove_flag(o,LV_OBJ_FLAG_HIDDEN);
        ++s->flakes_visible;
    }
    if (!s->courtyard) return;
    if (!s->exhaling && (int32_t)(now - s->next_breath) >= 0) {
        s->exhaling=true; s->breathe=now; ++s->breaths;
        s->next_breath=now+3600u+snow_draw(s)%3400u;
    }
    for (unsigned i=0;i<LW_SNOW_PUFFS;++i) {
        lv_obj_t *o=s->puffs[i]; if (!o) continue;
        unsigned age=now-s->breathe;
        const unsigned lag=(i/2u)*170u+(i%2u)*385u;
        if (!s->exhaling || age<lag || age>=lag+620u || (!full&&i>=2u)) {
            lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN); continue;
        }
        age-=lag;
        const bool girl=(i%2u)!=0;
        const int x=(girl?564:506)+(girl?-1:1)*(3+(int)(age/45u));
        const int y=(girl?243:242)-(int)(age/61u);
        lv_obj_set_pos(o,x,y);
        lv_obj_set_size(o,3+(int)(age/55u),2+(int)(age/117u));
        lv_obj_set_style_bg_opa(o,(lv_opa_t)((620u-age)*118u/620u),0);
        lv_obj_remove_flag(o,LV_OBJ_FLAG_HIDDEN);
    }
    if (s->exhaling && now-s->breathe>1200u) s->exhaling=false;
}
