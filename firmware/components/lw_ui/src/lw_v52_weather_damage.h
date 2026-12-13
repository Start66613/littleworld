/* Bound the number of LVGL invalid areas for dense courtyard precipitation.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lvgl.h"

/* The pinned renderer queues just 32 independent areas before promoting
 * the refresh to the full screen. Moving one small widget requests both
 * its old and new extent. Tell LVGL about their union BEFORE changing its
 * style or position, so its normal containment test can discard duplicates.
 * Never disable invalidation. Unpredicted jumps still redraw normally. */
enum { LW_DAMAGE_SLOTS=26, LW_DAMAGE_GOAL=16 };
typedef struct {
    lv_area_t box[LW_DAMAGE_SLOTS];
    unsigned count;
    lv_obj_t *parent;
} lw_weather_damage_t;

static inline lv_area_t lw_damage_union(lv_area_t a,lv_area_t b)
{
    return (lv_area_t){a.x1<b.x1?a.x1:b.x1,a.y1<b.y1?a.y1:b.y1,
                       a.x2>b.x2?a.x2:b.x2,a.y2>b.y2?a.y2:b.y2};
}

static inline int lw_damage_pixels(lv_area_t a)
{
    return (a.x2-a.x1+1)*(a.y2-a.y1+1);
}

static void lw_damage_move(lw_weather_damage_t *d,lv_obj_t *obj,int dx,int dy)
{
    if (!obj || (!dx && !dy) || dx>32 || dx< -32 || dy>100 || dy< -32 ||
        d->count>=LW_DAMAGE_SLOTS) return; /* Offscreen wraps aren't local. */
    lv_area_t a;
    lv_obj_get_coords(obj,&a);
    if (a.x1>a.x2 || a.y1>a.y2) return;
    if (!d->parent) d->parent=lv_obj_get_parent(obj);
    if (dx<0) a.x1+=dx; else a.x2+=dx;
    if (dy<0) a.y1+=dy; else a.y2+=dy;
    d->box[d->count++]=a;
}

static void lw_damage_prepare_to(lw_weather_damage_t *d, unsigned goal)
{
    /* A wave of wraps can expose formerly hidden drops in the same tick. */
    if (!d->parent || d->count == 0u) return;
    /* Leave slots for gusts, breathing, shadows, animals and other layers.
     * Merge only a handful of neighbouring boxes, at minimum area cost. */
    while (d->count>goal) {
        int best=11000;
        unsigned ai=0,bi=0;
        for (unsigned i=0;i+1<d->count;++i) for (unsigned j=i+1;j<d->count;++j) {
            const lv_area_t a=d->box[i],b=d->box[j];
            const int cost=lw_damage_pixels(lw_damage_union(a,b))-lw_damage_pixels(a)-lw_damage_pixels(b);
            if (cost<best) {best=cost;ai=i;bi=j;}
        }
        if (ai==bi) break;
        d->box[ai]=lw_damage_union(d->box[ai],d->box[bi]);
        d->box[bi]=d->box[--d->count];
    }
    for (unsigned i=0;i<d->count;++i) lv_obj_invalidate_area(d->parent,d->box+i);
}

static void lw_damage_prepare(lw_weather_damage_t *d)
{
    lw_damage_prepare_to(d, LW_DAMAGE_GOAL);
}
