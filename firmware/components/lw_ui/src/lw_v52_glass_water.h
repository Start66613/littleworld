/* Bounded fixed-step rain on the actual Little World glass panes.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lw_pixel_utils.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <string.h>

enum { GLASS_PANES = 8, GLASS_BEADS = 38, GLASS_TRACKS = 95, GLASS_DELAY = 34 };
typedef struct { int x, y, w, h; } rain_pane_t;
static const rain_pane_t rain_panes[GLASS_PANES] = {
    {82,  0, 38,36}, {137,  0, 56,36},
    {69, 45, 52,67}, {137, 45, 66,67},
    {42,120, 78,72}, {137,120, 86,73},
    {84,199, 36,39}, {137,199, 84,45},
};

typedef struct {
    int32_t x, y; /* Q8 absolute pixel position. */
    int16_t vy, last_y;
    uint8_t pane, mass, stick, phase;
    uint16_t age;
} glass_bead_t;

typedef struct {
    int16_t x, y;
    uint8_t pane, life, length, width;
} glass_track_t;

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    uint8_t *pixels;
    bool touched;
} glass_tile_t;

typedef struct {
    glass_tile_t tile[GLASS_PANES];
    glass_bead_t beads[GLASS_BEADS];
    glass_track_t tracks[GLASS_TRACKS];
    uint32_t seed, clock;
    uint16_t ticks;
    unsigned steps, merges, glides, bead_count, streak_count, right_count;
    unsigned next_birth, track_cursor;
    bool wet, open, ready, allocation_failed;
} glass_water_t;

static unsigned gw_random(glass_water_t *g)
{
    uint32_t x = g->seed ? g->seed : UINT32_C(0xea57a091);
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return g->seed = x;
}

static bool gw_inside(unsigned pane, int x, int y)
{
    const rain_pane_t b = rain_panes[pane];
    if (x < b.x || y < b.y || x >= b.x + b.w || y >= b.y + b.h) return false;
    /* Piecewise edges at the original curtains and foreground leaves. */
    if (pane == 0) return x >= 86 - y / 11;
    if (pane == 2) return x >= 83 - (y - 45) / 5;
    if (pane == 3) return x < 193 + (y - 45) / 9;
    if (pane == 4) {
        const int edge = y < 177 ? 69 - (y - 120) / 2 : 67 + (y - 177) * 3 / 2;
        return x >= edge;
    }
    if (pane == 5) return x < 203 + (y - 120) / 4;
    if (pane == 6) return x >= 87 + (y - 199) * 3 / 4;
    if (pane == 7) return x < 222 - (y - 199) * 6 / 5;
    return true;
}

