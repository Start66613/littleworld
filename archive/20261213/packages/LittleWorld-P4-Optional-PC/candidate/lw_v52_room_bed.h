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
    uint8_t wake_state;
    uint32_t wake_nap;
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

/* Optional wake coda. This is a separate file, not an extended nap. Gate
 * on the small header before asking the worker to reserve the whole clip.
 * A missing, stale, corrupt or late clip leaves the original nap alone. */
enum {
    ROOM_WAKE_ID=2, ROOM_WAKE_W=96, ROOM_WAKE_H=92,
    ROOM_WAKE_X=876, ROOM_WAKE_Y=335, ROOM_WAKE_BAND=8,
    ROOM_WAKE_PIXELS=ROOM_WAKE_W*ROOM_WAKE_H,
    ROOM_WAKE_MS=ROOM_BED_FRAMES*ROOM_BED_MS,
    ROOM_WAKE_TABLE=ROOM_BED_HEADER+4*(ROOM_BED_FRAMES+1),
    ROOM_WAKE_BYTES=261232,
    ROOM_WAKE_HEADER_PENDING=1, ROOM_WAKE_BODY_PENDING, ROOM_WAKE_SKIP
};
static const char room_wake_name[]="weather/room-cat-wake.lwbm";
static const room_bed_clip_t room_wake_clip={
    .x=ROOM_WAKE_X,.y=ROOM_WAKE_Y,.w=ROOM_WAKE_W,.h=ROOM_WAKE_H,.ready=true
};
_Static_assert(3*ROOM_WAKE_PIXELS + 9*ROOM_WAKE_W*ROOM_WAKE_BAND <= ROOM_BED_LIMIT,
               "Wake scratch must fit after the displayed RGB565A8 pixels");

static bool room_wake_header(const uint8_t *p)
{
    return memcmp(p,"LCW1",4)==0 && room_bed_u16(p+4)==ROOM_WAKE_W &&
        room_bed_u16(p+6)==ROOM_WAKE_H && room_bed_u16(p+8)==ROOM_WAKE_X &&
        room_bed_u16(p+10)==ROOM_WAKE_Y && room_bed_u16(p+12)==ROOM_BED_FRAMES &&
        room_bed_u16(p+14)==ROOM_BED_MS;
}

static const uint8_t *room_wake_try(room_bed_t *b, lw_file_cache_t *cache, unsigned *frame)
{
    const lw_cat_life_t *cat=&lw_v52_cat_life;
    if (cat->phase!=CAT_NAPPING || !b->shown || !b->source || !b->lit) return NULL;
    const uint32_t age=lv_tick_get()-cat->nap_started;
    if (age>=cat->duration) return NULL;
    const uint32_t left=cat->duration-age;
    if (left>ROOM_WAKE_MS+3100u) return NULL;
    if (b->wake_nap!=cat->nap_started) {
        b->wake_state=0;
        b->wake_nap=cat->nap_started;
    }
    if (left>ROOM_WAKE_MS) {
        if (!b->wake_state && left>ROOM_WAKE_MS+2100u) {
            b->wake_state=lw_file_cache_prefetch(cache,room_wake_name,0,ROOM_BED_HEADER)
                ? ROOM_WAKE_HEADER_PENDING : ROOM_WAKE_SKIP;
        } else if (b->wake_state==ROOM_WAKE_HEADER_PENDING && left<=ROOM_WAKE_MS+2100u) {
            b->wake_state=ROOM_WAKE_SKIP;
            const uint8_t *p=lw_file_cache_borrow_ready(cache,room_wake_name,0,ROOM_BED_HEADER);
            if (p) {
                bool ok=room_wake_header(p);
                lw_file_cache_unborrow(cache,p);
                if (ok && lw_file_cache_prefetch_crc(cache,room_wake_name,0,ROOM_WAKE_BYTES))
                    b->wake_state=ROOM_WAKE_BODY_PENDING;
            }
        }
        return NULL;
    }
    const unsigned k=(ROOM_WAKE_MS-left)/ROOM_BED_MS;
    if (b->which==ROOM_WAKE_ID) {
        *frame=k;
        return b->source;
    }
    /* Only key zero may take over; no partial sequences after a remount. */
    if (k || b->which!=1 || b->wake_state!=ROOM_WAKE_BODY_PENDING) return NULL;
    b->wake_state=ROOM_WAKE_SKIP;
    uint32_t crc=0;
    const uint8_t *p=lw_file_cache_borrow_ready_crc(cache,room_wake_name,0,ROOM_WAKE_BYTES,&crc);
    if (!p) return NULL;
    if (crc!=0xe707bb9eu || !room_wake_header(p)) {
        lw_file_cache_unborrow(cache,p);
        return NULL;
    }
    *frame=0;
    return p;
}

