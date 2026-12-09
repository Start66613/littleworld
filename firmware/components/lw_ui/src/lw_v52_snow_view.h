/* Scene-local snow and cold breaths, with no new frame buffers. SPDX-License-Identifier: MIT */
#pragma once
#include "lvgl.h"

enum { LW_SNOW_FLAKES = 22, LW_SNOW_PUFFS = 4 };
typedef struct {
    lv_obj_t *flakes[LW_SNOW_FLAKES], *puffs[LW_SNOW_PUFFS];
    int16_t x[LW_SNOW_FLAKES], y[LW_SNOW_FLAKES];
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

static void snow_reset_flake(lw_snow_view_t *s, unsigned i, bool initial)
{
    s->x[i] = (int16_t)(s->courtyard ? snow_draw(s) % 1022u : 85u + snow_draw(s) % 103u);
    s->y[i] = initial ? (int16_t)(snow_draw(s) % (s->courtyard ? 510u : 175u)) :
               (int16_t)(-(int)(snow_draw(s) % 22u));
}

static void lw_snow_mount(lw_snow_view_t *s, lv_obj_t *parent, bool courtyard)
{
    s->courtyard = courtyard;
    s->seed = lv_tick_get() ^ UINT32_C(0x5e5a1431);
    const unsigned cap = courtyard ? LW_SNOW_FLAKES : 11u;
    for (unsigned i = 0; i < cap; ++i) {
        s->flakes[i] = snow_dot(parent);
        if (!s->flakes[i]) continue;
        const int side = i % 7u == 0 ? 3 : i % 3u == 0 ? 2 : 1;
        lv_obj_set_size(s->flakes[i], side, side);
        lv_obj_set_style_bg_opa(s->flakes[i], side >= 3 ? LV_OPA_80 : LV_OPA_60, 0);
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
    if (now - s->last < 50u) return;
    s->last = now;
    const unsigned cap = s->courtyard ? (full ? LW_SNOW_FLAKES : 9u) : (full ? 11u : 5u);
    s->flakes_visible = 0;
    for (unsigned i = 0; i < LW_SNOW_FLAKES; ++i) {
        lv_obj_t *o = s->flakes[i];
        if (!o) continue;
        if (i >= cap) { lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); continue; }
        s->y[i] += (int16_t)(1u + i % 4u);
        s->x[i] += (int16_t)((int)((now / (350u + 29u*i) + i) % 3u) - 1 + (int)(wind / 160u));
        if (s->y[i] >= (s->courtyard ? 574 : 187)) snow_reset_flake(s, i, false);
        if (s->courtyard) {
            if (s->x[i] < 0) s->x[i] += 1022;
            if (s->x[i] >= 1022) s->x[i] -= 1022;
        } else {
            if (s->x[i] < 85) s->x[i] += 103;
            if (s->x[i] >= 188) s->x[i] -= 103;
        }
        const int x = s->x[i], y = s->y[i];
        /* Snow is outdoors: fit the actual two glass apertures and never
         * draw through the wooden mullion/rails or over the curtains. */
        const bool masked = !s->courtyard &&
            (y < 0 || (x >= 119 && x <= 136) || (y >= 36 && y <= 45) ||
             (y >= 110 && y <= 121) || x < (y < 92 ? 85 - y / 12 : 75 - (y - 92) / 4));
        if (y < 0 || masked) { lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); continue; }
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
