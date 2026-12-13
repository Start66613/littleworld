/* Scene-local snow and cold breaths, with no new frame buffers. SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v52_effects.h"
#include "lw_v52_snow_atlas.inc"
#include "lw_v52_weather_damage.h"

enum { LW_SNOW_FLAKES = 26, LW_SNOW_PUFFS = 4, LW_SNOW_PATCHES = 6, LW_SNOW_Q = 64, LW_SNOW_STEP_MS = 20 };
typedef struct {
    int32_t x, y;          /* fixed-point screen pixels */
    int16_t vx, vy;        /* fixed-point pixels per second */
    int16_t shown_x, shown_y;
    uint16_t rest_ms, key;
    uint8_t depth, sprite, opacity, tint;
    bool shown;
} lw_snow_particle_t;
typedef struct {
    lv_obj_t *image;
    int16_t x, y;
    uint32_t hit_ms;
    uint8_t grains, opacity, tint;
    bool shown;
} lw_snow_patch_t;
typedef struct {
    lv_obj_t *flakes[LW_SNOW_FLAKES], *puffs[LW_SNOW_PUFFS];
    lw_snow_particle_t particle[LW_SNOW_FLAKES];
    lw_snow_patch_t patch[LW_SNOW_PATCHES];
    uint32_t seed, last, phase_ms, pending_ms, breathe, next_breath;
    bool courtyard, active, exhaling, winter_plate, night, deposit;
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

/* Smooth sampled air eddies. Faster scales are sampled by the close
 * plane; a shared low-frequency field and the real gust keep coherence. */
static int snow_wave(uint32_t phase)
{
    static const int8_t sin_lut[32] = {
        0,12,24,35,45,52,58,62,63,62,58,52,45,35,24,12,
        0,-12,-24,-35,-45,-52,-58,-62,-63,-62,-58,-52,-45,-35,-24,-12,
    };
    const unsigned i = (phase >> 3) & 31u;
    const int a = sin_lut[i], b = sin_lut[(i+1u)&31u], t = (int)(phase&7u);
    return (a*(8-t)+b*t)/8;
}

static unsigned snow_depth(unsigned i)
{
    return i % 7u == 0 ? 2u : i % 3u == 1 ? 1u : 0u;
}

static void snow_spawn(lw_snow_view_t *s, unsigned i, bool initial)
{
    lw_snow_particle_t *p = &s->particle[i];
    const bool yard = s->courtyard;
    const int x = yard ? -12 + (int)(snow_draw(s) % 1048u) : 83 + (int)(snow_draw(s)%107u);
    const int y = initial ? (int)(snow_draw(s) % (yard ? 600u : 183u)) :
                             -6-(int)(snow_draw(s) % (yard ? 135u : 28u));
    p->key = (uint16_t)snow_draw(s);
    p->x = x*LW_SNOW_Q;
    p->y = y*LW_SNOW_Q;
    p->depth = (uint8_t)(yard ? snow_depth(i) : 0u);
    p->vx = 0;
    p->vy = (int16_t)((yard ? 26+(int)p->depth*19+(int)(p->key%15u) : 19+(int)(p->key%10u))*LW_SNOW_Q);
    p->rest_ms = 0;
}

static void lw_snow_mount(lw_snow_view_t *s, lv_obj_t *parent, bool courtyard)
{
    s->courtyard = courtyard;
    if (courtyard) for (unsigned i=0; i<LW_SNOW_PATCHES; ++i) {
        lw_snow_patch_t *patch = &s->patch[i];
        if (!(patch->image = lv_image_create(parent))) continue;
        lv_obj_remove_style_all(patch->image);
        lv_obj_remove_flag(patch->image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(patch->image, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_image_recolor_opa(patch->image, LV_OPA_COVER, 0);
        lv_image_set_src(patch->image, &snow_masks[5u]);
        patch->tint = UINT8_MAX;
    }
    const unsigned cap = courtyard ? LW_SNOW_FLAKES : 11u;
    for (unsigned i=0; i<cap; ++i) {
        lv_obj_t *o = lv_image_create(parent);
        if (!o) continue;
        s->flakes[i] = o;
        s->particle[i].sprite = UINT8_MAX;
        s->particle[i].tint = UINT8_MAX;
        lv_obj_remove_style_all(o);
        lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_image_recolor_opa(o, LV_OPA_COVER, 0);
    }
    if (courtyard) for (unsigned i=0; i<LW_SNOW_PUFFS; ++i) s->puffs[i] = snow_dot(parent);
}

static void lw_snow_hide(lw_snow_view_t *s)
{
    if (!s->active) return;
    for (unsigned i=0; i<LW_SNOW_FLAKES; ++i) {
        if (s->particle[i].shown) lv_obj_add_flag(s->flakes[i], LV_OBJ_FLAG_HIDDEN);
        s->particle[i].shown = false;
    }
    for (unsigned i=0; i<LW_SNOW_PATCHES; ++i) {
        lw_snow_patch_t *patch = &s->patch[i];
        if (patch->shown) lv_obj_add_flag(patch->image, LV_OBJ_FLAG_HIDDEN);
        patch->shown = false;
        patch->grains = 0;
    }
    for (unsigned i=0; i<LW_SNOW_PUFFS; ++i)
        if (s->puffs[i]) lv_obj_add_flag(s->puffs[i], LV_OBJ_FLAG_HIDDEN);
    s->active = s->exhaling = false;
    s->flakes_visible = 0;
}

/* Winter plate screen-space proxy: conservative inner silhouettes so we
 * don't hide flakes in open slat gaps or outside the stone posts. Middle
 * and near flakes remain in front of the bench; near flakes also stay in
 * front of the foreground walls. Other backdrops have unknown geometry. */
static bool snow_behind_prop(unsigned depth, int x, int y, int size)
{
    const int right = x+size, bottom = y+size;
    if (depth < 2u && (
        (x>=63 && right<=143 && y>424 && bottom<551) ||
        (x>=877 && right<=957 && y>460 && bottom<591)))
        return true;

    return depth == 0u && (
        (((x>=374 && right<=420) || (x>=653 && right<=714)) &&
            ((y>=231 && bottom<=258) || (y>=267 && bottom<=299))) ||
        (x>=363 && right<=728 && y>=312 && bottom<=329));
}

static bool snow_sheltered_stone(int x, int y)
{
    return (x>=194 && x<=310 && y>=437 && y<=555) ||
           (x>=740 && x<=845 && y>=439 && y<=568);
}

static void snow_mark(lw_snow_view_t *s, int x, int y)
{
    lw_snow_patch_t *free_slot = NULL;
    for (unsigned i=0; i<LW_SNOW_PATCHES; ++i) {
        lw_snow_patch_t *patch = &s->patch[i];
        if (!patch->image) continue;
        if (!patch->grains) {
            if (!free_slot) free_slot = patch;
            continue;
        }
        if (patch->x-x>=-7 && patch->x-x<=7 && patch->y-y>=-5 && patch->y-y<=5) {
            if (patch->grains<3u) ++patch->grains;
            patch->hit_ms=s->phase_ms;
            return;
        }
    }
    if (!free_slot) return; /* Missed deposits never expand the pool. */
    free_slot->x=(int16_t)x;
    free_slot->y=(int16_t)y;
    free_slot->grains=1;
    free_slot->hit_ms=s->phase_ms;
    lv_obj_set_pos(free_slot->image,x-3,y-3);
}

static void snow_render_patches(lw_snow_view_t *s)
{
    if (!s->courtyard) return;
    for (unsigned i=0; i<LW_SNOW_PATCHES; ++i) {
        lw_snow_patch_t *patch=&s->patch[i];
        const uint32_t age=s->phase_ms-patch->hit_ms;
        if (!s->deposit || !patch->grains || age>=11000u) {
            if (patch->shown) lv_obj_add_flag(patch->image, LV_OBJ_FLAG_HIDDEN);
            patch->shown=false;
            patch->grains=0;
            continue;
        }
        const unsigned peak=47u+18u*patch->grains;
        unsigned opacity=age<500u ? peak*age/500u :
                            age<=4600u ? peak : peak*(11000u-age)/6400u;
        opacity &= ~7u;
        if (patch->tint!=(unsigned)s->night) {
            patch->tint=(uint8_t)s->night;
            lv_obj_set_style_image_recolor(patch->image,lv_color_hex(s->night ? 0xc4d9f4 : 0xf8faff),0);
        }
        if (patch->opacity != opacity) {
            patch->opacity=(uint8_t)opacity;
            lv_obj_set_style_image_opa(patch->image,(lv_opa_t)opacity,0);
        }
        if (!patch->shown && opacity) {
            lv_obj_remove_flag(patch->image, LV_OBJ_FLAG_HIDDEN);
            patch->shown=true;
        }
    }
}

static void snow_step(lw_snow_view_t *s, unsigned i, int air)
{
    lw_snow_particle_t *p = &s->particle[i];
    const int depth = p->depth, x = p->x/LW_SNOW_Q, y = p->y/LW_SNOW_Q;
    if (p->rest_ms) {
        p->rest_ms = (uint16_t)(p->rest_ms + LW_SNOW_STEP_MS);
        if (p->rest_ms >= 460u) snow_spawn(s, i, false);
        return;
    }
    const int wx = snow_wave(s->phase_ms/14u+(unsigned)((x+24)*2+(y+144))/10u);
    const int flutter = snow_wave(s->phase_ms/(6u+p->key%9u)+p->key);
    const int lift = snow_wave(s->phase_ms/(11u+p->key%6u)+p->key/7u);
    const int shear = s->courtyard ? (wx*(7+depth*2)+flutter*(8+depth*3)) :
                                     (wx*3+flutter*4);
    /* Larger flakes in the near plane cross more screen space. Inertia
     * blends gust, alternating lee-side eddies and individual drag. */
    int tx = (air*(s->courtyard ? 3+depth : 2)*LW_SNOW_Q)/5+shear;
    const int ty = (s->courtyard ? 26+depth*19+(int)(p->key%15u) : 19+(int)(p->key%10u)) *
                   LW_SNOW_Q+lift*(4+depth*2);
    if (s->courtyard && x<310 && y>120 && y<320) tx=tx*3/4; /* wall lee */
    p->vx = (int16_t)(p->vx+(tx-p->vx)/(5+depth));
    p->vy = (int16_t)(p->vy+(ty-p->vy)/7);
    p->x += p->vx/(1000/LW_SNOW_STEP_MS);
    p->y += p->vy/(1000/LW_SNOW_STEP_MS);

    /* Stone plane projected per layer. Sheltered corners can retain a
     * few grains independently; the rest stop and fade at first contact. */
    if (s->courtyard && s->winter_plate && x>192 && x<846) {
        const int floor_y = 432+depth*49+(int)(p->key%36u);
        if (y <= floor_y && p->y >= floor_y*LW_SNOW_Q) {
            const int hit_x=p->x/LW_SNOW_Q;
            const bool shelter=s->deposit && snow_sheltered_stone(hit_x,floor_y);
            if (shelter || p->key%3u == 0u) {
                p->y=floor_y*LW_SNOW_Q;
                p->rest_ms=1;
                if (shelter) snow_mark(s,hit_x,floor_y);
            }
        }
    }
    if (p->y >= (s->courtyard ? 610 : 190)*LW_SNOW_Q) snow_spawn(s,i,false);
    const int left = s->courtyard ? -25 : 79, width = s->courtyard ? 1074 : 115;
    if (p->x >= (left+width)*LW_SNOW_Q) p->x -= width*LW_SNOW_Q;
    else if (p->x < left*LW_SNOW_Q) p->x += width*LW_SNOW_Q;
}

static void snow_render(lw_snow_view_t *s, unsigned i, unsigned cap)
{
    lw_snow_particle_t *p = &s->particle[i];
    lv_obj_t *o = s->flakes[i];
    if (!o) return;
    const int size = p->depth == 2u ? 10 : 4+2*p->depth;
    const int x = p->x/LW_SNOW_Q-size/2, y = p->y/LW_SNOW_Q-size/2;
    const bool masked = s->courtyard ? (x>=1024 || x+size<=0 || y>=600) :
        (y<0 || y+size>187 || x+size>189 || (x+size>119 && x<=136) ||
         (y+size>36 && y<=45) || (y+size>110 && y<=121) ||
         x < (y<92 ? 85-y/12 : 75-(y-92)/4));
    if (i>=cap || y+size<=0 || masked ||
        (s->courtyard && s->winter_plate && !p->rest_ms && snow_behind_prop(p->depth,x,y,size))) {
        if (p->shown) lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);
        p->shown=false;
        return;
    }

    const unsigned cycle = s->phase_ms/(150u+p->key%110u)+p->key/15u;
    const unsigned sprite = p->depth*4u+(p->rest_ms ? 1u : cycle%4u);
    if (p->sprite != sprite) {
        p->sprite = (uint8_t)sprite;
        lv_image_set_src(o,&snow_masks[sprite]);
    }
    /* Warm snow under the real courtyard lamp, cooler outside its pool.
     * Subtle brightness varies by orientation instead of a flashing rim. */
    const unsigned tint = !s->night ? 0u :
        (s->courtyard && x>725 && x<846 && y>65 && y<252) ? 2u : 1u;
    if (p->tint != tint) {
        static const uint32_t colors[] = {0xf2f8ff,0xdceaff,0xffddab};
        p->tint = (uint8_t)tint;
        lv_obj_set_style_image_recolor(o,lv_color_hex(colors[tint]),0);
    }
    unsigned opacity = s->courtyard ? 166u+22u*p->depth+(p->key%21u)+(cycle%4u)*5u : 144u;
    if (p->rest_ms) opacity = opacity*(460u-p->rest_ms)/650u;
    if (y<9 && s->courtyard) opacity=opacity*(unsigned)(y+size)/((unsigned)size+9u);
    opacity &= ~7u;
    if (p->opacity != opacity) {
        p->opacity = (uint8_t)opacity;
        lv_obj_set_style_image_opa(o,(lv_opa_t)opacity,0);
    }
    if (!p->shown || p->shown_x != x || p->shown_y != y) {
        lv_obj_set_pos(o,x,y);
        p->shown_x=(int16_t)x;
        p->shown_y=(int16_t)y;
    }
    if (!p->shown) lv_obj_remove_flag(o,LV_OBJ_FLAG_HIDDEN);
    p->shown=true;
    ++s->flakes_visible;
}

static void snow_prepare_damage(lw_snow_view_t *s)
{
    lw_weather_damage_t d={0};
    unsigned goal=LW_DAMAGE_GOAL;
    for (unsigned i=0;i<LW_SNOW_FLAKES;++i) {
        const lw_snow_particle_t *p=s->particle+i;
        const int half=p->depth==2u?5:2+p->depth;
        const int x=p->x/LW_SNOW_Q-half, y=p->y/LW_SNOW_Q-half;
        /* New flakes have no previous rectangle. On visible arrivals or
         * teleports leave two extra slots for the old/new edge footprints.
         * Keep the ordinary snow budget on all other updates. */
        if (!p->shown) {
            const int size=2*half;
            if (x<1024 && x+size>0 && y<600 && y+size>0 &&
                (!s->winter_plate || p->rest_ms || !snow_behind_prop(p->depth,x,y,size)))
                goal=LW_DAMAGE_GOAL-2u;
            continue;
        }
        const int dx=x-p->shown_x, dy=y-p->shown_y;
        if (dx>32 || dx< -32 || dy>100 || dy< -32) goal=LW_DAMAGE_GOAL-2u;
        lw_damage_move(&d,s->flakes[i],dx,dy);
    }
    lw_damage_prepare_to(&d,goal);
}

static void lw_snow_update(lw_snow_view_t *s, bool enabled, bool full, bool winter_plate,
                           bool night, unsigned gust, uint32_t now)
{
    if (!enabled) { lw_snow_hide(s); return; }
    if (!s->active) {
        s->active = true;
        s->seed = s->courtyard ? UINT32_C(0xb2240761) : UINT32_C(0x5e5a1431);
        s->phase_ms = s->pending_ms = 0;
        s->last = now-40u;
        for (unsigned i=0; i<LW_SNOW_FLAKES; ++i) snow_spawn(s,i,true);
        s->next_breath = now+450u+snow_draw(s)%850u;
    }
    /* Asset arrival and lighting changes don't restart an ongoing fall. */
    s->winter_plate = winter_plate;
    s->night = night;
    s->deposit = full && winter_plate && s->courtyard;
    uint32_t elapsed = now-s->last;
    if (elapsed<40u) return;
    if (elapsed>100u) elapsed=100u;
    s->last = now;
    const unsigned cap = s->courtyard ? (full ? LW_SNOW_FLAKES : 9u) : (full ? 11u : 5u);
    const lw_env_state_t *env = lw_v52_environment();
    const unsigned base = env ? env->wind_speed : 0u;
    /* Treat screen-right as east: meteorological bearings name where the
     * wind comes FROM, and north/south wind has little x component. Unknown
     * bearings retain a light rightward prevailing wind in this painting.
     * Use the same weather and gust strength as the foliage. */
    const int projection = env && env->wind_dir_deg != LW_ENV_DIR_UNKNOWN ?
        -snow_wave((uint32_t)env->wind_dir_deg*256u/360u) : 50;
    const int air = 3+projection*((int)(base/34u)+(int)(gust/5u)+3)/63;
    s->pending_ms += elapsed;
    while (s->pending_ms>=LW_SNOW_STEP_MS) {
        s->phase_ms += LW_SNOW_STEP_MS;
        s->pending_ms -= LW_SNOW_STEP_MS;
        for (unsigned i=0; i<cap; ++i) snow_step(s,i,air);
    }
    if (s->courtyard && full) snow_prepare_damage(s);
    snow_render_patches(s);
    s->flakes_visible = 0;
    for (unsigned i=0; i<LW_SNOW_FLAKES; ++i) snow_render(s,i,cap);
    if (!s->courtyard) return;
    if (!s->exhaling && (int32_t)(now - s->next_breath) >= 0) {
        s->exhaling=true; s->breathe=now; ++s->breaths;
        s->next_breath=now+3600u+snow_draw(s)%3400u;
    }
    /* The four exhaled puffs can enqueue a dozen tiny invalidations:
     * movement, diameter and opacity. Their whole path is bounded by
     * x = [509,574], y = [232,250] in scene space. Predeclare a local
     * envelope; LVGL still handles any future out-of-envelope movement. */
    if (full && s->exhaling && s->puffs[0]) {
        lv_obj_t *parent = lv_obj_get_parent(s->puffs[0]);
        if (parent) {
            lv_area_t layer;
            lv_obj_get_coords(parent, &layer);
            const lv_area_t cloud = {layer.x1 + 508, layer.y1 + 231,
                                     layer.x1 + 575, layer.y1 + 251};
            lv_obj_invalidate_area(parent, &cloud);
        }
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
