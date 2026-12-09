/* SPDX-License-Identifier: MIT */
#pragma once

/* Cheap scene-space lighting for the room's full RGB565+A8 portraits.
 * The static scene is painted with two fixtures, not a uniform purple overlay.
 * Multiply source channels to retain dark linework and preserve alpha/pose. */
typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    const uint8_t *source;
    uint8_t *pixels;
    size_t capacity;
    unsigned key, frame;
    int x, y;
} room_actor_light_t;

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    uint8_t *pixels;
} room_actor_contact_t;

static inline int actor_light_bound(int n, int lo, int hi)
{
    return n < lo ? lo : n > hi ? hi : n;
}

static inline void room_actor_light_apply(room_actor_light_t *layer, lv_obj_t *object,
                                          const lv_image_dsc_t *source, int x, int y,
                                          unsigned frame, unsigned key)
{
    if (!object || !source || !source->data || !key ||
        source->header.cf != LV_COLOR_FORMAT_RGB565A8) return;
    const unsigned w = source->header.w, h = source->header.h;
    if (w == 0u || h == 0u || w > 320u || h > 320u || source->data_size < w*h*3u) return;
    const size_t count = w*h, bytes = 3u*count;
    if (layer->capacity < bytes) {
        uint8_t *pixels = lw_pixel_alloc(bytes);
        if (!pixels) return;
        if (layer->object && lv_image_get_src(layer->object) == &layer->image)
            lv_image_set_src(layer->object, NULL);
        if (layer->pixels) lv_image_cache_drop(&layer->image);
        free(layer->pixels);
        layer->pixels = pixels;
        layer->capacity = bytes;
        layer->key = 0;
    }
    if (layer->object && layer->object != object && lv_image_get_src(layer->object) == &layer->image)
        lv_image_set_src(layer->object, NULL);
    if (layer->source != source->data || layer->x != x || layer->y != y ||
        layer->key != key || layer->frame != frame || layer->image.header.w != w ||
        layer->image.header.h != h) {
        /* Screen-space attenuation around the bulb (789,158) and moonlit
         * window (161,111), with a local rounded form per seated character. */
        uint8_t warm[320], cool[320];
        for (unsigned i=0; i<w; ++i) {
            const int sx=x+(int)i, center=sx<517 ? 469 : 563;
            const int yaw=actor_light_bound(sx-center,-32,32);
            const int lamp=actor_light_bound(610-abs(789-sx),0,610);
            const int moon=actor_light_bound(615-abs(161-sx),0,615);
            warm[i]=(uint8_t)(lamp * ((key & 2u ? 181 : 155)+yaw) / 610);
            cool[i]=(uint8_t)(moon * ((key & 4u ? 85 : 68)-yaw/2) / 615);
        }
        const uint8_t *alpha = source->data + count*2u;
        memcpy(layer->pixels+count*2u,alpha,count);
        for (unsigned v=0; v<h; ++v) {
            const int sy=y+(int)v;
            const unsigned ws=(unsigned)actor_light_bound(222-abs(sy-158)/3,96,222);
            const unsigned cs=(unsigned)actor_light_bound(205-abs(sy-111)/3,64,205);
            /* The underside of hands/trousers receives less indirect light. */
            const int bounce=actor_light_bound((sy-275)/7,0,16);
            for (unsigned u=0; u<w; ++u) {
                const size_t i=(size_t)v*w+u;
                if (!alpha[i]) {
                    layer->pixels[2u*i]=layer->pixels[2u*i+1u]=0;
                    continue;
                }
                const unsigned lam=warm[u]*ws>>8, win=cool[u]*cs>>8;
                const unsigned r=142+lam+(win>>2)-(unsigned)bounce;
                const unsigned g=117+(lam*7u>>3)+(win>>1)-(unsigned)bounce;
                const unsigned b=139+(lam>>2)+win-(unsigned)bounce/2u;
                const unsigned c=source->data[2u*i] | (unsigned)source->data[2u*i+1u]<<8;
                const unsigned rr=(unsigned)actor_light_bound(((c>>11)*r+128u)>>8,0,31);
                const unsigned gg=(unsigned)actor_light_bound((((c>>5)&63u)*g+128u)>>8,0,63);
                const unsigned bb=(unsigned)actor_light_bound(((c&31u)*b+128u)>>8,0,31);
                const unsigned out=rr<<11|gg<<5|bb;
                layer->pixels[2u*i]=(uint8_t)out;
                layer->pixels[2u*i+1u]=(uint8_t)(out>>8);
            }
        }
        if (layer->image.data) lv_image_cache_drop(&layer->image);
        layer->image = lw_pixel_rgb565_image(layer->pixels,w,h,true);
        layer->source=source->data;
        layer->frame=frame;
        layer->key=key;
        layer->x=x; layer->y=y;
        lv_obj_invalidate(object);
    }
    if (lv_image_get_src(object) != &layer->image) lv_image_set_src(object, &layer->image);
    if (lv_obj_get_style_image_recolor_opa(object,0) != LV_OPA_TRANSP)
        lv_obj_set_style_image_recolor_opa(object,LV_OPA_TRANSP,0);
    layer->object=object;
}

static inline void room_actor_light_reset(room_actor_light_t *layer, lv_obj_t *object,
                                          const lv_image_dsc_t *source)
{
    if (layer->object && layer->object != object && lv_image_get_src(layer->object)==&layer->image)
        lv_image_set_src(layer->object,NULL);
    if (object && lv_image_get_src(object)==&layer->image) lv_image_set_src(object,source);
    if (layer->image.data) lv_image_cache_drop(&layer->image);
    free(layer->pixels);
    *layer=(room_actor_light_t){0};
}

static inline void room_actor_seat_contact(room_actor_contact_t *seat, bool show)
{
    if (!seat->object) return;
    const bool hidden=lv_obj_has_flag(seat->object,LV_OBJ_FLAG_HIDDEN);
    if (!show) {
        if (!hidden) lv_obj_add_flag(seat->object,LV_OBJ_FLAG_HIDDEN);
        return;
    }
    enum { W=206, H=48 };
    if (!seat->pixels) {
        seat->pixels=lw_pixel_alloc(W*H);
        if (!seat->pixels) return;
        /* Two contact lobes laid onto the painted cushions, partially
         * occluded by clothing; very little darkening on the front seam. */
        for (int y=0;y<H;++y) for (int x=0;x<W;++x) {
            const int near=abs(x-52)<abs(x-146) ? x-52 : x-146;
            const int yy=y-21;
            const int d=actor_light_bound(256-near*near/7-yy*yy*2,0,256);
            seat->pixels[y*W+x]=(uint8_t)(d*d*92>>16);
        }
        seat->image=(lv_image_dsc_t){.header={.magic=LV_IMAGE_HEADER_MAGIC,
            .cf=LV_COLOR_FORMAT_A8,.w=W,.h=H,.stride=W},.data_size=W*H,.data=seat->pixels};
        lv_image_set_src(seat->object,&seat->image);
        lv_obj_set_style_image_recolor(seat->object,lv_color_hex(0x291727),0);
        lv_obj_set_style_image_recolor_opa(seat->object,LV_OPA_COVER,0);
    }
    if (hidden) lv_obj_remove_flag(seat->object,LV_OBJ_FLAG_HIDDEN);
}