static void gw_mount(glass_water_t *g, lv_obj_t *parent)
{
    g->seed = lv_tick_get() ^ UINT32_C(0x9da75eed);
    for (unsigned i = 0; i < GLASS_PANES; ++i) {
        glass_tile_t *t = &g->tile[i];
        t->object = lv_image_create(parent);
        if (!t->object) continue;
        lv_obj_remove_flag(t->object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(t->object, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(t->object, rain_panes[i].x, rain_panes[i].y);
        lv_image_set_antialias(t->object, false);
    }
}

static void gw_release(glass_water_t *g)
{
    for (unsigned i = 0; i < GLASS_PANES; ++i) {
        glass_tile_t *t = &g->tile[i];
        if (!t->pixels) continue;
        lv_image_set_src(t->object, NULL);
        lv_image_cache_drop(&t->image);
        free(t->pixels);
        t->pixels = NULL;
        if (t->object) lv_obj_add_flag(t->object, LV_OBJ_FLAG_HIDDEN);
    }
    g->ready = false;
}

static bool gw_allocate(glass_water_t *g)
{
    if (g->ready) return true;
    if (g->allocation_failed) return false;
    for (unsigned i = 0; i < GLASS_PANES; ++i) {
        glass_tile_t *t = &g->tile[i];
        const rain_pane_t p = rain_panes[i];
        t->pixels = t->object ? lw_pixel_alloc((size_t)p.w * p.h * 3u) : NULL;
        if (!t->pixels) {
            gw_release(g);
            g->allocation_failed = true;
            return false;
        }
        t->image = lw_pixel_rgb565_image(t->pixels, p.w, p.h, true);
    }
    g->ready = true;
    return true;
}

static void gw_hide(glass_water_t *g)
{
    if (!g->wet) return;
    for (unsigned i = 0; i < GLASS_PANES; ++i)
        if (g->tile[i].object) lv_obj_add_flag(g->tile[i].object, LV_OBJ_FLAG_HIDDEN);
    memset(g->beads, 0, sizeof(g->beads));
    memset(g->tracks, 0, sizeof(g->tracks));
    g->wet = false;
    g->bead_count = g->streak_count = g->right_count = 0;
}

static unsigned gw_size(const glass_bead_t *b)
{
    return b->mass < 10 ? 1u : b->mass < 20 ? 2u : b->mass < 35 ? 3u : 4u;
}

static void gw_birth(glass_water_t *g, unsigned limit)
{
    unsigned index = limit;
    for (unsigned i = 0; i < limit; ++i)
        if (!g->beads[i].mass) { index = i; break; }
    if (index == limit) return;
    for (unsigned retry = 0; retry < 10; ++retry) {
        const unsigned pane = gw_random(g) % GLASS_PANES;
        if (g->open && (pane & 1u)) continue;
        const rain_pane_t p = rain_panes[pane];
        int x = p.x + 2 + (int)(gw_random(g) % (unsigned)(p.w - 4));
        int y = p.y + 3 + (int)(gw_random(g) % (unsigned)(p.h - 9));
        /* Preferential wetting: some new droplets strike next to a drop
         * already on the pane, creating real intersections and merges. */
        if (gw_random(g) % 3u == 0) {
            const glass_bead_t *n = &g->beads[gw_random(g) % limit];
            if (n->mass && n->pane == pane) {
                x = (int)(n->x >> 8) + (int)(gw_random(g) % 5u) - 2;
                y = (int)(n->y >> 8) - 3;
            }
        }
        if (!gw_inside(pane,x,y)) continue;
        g->beads[index] = (glass_bead_t){.x=x*256,.y=y*256,.last_y=(int16_t)y,
            .pane=(uint8_t)pane,.mass=(uint8_t)(4u+gw_random(g)%19u),
            .stick=(uint8_t)(12u+gw_random(g)%15u),.phase=(uint8_t)gw_random(g)};
        return;
    }
}

static void gw_tick(glass_water_t *g, unsigned rain, bool full)
{
    const unsigned limit = full ? GLASS_BEADS : 20u;
    if (g->ticks >= g->next_birth) {
        gw_birth(g, limit);
        if (full && rain > 650u) gw_birth(g, limit);
        g->next_birth = g->ticks + (full ? 2u : 4u) + gw_random(g) % 3u;
    }
    /* ticks is kept in a bounded window solely for the birth scheduler. */
    if (g->ticks >= 30000u) g->ticks = g->next_birth = 0;
    ++g->ticks;
    for (unsigned i = 0; i < GLASS_TRACKS; ++i) if (g->tracks[i].life) --g->tracks[i].life;
    for (unsigned i = 0; i < limit; ++i) {
        glass_bead_t *a = &g->beads[i];
        if (!a->mass) continue;
        if (g->open && (a->pane & 1u)) { a->mass = 0; continue; }
        for (unsigned j = i + 1; j < limit; ++j) {
            glass_bead_t *b = &g->beads[j];
            if (!b->mass || a->pane != b->pane) continue;
            const int dx = (int)((a->x - b->x) / 256);
            const int dy = (int)((a->y - b->y) / 256);
            const int reach = (int)(gw_size(a) + gw_size(b));
            if (dx*dx + dy*dy*2 > reach*reach) continue;
            unsigned sum = a->mass + b->mass;
            a->x = (int32_t)((a->x*a->mass + b->x*b->mass) / (int32_t)sum);
            a->y = a->y > b->y ? a->y : b->y;
            a->vy = a->vy > b->vy ? a->vy : b->vy;
            a->mass = (uint8_t)(sum > 48u ? 48u : sum);
            b->mass = 0;
            ++g->merges;
        }
        ++a->age;
        const bool loose = a->mass >= a->stick || (a->mass >= 10 && a->age > 57u + a->phase % 70u);
        if (loose) {
            const int capped = 315 + a->mass * 14;
            int v = a->vy + 8 + a->mass / 2;
            a->vy = (int16_t)(v > capped ? capped : v);
            a->y += a->vy;
            a->x += (a->phase & 1u ? 1 : -1) * (a->vy / 22);
            ++g->glides;
        }
        const int x = (int)(a->x >> 8), y = (int)(a->y >> 8);
        if (!gw_inside(a->pane, x, y) || a->age > 260u) { a->mass = 0; continue; }
        const int length = y - a->last_y;
        if (loose && length >= 3) {
            glass_track_t *t = &g->tracks[g->track_cursor++ % GLASS_TRACKS];
            *t = (glass_track_t){.x=(int16_t)x,.y=(int16_t)(y - 1),.pane=a->pane,
                                 .life=(uint8_t)(58 + a->phase%40),.length=(uint8_t)length,
                                 .width=(uint8_t)(a->mass >= 26u ? 2u : 1u)};
            a->last_y = (int16_t)y;
        }
    }
    if (!full) for (unsigned i = limit; i < GLASS_BEADS; ++i) g->beads[i].mass = 0;
}

static uint16_t gw_mix(uint16_t a, uint16_t b, unsigned w)
{
    const unsigned q = 16u - w;
    return (uint16_t)((((a>>11)*q+(b>>11)*w)/16 << 11) |
                     (((a>>5&63)*q+(b>>5&63)*w)/16 << 5) |
                     (((a&31)*q+(b&31)*w)/16));
}

static void gw_put(glass_water_t *g, unsigned pane, int x, int y, uint16_t c, unsigned alpha)
{
    if (!gw_inside(pane,x,y)) return;
    glass_tile_t *t=&g->tile[pane];
    const rain_pane_t b=rain_panes[pane];
    const unsigned cap=(unsigned)(b.w*b.h);
    const unsigned offset=(unsigned)((y-b.y)*b.w+x-b.x);
    uint8_t *a=t->pixels+cap*2u+offset;
    if (*a > alpha) return;
    *a=(uint8_t)alpha;
    ((uint16_t*)t->pixels)[offset]=c;
    t->touched=true;
}

static void gw_draw(glass_water_t *g, const lv_image_dsc_t *source, bool night)
{
    const uint16_t *scene=(const uint16_t *)source->data;
    const unsigned stride=source->header.stride/2u;
    const uint16_t highlight=night ? 0xb69f : 0xef9f;
    g->bead_count=g->streak_count=g->right_count=0;
    for (unsigned i=0;i<GLASS_PANES;++i) {
        glass_tile_t *t=&g->tile[i];
        unsigned n=(unsigned)(rain_panes[i].w*rain_panes[i].h);
        memset(t->pixels+n*2u,0,n);
        t->touched=false;
    }
    for (unsigned i=0;i<GLASS_TRACKS;++i) {
        const glass_track_t *t=&g->tracks[i];
        if (!t->life || (g->open&&(t->pane&1u))) continue;
        ++g->streak_count;
        for (unsigned j=0;j<t->length;++j) {
            const int y=t->y-(int)j;
            if (!gw_inside(t->pane,t->x,y)) continue;
            const uint16_t original=scene[(unsigned)y*stride+(unsigned)t->x];
            gw_put(g,t->pane,t->x,y,gw_mix(original,highlight,5),18u+t->life);
            if (t->width>1)
                gw_put(g,t->pane,t->x+1,y,gw_mix(original,0x08c5,5),10u+t->life/3u);
        }
    }
    for (unsigned i=0;i<GLASS_BEADS;++i) {
        const glass_bead_t *b=&g->beads[i];
        if (!b->mass || (g->open&&(b->pane&1u))) continue;
        ++g->bead_count; if (b->pane&1u) ++g->right_count;
        const int cx=(int)(b->x>>8), cy=(int)(b->y>>8);
        const int rx=(int)gw_size(b), ry=rx+(b->vy>=280?1:0);
        const int ellipse=(rx+1)*(rx+1)*(ry+1)*(ry+1);
        for (int y=-ry;y<=ry;++y) for (int x=-rx;x<=rx;++x) {
            const int d=x*x*(ry+1)*(ry+1)+y*y*(rx+1)*(rx+1);
            if (d>=ellipse) continue;
            const int sx=cx-x*2+(x>=0?-1:1), sy=cy-y*2+1;
            const rain_pane_t p=rain_panes[b->pane];
            const unsigned tx=(unsigned)(sx<p.x?p.x:sx>=p.x+p.w?p.x+p.w-1:sx);
            const unsigned ty=(unsigned)(sy<p.y?p.y:sy>=p.y+p.h?p.y+p.h-1:sy);
            uint16_t refracted=scene[ty*stride+tx];
            unsigned opa=128;
            if (d*3>=ellipse*2) { refracted=gw_mix(refracted,x+y>0?0x08c5:highlight,8); opa=155; }
            if ((x==-rx/2 && y==-ry/2) || (rx==1 && x==0 && y==-1)) {
                refracted=gw_mix(refracted,highlight,13); opa=225;
            }
            gw_put(g,b->pane,cx+x,cy+y,refracted,opa);
        }
    }
    for (unsigned i=0;i<GLASS_PANES;++i) {
        glass_tile_t *t=&g->tile[i];
        if (!t->touched) { lv_obj_add_flag(t->object,LV_OBJ_FLAG_HIDDEN); continue; }
        if (!lv_image_get_src(t->object)) lv_image_set_src(t->object,&t->image);
        lv_image_cache_drop(&t->image);
        lv_obj_remove_flag(t->object,LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(t->object);
    }
}

/* No SD I/O per frame. Advance at most one step per UI callback and
 * retain the sub-step phase; never replay a long render/display pause. */
static bool gw_update(glass_water_t *g, const lv_image_dsc_t *source, bool wet, bool open,
                      bool night, bool full, unsigned rain, uint32_t now)
{
    if (!wet || !source || !source->data || source->header.cf!=LV_COLOR_FORMAT_RGB565 ||
        source->header.w<225u || source->header.h<245u) { gw_hide(g); return false; }
    if (!gw_allocate(g)) return false;
    if (!g->wet) {
        g->wet=true; g->open=open; g->clock=now-GLASS_DELAY;
        g->ticks=g->next_birth=0;
        for (unsigned i=0;i<(full?15u:9u);++i) gw_birth(g,full?GLASS_BEADS:20);
    }
    if (g->open!=open) {
        g->open=open;
        for (unsigned i=0;i<GLASS_TRACKS;++i) if (g->tracks[i].pane&1u) g->tracks[i].life=0;
        g->clock=now-GLASS_DELAY;
    }
    const uint32_t elapsed=now-g->clock;
    if (elapsed<GLASS_DELAY) return true;
    g->clock=elapsed>GLASS_DELAY*2u ? now : g->clock+GLASS_DELAY;
    gw_tick(g,rain,full);
    gw_draw(g,source,night);
    ++g->steps;
    return true;
}