static unsigned room_wake_offset(const uint8_t *q)
{
    return room_bed_u16(q) | (room_bed_u16(q+2)<<16);
}

static bool room_wake_shade(uint8_t *lit, const uint8_t *clip, unsigned frame,
                            const lw_light_scene_t *scene)
{
    if (frame>=ROOM_BED_FRAMES) return false;
    const uint8_t *at=clip+ROOM_BED_HEADER+4*frame;
    const unsigned first=room_wake_offset(at),stop=room_wake_offset(at+4);
    if (first<ROOM_WAKE_TABLE || first>=stop || stop>ROOM_WAKE_BYTES) return false;
    const uint8_t *p=clip+first,*end=clip+stop;
    /* The extra 6,912 scratch bytes follow, not overlap, the 26,496
     * displayed bytes. Eight rows preserve the native light-sampling grid. */
    uint8_t *raw=lit+3*ROOM_WAKE_PIXELS;
    uint8_t *out=raw+6*ROOM_WAKE_W*ROOM_WAKE_BAND;
    lw_light_scene_t lift=*scene;
    lift.lamp[0].intensity=(uint16_t)((lift.lamp[0].intensity*(45u+frame)+22u)/45u);
    const int x=ROOM_WAKE_X-(int)((frame*4u+7u)/15u);
    const int y=ROOM_WAKE_Y-(int)((frame*3u+7u)/15u);
    for (unsigned top=0;top<ROOM_WAKE_H;top+=ROOM_WAKE_BAND) {
        const unsigned h=ROOM_WAKE_H-top<ROOM_WAKE_BAND ? ROOM_WAKE_H-top : ROOM_WAKE_BAND;
        const size_t total=ROOM_WAKE_W*h,base=ROOM_WAKE_W*top;
        memset(raw,0,6*total);
        for (unsigned row=0;row<h;++row) {
            if (end-p<2) return false;
            const unsigned start=p[0],count=p[1];
            p+=2;
            if (start+count>ROOM_WAKE_W || (size_t)(end-p)<6u*count) return false;
            const size_t pos=ROOM_WAKE_W*row+start;
            memcpy(raw+2*pos,p,2*count);
            memcpy(raw+2*total+pos,p+2*count,count);
            memcpy(raw+3*total+3*pos,p+3*count,3*count);
            p+=6*count;
        }
        if (!lw_lighting_rgb565a8(out,raw,raw+3*total,ROOM_WAKE_W,h,x,y+(int)top,false,&lift))
            return false;
        memcpy(lit+2*base,out,2*total);
        memcpy(lit+2*ROOM_WAKE_PIXELS+base,out+2*total,total);
    }
    return p==end;
}

static bool room_bed_draw(room_bed_t *b, lw_file_cache_t *cache, unsigned which,
                          unsigned frame, const lw_light_scene_t *scene, unsigned key)
{
    if (!b->object || !cache || which>1 || frame>=ROOM_BED_FRAMES || !b->clips[which].ready)
        return false;
    const uint8_t *wake=which==1 ? room_wake_try(b,cache,&frame) : NULL;
    const room_bed_clip_t *c=wake ? &room_wake_clip : &b->clips[which];
    if (wake) which=ROOM_WAKE_ID;
    const size_t rgb=c->w*c->h*3u, bytes=rgb*2u;
    const size_t off=ROOM_BED_HEADER+frame*bytes;
    const bool same=b->source && b->which==(int)which && b->frame==(int)frame;
    if (same && b->light_key==key) return true;
    const bool retained=same || (wake && b->source==wake);
    const uint8_t *p=wake ? wake : (same ? b->source :
        lw_file_cache_borrow_ready(cache,room_bed_names[which],off,bytes));
    if (!p) {
        (void)lw_file_cache_prefetch(cache,room_bed_names[which],off,bytes);
        return b->shown && b->which==(int)which;
    }
    if (!b->lit) b->lit=lw_pixel_alloc(ROOM_BED_LIMIT);
    const bool ok=b->lit && (wake ? room_wake_shade(b->lit,p,frame,scene) :
        lw_lighting_rgb565a8(b->lit,p,p+rgb,c->w,c->h,(int)c->x,(int)c->y,false,scene));
    if (!ok) {
        if (!retained) lw_file_cache_unborrow(cache,p);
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
    if (b->source && !retained) lw_file_cache_unborrow(cache,b->source);
    b->source=p; b->which=(int)which; b->frame=(int)frame;
    b->light_key=key; b->shown=true;
    if (!wake) {
        const unsigned next=which==0 ? frame+1u : (frame+1u)%ROOM_BED_FRAMES;
        if (next<ROOM_BED_FRAMES)
            (void)lw_file_cache_prefetch(cache,room_bed_names[which],ROOM_BED_HEADER+next*bytes,bytes);
    }
    return true;
}
