#include "r5_tiles.h"
/* Little World V6 native resident renderer. SPDX-License-Identifier: MIT */
#include "lw_v6_cast.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "lw_v6_reader.h"
#include "lw_pixel_utils.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    lv_obj_t *group,*image,*contact,*shade;
    lv_image_dsc_t source;
    lw_life_pose_t last;
    uint8_t *pixels;
    lw_light_scene_t light;
    uint32_t pending;
    unsigned phase;
    bool visible,painted;
} resident_view_t;

static struct {
    resident_view_t actor[2];
    lw_life_t *world;
    lw_life_metrics_t *metrics;
    lv_obj_t *front,*rear,*overlay,*bubble,*caption,*spine;
    uint8_t *scratch,*book;
    lv_image_dsc_t prop;
    unsigned speaking;
} cast;

lv_obj_t *lw_v6_paper(lv_obj_t *parent,int x,int y,int w,int h,uint32_t color,int radius)
{
    lv_obj_t *o=lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);
    if (color!=UINT32_MAX) {
        lv_obj_set_style_bg_color(o,lv_color_hex(color),0);
        lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
        lv_obj_set_style_radius(o,radius,0);
    }
    return o;
}

lv_obj_t *lw_v6_layer(lv_obj_t *parent) {return lw_v6_paper(parent,0,0,1024,600,UINT32_MAX,0);}

