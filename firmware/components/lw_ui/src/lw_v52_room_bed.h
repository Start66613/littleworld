/* Optional Meowa bed cels with per-frame normals. SPDX-License-Identifier: MIT */
#pragma once

enum { ROOM_BED_HEADER=16, ROOM_BED_FRAMES=16, ROOM_BED_MS=125,
       ROOM_BED_LIMIT=128*104*3, ROOM_BED_ENTRY_X=877,
       ROOM_BED_START_MS=(ROOM_BED_ENTRY_X-805)*18 };

typedef struct {
    unsigned x,y,w,h,attempts;
    uint32_t asked;
    bool ready,invalid;
} room_bed_clip_t;

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    room_bed_clip_t clips[2];
    uint8_t *lit;
    int frame, which;
    unsigned light_key;
    const uint8_t *source;
    bool shown;
} room_bed_t;

static const char *const room_bed_names[]={
    "weather/room-cat-bed-entry.lwbm","weather/room-cat-bed-idle.lwbm"
};

static unsigned room_bed_u16(const uint8_t *p)
{
    return p[0] | ((unsigned)p[1]<<8);
}

static void room_bed_warm_headers(room_bed_t *b, lw_file_cache_t *cache, uint32_t now)
{
    if (!cache) return;
    for (unsigned i=0;i<2;++i) {
        room_bed_clip_t *c=&b->clips[i];
        if (c->ready || c->invalid) continue;
        const uint8_t *p=lw_file_cache_borrow_ready(cache,room_bed_names[i],0,ROOM_BED_HEADER);
        if (p) {
            c->w=room_bed_u16(p+4); c->h=room_bed_u16(p+6);
            c->x=room_bed_u16(p+8); c->y=room_bed_u16(p+10);
            c->ready=memcmp(p,"LCB1",4)==0 && c->w && c->w<=128u && c->h && c->h<=104u &&
                c->x>=805u && c->y>=335u && c->x+c->w<=1008u && c->y+c->h<=472u &&
                room_bed_u16(p+12)==ROOM_BED_FRAMES && room_bed_u16(p+14)==ROOM_BED_MS;
            c->invalid=!c->ready;
            lw_file_cache_unborrow(cache,p);
        } else if (!c->attempts || now-c->asked>=1200u) {
            if (c->attempts>=2) c->invalid=true;
            else if (lw_file_cache_prefetch(cache,room_bed_names[i],0,ROOM_BED_HEADER)) {
                c->asked=now; ++c->attempts;
            }
        }
    }
}

static void room_bed_hide(room_bed_t *b, lw_file_cache_t *cache)
{
    if (b->shown) lv_obj_add_flag(b->object,LV_OBJ_FLAG_HIDDEN);
    if (b->source) lw_file_cache_unborrow(cache,b->source);
    b->source=NULL; b->shown=false; b->frame=-1;
}

static void room_bed_release(room_bed_t *b, lw_file_cache_t *cache)
{
    room_bed_hide(b,cache);
    if (b->image.data) {
        lv_image_set_src(b->object,NULL);
        lv_image_cache_drop(&b->image);
    }
    free(b->lit);
    b->lit=NULL;
}

static bool room_bed_draw(room_bed_t *b, lw_file_cache_t *cache, unsigned which,
                          unsigned frame, const lw_light_scene_t *scene, unsigned key)
{
    const room_bed_clip_t *c=&b->clips[which];
    if (!b->object || !cache || !c->ready || frame>=ROOM_BED_FRAMES) return false;
    const size_t rgb=c->w*c->h*3u, bytes=rgb*2u;
    const size_t off=ROOM_BED_HEADER+frame*bytes;
    const bool same=b->source && b->which==(int)which && b->frame==(int)frame;
    if (same && b->light_key==key) return true;
    const uint8_t *p=same ? b->source : lw_file_cache_borrow_ready(cache,room_bed_names[which],off,bytes);
    if (!p) {
        (void)lw_file_cache_prefetch(cache,room_bed_names[which],off,bytes);
        return b->shown && b->which==(int)which;
    }
    if (!b->lit) b->lit=lw_pixel_alloc(ROOM_BED_LIMIT);
    if (!b->lit || !lw_lighting_rgb565a8(b->lit,p,p+rgb,c->w,c->h,(int)c->x,(int)c->y,false,scene)) {
        if (!same) lw_file_cache_unborrow(cache,p);
        return false;
    }
    if (b->image.data) lv_image_cache_drop(&b->image);
    if (!b->shown || b->which!=(int)which) {
        b->image=lw_pixel_rgb565_image(b->lit,c->w,c->h,true);
        lv_image_set_src(b->object,&b->image);
        lv_obj_set_pos(b->object,(int)c->x,(int)c->y);
        lv_obj_remove_flag(b->object,LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_invalidate(b->object);
    if (b->source && !same) lw_file_cache_unborrow(cache,b->source);
    b->source=p; b->which=(int)which; b->frame=(int)frame;
    b->light_key=key; b->shown=true;
    const unsigned next=which==0 ? frame+1u : (frame+1u)%ROOM_BED_FRAMES;
    if (next<ROOM_BED_FRAMES)
        (void)lw_file_cache_prefetch(cache,room_bed_names[which],ROOM_BED_HEADER+next*bytes,bytes);
    return true;
}
