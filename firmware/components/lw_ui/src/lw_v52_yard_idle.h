/* Optional Meowa-generated snowy courtyard idle. SPDX-License-Identifier: MIT */
#pragma once

enum { YARD_IDLE_X=406, YARD_IDLE_Y=146, YARD_IDLE_W=240, YARD_IDLE_H=180,
       YARD_IDLE_FRAMES=16, YARD_IDLE_MS=125, YARD_IDLE_HEADER=16,
       YARD_IDLE_BYTES=YARD_IDLE_W*YARD_IDLE_H*3 };

typedef struct {
    lv_obj_t *image;
    lv_image_dsc_t desc[2];
    const uint8_t *pin, *plate;
    uint32_t asked, displayed;
    unsigned retries, frame, slot;
    bool night, valid, header, unavailable;
} yard_idle_t;

static void yard_idle_release(yard_idle_t *v)
{
    if (v->image) {
        lv_image_set_src(v->image,NULL);
        lv_obj_add_flag(v->image,LV_OBJ_FLAG_HIDDEN);
    }
    for (unsigned i=0;i<2;++i) {
        if (v->desc[i].data) lv_image_cache_drop(&v->desc[i]);
        v->desc[i]=(lv_image_dsc_t){0};
    }
    if (v->pin) lw_file_cache_unborrow(lw_v52_weather_art_cache(),v->pin);
    v->pin=NULL;
}

static size_t yard_idle_offset(unsigned frame)
{
    return YARD_IDLE_HEADER+(size_t)frame*YARD_IDLE_BYTES;
}

static void yard_idle_draw(yard_idle_t *v, lv_obj_t *parent, lv_obj_t *backdrop,
                           lw_file_cache_t *cache, const uint8_t *pin,
                           unsigned frame, uint32_t now)
{
    if (!v->image) {
        v->image=lv_image_create(parent);
        if (!v->image) { lw_file_cache_unborrow(cache,pin); return; }
        lv_obj_remove_flag(v->image,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(v->image,YARD_IDLE_X,YARD_IDLE_Y);
        lv_obj_move_to_index(v->image,lv_obj_get_index(backdrop)+1);
    }
    const unsigned slot=v->slot^1u;
    v->desc[slot]=lw_pixel_rgb565_image(pin,YARD_IDLE_W,YARD_IDLE_H,true);
    lv_image_set_src(v->image,&v->desc[slot]);
    if (v->desc[v->slot].data) lv_image_cache_drop(&v->desc[v->slot]);
    v->desc[v->slot]=(lv_image_dsc_t){0};
    if (v->pin) lw_file_cache_unborrow(cache,v->pin);
    lv_obj_remove_flag(v->image,LV_OBJ_FLAG_HIDDEN);
    v->pin=pin; v->slot=slot; v->frame=frame; v->displayed=now;
}

static bool yard_idle_step(yard_idle_t *v, lv_obj_t *parent, lv_obj_t *backdrop,
                           const lv_image_dsc_t *plate, bool night, bool enabled, uint32_t now)
{
    if (!enabled || !plate) {
        if (v->pin) yard_idle_release(v);
        return false;
    }
    if (v->plate!=plate->data || v->night!=night) {
        yard_idle_release(v);
        v->plate=plate->data; v->night=night;
        v->valid=yard_breath_compatible(plate);
        v->header=false; v->unavailable=false; v->retries=0;
    }
    if (!v->valid || v->unavailable) return false;
    const char *file=night ? "weather/courtyard-snow-idle-night.lwy" :
                             "weather/courtyard-snow-idle-day.lwy";
    lw_file_cache_t *cache=lw_v52_weather_art_cache();
    if (!cache) return false;
    if (!v->header) {
        const uint8_t *b=lw_file_cache_borrow_ready(cache,file,0,YARD_IDLE_HEADER);
        if (b) {
            v->header=memcmp(b,"LWY1",4)==0 &&
                yard_breath_read(b+4)==YARD_IDLE_W && yard_breath_read(b+6)==YARD_IDLE_H &&
                yard_breath_read(b+8)==YARD_IDLE_X && yard_breath_read(b+10)==YARD_IDLE_Y &&
                yard_breath_read(b+12)==YARD_IDLE_FRAMES && yard_breath_read(b+14)==YARD_IDLE_MS;
            v->unavailable=!v->header; v->retries=0;
            lw_file_cache_unborrow(cache,b);
        } else if (!v->retries || now-v->asked>=1000u) {
            if (v->retries>=2u) v->unavailable=true;
            else if (lw_file_cache_prefetch(cache,file,0,YARD_IDLE_HEADER)) {
                ++v->retries; v->asked=now;
            }
        }
        return false;
    }
    const unsigned next=v->pin ? (v->frame+1u)%YARD_IDLE_FRAMES : 0u;
    const size_t offset=yard_idle_offset(next);
    if (!v->pin || now-v->displayed>=YARD_IDLE_MS) {
        const uint8_t *p=lw_file_cache_borrow_ready(cache,file,offset,YARD_IDLE_BYTES);
        if (p) {
            yard_idle_draw(v,parent,backdrop,cache,p,next,now);
            v->retries=0;
        } else if (!v->retries || now-v->asked>=900u) {
            if (v->retries>=3u) { yard_idle_release(v); v->unavailable=true; return false; }
            if (lw_file_cache_prefetch(cache,file,offset,YARD_IDLE_BYTES)) {
                ++v->retries; v->asked=now;
            }
        }
    }
    if (v->pin) (void)lw_file_cache_prefetch(cache,file,
                           yard_idle_offset((v->frame+1u)%YARD_IDLE_FRAMES),YARD_IDLE_BYTES);
    return v->pin!=NULL;
}