lv_obj_t *lw_v6_caption(lv_obj_t *parent,int x,int y,int w,const char *s,uint32_t color)
{
    lv_obj_t *o=lv_label_create(parent);
    lv_obj_remove_flag(o,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_text_font(o,lw_v6_reader_font(),0);
    lv_obj_set_style_text_color(o,lv_color_hex(color),0);
    lv_obj_set_style_text_line_space(o,4,0);
    lv_obj_set_width(o,w);
    lv_obj_set_pos(o,x,y);
    lv_label_set_text(o,s);
    return o;
}

static void visible(lv_obj_t *o,bool show)
{
    if (show) lv_obj_remove_flag(o,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o,LV_OBJ_FLAG_HIDDEN);
}

#include "lw_v6_reach.inc"

bool lw_v6_cast_init(lw_life_t *world,lw_life_metrics_t *metrics)
{
    cast.world=world;
#if LW_V6_READER_REACH
    reach_cache.shelf=0;
#endif
    cast.metrics=metrics;
    cast.scratch=lw_v6_space_alloc(LW_CEL_MAX_BYTES);
    if (!cast.scratch) return false;
    for (unsigned i=0;i<2;++i) {
        cast.actor[i].pixels=lw_v6_space_alloc(LW_CEL_MAX_BYTES);
        if (!cast.actor[i].pixels) return false;
    }
    const lw_cel_clip_t *c=&world->bank->clips[0][LW_CEL_SPINE];
    size_t n=(size_t)c->w*c->h*3u;
    if (c->count && n) {
        cast.book=lw_v6_space_alloc(n);
        if (cast.book && lw_cel_frame(c,0,cast.book,n))
            cast.prop=lw_pixel_rgb565_image(cast.book,c->w,c->h,true);
    }
    metrics->live_bytes+=3*LW_CEL_MAX_BYTES+(uint32_t)n;
    return true;
}

static void presented(lv_event_t *event)
{
    resident_view_t *r=lv_event_get_user_data(event);
    if (!r->pending || !r->visible || !cast.world || cast.world->paused) return;
    unsigned a=r->last.actor;
    if (lw_life_present(cast.world,a,r->pending,LW_RECEIPT_DRAWN)) {
        r->painted=true;
        ++cast.metrics->drawn[a];
    }
    r->pending=0;
}

/* Same two footprint nodes, colours, opacity, silhouette bounds and direction
 * as before. Four small, immutable A8 masks replace solid bars. No timer,
 * dynamic pixel surface or actor-bank changes. */
#ifndef LW_V6_FEATHER_CONTACT
#define LW_V6_FEATHER_CONTACT (LV_USE_DRAW_SW && LV_DRAW_SW_SUPPORT_A8)
#endif

#if LW_V6_FEATHER_CONTACT
#include "lw_v6_contact_art.inc"
#endif

static lv_obj_t *contact_node(lv_obj_t *group,uint32_t ink)
{
#if LW_V6_FEATHER_CONTACT
    lv_obj_t *object=lw_v6_paper(group,0,0,1,1,UINT32_MAX,0);
    lv_obj_set_style_bg_image_recolor(object,lv_color_hex(ink),LV_PART_MAIN);
    return object;
#else
    return lw_v6_paper(group,0,0,1,1,ink,LV_RADIUS_CIRCLE);
#endif
}

static void bind_actor(resident_view_t *r)
{
    r->group=lw_v6_paper(cast.front,0,0,1,1,UINT32_MAX,0);
    r->shade=contact_node(r->group,0x452435);
    r->contact=contact_node(r->group,0x321e20);
    r->image=lv_image_create(r->group);
    lv_obj_remove_flag(r->image,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(r->image,presented,LV_EVENT_DRAW_POST,r);
    visible(r->group,false);
    r->phase=LW_PHASE_COUNT;r->pending=0;
    r->visible=r->painted=false;
}

void lw_v6_cast_bind(lv_obj_t *plane,lv_obj_t *rear,lv_obj_t *overlay)
{
    cast.front=plane;cast.rear=rear?rear:plane;cast.overlay=overlay;
    if (cast.prop.data && cast.world->caps.camera==0) {
        const lw_cel_clip_t *c=&cast.world->bank->clips[0][LW_CEL_SPINE];
        cast.spine=lv_image_create(plane);
        lv_obj_remove_flag(cast.spine,LV_OBJ_FLAG_CLICKABLE);
        lv_image_set_src(cast.spine,&cast.prop);
        lv_obj_set_pos(cast.spine,923-c->ax,357-c->ay);
    }
#if LW_V6_READER_REACH
    reach_cache.ready=reach_profile(cast.world->bank);
#endif
    for (unsigned a=0;a<2;++a) bind_actor(&cast.actor[a]);
    cast.speaking=UINT32_MAX;
}

void lw_v6_cast_unbind(void)
{
    for (unsigned a=0;a<2;++a) {
        resident_view_t *r=&cast.actor[a];
        if (r->group) lv_obj_delete(r->group);
        if (r->source.data) lv_image_cache_drop(&r->source);
        *r=(resident_view_t){.pixels=r->pixels};
    }
    if (cast.spine) lv_obj_delete(cast.spine);
    if (cast.bubble) lv_obj_delete(cast.bubble);
    cast.front=cast.rear=cast.overlay=cast.spine=cast.bubble=cast.caption=NULL;
}
void lw_v6_cast_close(void)
{
    lw_v6_cast_unbind();
    if (cast.prop.data) lv_image_cache_drop(&cast.prop);
    free(cast.book);free(cast.scratch);
    for (unsigned i=0;i<2;++i) free(cast.actor[i].pixels);
    memset(&cast,0,sizeof(cast));
}

static void shadow(resident_view_t *r,const lw_life_pose_t *v,int x,int y)
{
    const lw_life_person_t *p=&cast.world->state.people[v->actor];
    bool chair=p->seat==LW_LIFE_CHAIR;
    visible(r->shade,!chair);
    visible(r->contact,!chair);
    if (chair) return;
    bool seat=p->seat!=0 && cast.world->plan[v->actor].phase!=LW_PHASE_RISE;
    const int bias=v->x>772?4:-5;
    int base=seat?y-10:y;
    lv_obj_set_size(r->shade,seat?92:86,seat?18:14);
    lv_obj_set_pos(r->shade,x-(seat?46:43)+bias,base-8);
#if LW_V6_FEATHER_CONTACT
    const lv_image_dsc_t *shade_mask=seat?&contact_seat:&contact_walk;
    if (lv_obj_get_style_bg_image_src(r->shade,LV_PART_MAIN)!=shade_mask)
        lv_obj_set_style_bg_image_src(r->shade,shade_mask,LV_PART_MAIN);
    lv_obj_set_style_bg_image_opa(r->shade,(lv_opa_t)(v->opacity*46u/255u),LV_PART_MAIN);
#else
    lv_obj_set_style_bg_opa(r->shade,(lv_opa_t)(v->opacity*46u/255u),0);
#endif
    lv_obj_set_size(r->contact,seat?66:52,seat?11:7);
    lv_obj_set_pos(r->contact,x-(seat?33:26),base-4);
#if LW_V6_FEATHER_CONTACT
    const lv_image_dsc_t *contact_mask=seat?&contact_seat_core:&contact_sole;
    if (lv_obj_get_style_bg_image_src(r->contact,LV_PART_MAIN)!=contact_mask)
        lv_obj_set_style_bg_image_src(r->contact,contact_mask,LV_PART_MAIN);
    lv_obj_set_style_bg_image_opa(r->contact,(lv_opa_t)(v->opacity*73u/255u),LV_PART_MAIN);
#else
    lv_obj_set_style_bg_opa(r->contact,(lv_opa_t)(v->opacity*73u/255u),0);
#endif
}

/* This code is inserted next to paint() in a standalone test target.
 * The descriptor only exposes the first 66,780 bytes. A tail cache is
 * valid only while this same READ image is resident. Do not alias a prior
 * larger pose, a current LVGL source, or another actor's shared scratch. */
_Static_assert(R5_ALIGN*2+R5_ORIGINALS<=LW_CEL_MAX_BYTES,"read tail");
_Static_assert(R5_ALIGN*2+R5_PART<=LW_CEL_MAX_BYTES,"read scratch");
static bool r5_tail_owned(const resident_view_t *r)
{
    return r->visible && r->last.kind==LW_CEL_READ && r->last.frame<R5_EXPOSURES &&
           r->source.data==r->pixels && r->source.data_size==R5_CEL_BYTES;
}
static int r5_partial(resident_view_t *r,const uint8_t *pack,lw_life_pose_t v,
                      const lw_light_scene_t *light)
{
    uint16_t dirty[R5_GRID_H]={0};
    uint8_t *raw=r->pixels+R5_ALIGN;
    if (!r5_apply_key(pack,r->last.frame,v.frame,raw,raw+R5_ALIGN,
                      cast.scratch,dirty)) return -1;
    int x0=R5_WIDTH,x1=0,y0=R5_HEIGHT,y1=0;
    unsigned lit=0;
    for (unsigned y=0;y<R5_GRID_H;++y) {
        if (!dirty[y]) continue;
        for (unsigned x=0;x<R5_GRID_W;++x) {
            if (!(dirty[y] & (1u<<x))) continue;
            int u=(int)x*8,b=(int)y*8,right=u+8,down=b+8;
            if (right>R5_WIDTH) right=R5_WIDTH;
            if (down>R5_HEIGHT) down=R5_HEIGHT;
            if (u<x0)x0=u;
            if (b<y0)y0=b;
            if (right>x1)x1=right;
            if (down>y1)y1=down;
            lit+=(unsigned)(right-u)*(unsigned)(down-b);
        }
    }
    if (lit==0) return 0; /* A neutral hold across 19 / 0. Keep the receipt path. */
    if (!r5_light_mask(r->pixels,raw,NULL,R5_WIDTH,R5_HEIGHT,
                       v.x-52,v.y-210,false,light,dirty)) return -1;
    lv_image_cache_drop(&r->source);
    lv_area_t a;
    lv_obj_get_coords(r->image,&a);
    a.x2=a.x1+x1-1;a.y2=a.y1+y1-1;a.x1+=x0;a.y1+=y0;
    if (lv_obj_invalidate_area(r->image,&a)!=LV_RESULT_OK) return -1;
    return 1;
}

#include "lw_v6_turn.inc"

static bool paint(lw_life_pose_t v,const lw_light_scene_t *light)
{
    unsigned a=v.actor;
    resident_view_t *r=&cast.actor[a];
    const lw_life_plan_t *t=&cast.world->plan[a];
    const lw_cel_clip_t *c=&cast.world->bank->clips[a][v.kind];
    if (!v.token || !c->count || !r->image) return false;
#if LW_V6_READER_TURN
    const int turn=turn_choose(cast.world->bank,&v);
    const lw_cel_clip_t *plain=c;
    if (turn>=0) c=&turn_shape;
#endif
#if LW_V6_READER_REACH
    const int reach=reach_choose(&v);
    const lw_cel_clip_t *prior=c;
    if (reach>=0) c=&reach_shape;
#endif
    const uint8_t *tiles=a==1 && v.kind==LW_CEL_READ ? r5_side_for(cast.world->bank):NULL;
    const bool cached=tiles && r5_tail_owned(r);
    if (tiles) {
        /* v is a renderer-local value. State, action duration and reading progress
         * still belong to the original world and are never changed here. */
        v.frame=(uint8_t)((t->phase_ms/R5_MS)%R5_EXPOSURES);
        if (cached && r->painted && r->last.frame!=v.frame &&
            r->last.x==v.x && r->last.y==v.y && r->last.behind==v.behind &&
            r->last.opacity==v.opacity && r->phase==t->phase &&
            memcmp(light,&r->light,sizeof(*light))==0) {
            int part=r5_partial(r,tiles,v,light);
            if (part<0) return false;
            r->last=v;
            if (part>0) {r->pending=v.token;r->painted=false;}
            else (void)lw_life_present(cast.world,a,v.token,LW_RECEIPT_DRAWN);
            return true;
        }
    }
    const bool shape=!r->visible || r->last.kind!=v.kind || r->last.frame!=v.frame;
    const bool move=shape || r->last.x!=v.x || r->last.y!=v.y || r->last.behind!=v.behind;
    const bool change=shape || r->last.opacity!=v.opacity || r->phase!=t->phase;
    bool relight=shape || memcmp(light,&r->light,sizeof(*light)) ||
        r->last.x/12!=v.x/12 || r->last.y/12!=v.y/12;
    if (relight) {
        uint8_t *raw=cached ? r->pixels+R5_ALIGN : cast.scratch;
        if (!cached) {
            const unsigned idx=tiles ? 0u:v.frame;
#if LW_V6_READER_REACH
            if (reach>=0) {
                if (!reach_frame(cast.world->bank,reach,raw)) {
                    reach_cache.ready=false;
                    c=prior;
                    if (!lw_cel_frame(c,idx,raw,LW_CEL_MAX_BYTES)) return false;
                }
            } else
#endif
#if LW_V6_READER_TURN
            if (turn>=0) {
                if (!turn_frame(cast.world->bank,turn,raw)) {
                    c=plain;
                    if (!lw_cel_frame(c,idx,raw,LW_CEL_MAX_BYTES)) return false;
                }
            } else
#endif
            if (!lw_cel_frame(c,idx,raw,LW_CEL_MAX_BYTES)) return false;
            if (tiles) r5_snapshot(tiles,raw,raw+R5_ALIGN);
        }
        if (tiles && !r5_apply_key(tiles,cached?r->last.frame:0,v.frame,
                                    raw,raw+R5_ALIGN,cast.scratch+2*R5_ALIGN,NULL)) return false;
        if (!lw_lighting_rgb565a8(r->pixels,raw,NULL,c->w,c->h,
                                 v.x-c->ax,v.y-c->ay,false,light)) return false;
        if (r->source.data) lv_image_cache_drop(&r->source);
        r->source=lw_pixel_rgb565_image(r->pixels,c->w,c->h,true);
        lv_image_set_src(r->image,&r->source);
        /* A previous CAT sprite can exceed 120 KiB. Populate the tail only
         * after dropping it and installing the smaller READ descriptor. */
        if (tiles && !cached && r->source.data==r->pixels && r->source.data_size==R5_CEL_BYTES) {
            memcpy(r->pixels+R5_ALIGN,raw,R5_CEL_BYTES);
            memcpy(r->pixels+2*R5_ALIGN,raw+R5_ALIGN,R5_ORIGINALS);
        }
        r->light=*light;
    }
    if (move || change) {
        lv_obj_t *layer=v.behind?cast.rear:cast.front;
        if (lv_obj_get_parent(r->group)!=layer) lv_obj_set_parent(r->group,layer);
        const int x=c->ax<58?58:c->ax;
        lv_obj_set_size(r->group,c->w+x-c->ax+58,c->h+18);
        lv_obj_set_pos(r->group,v.x-x,v.y-c->ay);
        lv_obj_set_pos(r->image,x-c->ax,0);
        lv_obj_set_style_image_opa(r->image,v.opacity,0);
        shadow(r,&v,x,c->ay);
    }
    if (!r->visible) visible(r->group,true);
    r->visible=true;r->last=v;r->phase=t->phase;
    if (change || move || relight || !r->painted) {
        r->pending=v.token;r->painted=false;
        lv_obj_invalidate(r->image);
    } else {
        /* Same, already presented pixels. A stationary reader need not
         * dirty the rectangle repeatedly just to prove a dwell interval. */
        (void)lw_life_present(cast.world,a,v.token,LW_RECEIPT_DRAWN);
    }
    return true;
}

static void speech(void)
{
    unsigned show=UINT32_MAX;
    for (unsigned i=0;i<2;++i) {
        const lw_life_plan_t *t=&cast.world->plan[i];
        if (cast.actor[i].visible && ((t->phase==LW_PHASE_SPEAK && t->phase_ms<4550) ||
            (t->phase==LW_PHASE_LISTEN && t->phase_ms>=4550))) show=i;
    }
    if (show==cast.speaking) return;
    if (cast.bubble) lv_obj_delete(cast.bubble);
    cast.bubble=cast.caption=NULL;
    cast.speaking=show;
    if (show>1) return;
    const char *s=cast.world->plan[show].speech;
    const lw_life_pose_t *v=&cast.actor[show].last;
    int width=strchr(s,'\n')?424:338;
    int height=strchr(s,'\n')?88:56;
    int x=v->x-width/2,y=v->y-216-height;
    if (x<15) x=15;
    if (x>1009-width) x=1009-width;
    if (v->room==0 && y<188 && x+width>625) y=92-height/2;
    if (y<16) y=16;
    cast.bubble=lw_v6_paper(cast.overlay,x,y,width,height,0xfff6de,15);
    lv_obj_set_style_border_width(cast.bubble,2,0);
    lv_obj_set_style_border_color(cast.bubble,lv_color_hex(show?0xd09779:0x92a58e),0);
    lv_obj_set_style_bg_opa(cast.bubble,245,0);
    cast.caption=lw_v6_caption(cast.bubble,0,0,width-24,s,0x51382f);
    lv_obj_set_style_text_align(cast.caption,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_center(cast.caption);
}

void lw_v6_cast_render(void)
{
    if (!cast.front) return;
    lw_life_t *w=cast.world;
    unsigned room=w->caps.camera;
    lw_light_scene_t light={.ambient_r=238,.ambient_g=232,.ambient_b=226};
    if (room==0) light=lw_v6_hall_light();
    else if (room==1) light=lw_v6_yard_light();
    else (void)lw_v6_rooms_sprite_light(&light);
    bool at_shelf=true;
    for (unsigned a=0;a<2;++a) {
        lw_life_pose_t v=lw_life_pose(w,a);
        resident_view_t *r=&cast.actor[a];
        if (v.room!=room) {
            if (r->visible) visible(r->group,false);
            r->visible=false;r->pending=0;r->painted=false;
            if (v.token && lw_life_present(w,a,v.token,LW_RECEIPT_BACKGROUND))
                ++cast.metrics->background[a];
            continue;
        }
        if (v.kind==LW_CEL_READ || (v.kind==LW_CEL_TAKE && v.frame>=6) ||
            (v.kind==LW_CEL_PUT && v.frame<10)) at_shelf=false;
        if (!paint(v,&light)) ++cast.metrics->failures;
    }
#if LW_V6_READER_REACH
    if (cast.spine) reach_shelf(at_shelf,&light);
#else
    if (cast.spine) visible(cast.spine,at_shelf);
#endif
    if (cast.actor[0].visible && cast.actor[1].visible &&
        cast.actor[0].last.behind==cast.actor[1].last.behind) {
        unsigned top=cast.actor[0].last.y>cast.actor[1].last.y?0:1;
        if (lv_obj_get_index(cast.actor[top].group)<lv_obj_get_index(cast.actor[top^1u].group))
            lv_obj_move_to_index(cast.actor[top].group,-1);
    }
    speech();
}
