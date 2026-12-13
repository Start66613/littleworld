/* Kitchen-only front arm and teaspoon cels. The seat and its shadow stay
 * in the rear layer. Food quantity and all action clocks are read-only. */
#include "lw_v6_meal_parts.h"
#ifndef LW_V6_MEAL_ANIMATION
#define LW_V6_MEAL_ANIMATION 1
#endif
#if LW_V6_MEAL_ANIMATION
#include "lw_v6_meal_ink.inc"
#include "lw_v6_rooms_geometry.h"
enum { MEAL_BYTES=3*MEAL_N };
_Static_assert(MEAL_N*4<=LW_CEL_MAX_BYTES,"meal scratch");
typedef struct {
    lv_obj_t *obj;
    lv_image_dsc_t src;
    lw_light_scene_t light;
    uint8_t *pixels;
    unsigned stamp,recipe;
    bool shown;
} meal_actor_t;
static struct {
    meal_actor_t view[2];
    uint8_t *surface;
    bool awaiting_table;
} bite_view;
static void bite_dispose(void)
{
    for(unsigned a=0;a<2;++a) {
        meal_actor_t *r=&bite_view.view[a];
        if (r->obj) lv_obj_delete(r->obj);
        if (r->src.data) lv_image_cache_drop(&r->src);
    }
    if (bite_view.surface && cast.metrics && cast.metrics->live_bytes>=2u*MEAL_BYTES)
        cast.metrics->live_bytes-=2u*MEAL_BYTES;
    free(bite_view.surface);
    memset(&bite_view,0,sizeof(bite_view));
}
/* An immutable L6A1 bank is already length/CRC-checked by lw_cel_bank_open.
 * Production and R4b both have these exact RISE clips. Reject any recrop,
 * edited bank, change of cadence or missing cel rather than moving the face.
 * The compact reader sidecar leaves the bank and the seated poses intact. */
static bool bite_compatible(const lw_cel_bank_t *bank)
{
    if (!bank || !((bank->crc==0x3cad337au && bank->bytes==3456156u) ||
                   (bank->crc==0x1a78bfaau && bank->bytes==3732479u))) return false;
    for (unsigned a=0;a<2;++a) {
        const lw_cel_clip_t *c=&bank->clips[a][LW_CEL_RISE];
        if (!c->block || c->count!=16 || c->ms!=102 ||
            c->w!=(a?108:116) || c->h!=(a?212:223) ||
            c->ax!=(a?57:63) || c->ay!=(a?212:222) ||
            c->size!=(a?307387u:254685u)) return false;
    }
    return true;
}
static void bite_mount(void)
{
    if (!cast.front || !cast.world || cast.world->caps.camera!=LW_V6_SPACE_KITCHEN) return;
    if (bite_view.surface) bite_dispose();
    /* A late table may attach once. Never retry an arm allocation failure
     * on every tick; the next kitchen visit gets a new mount. */
    bite_view.awaiting_table=!lw_v6_meal_dishes_ready();
    if (bite_view.awaiting_table) return;
    if (!bite_compatible(cast.world->bank)) return;
    bite_view.surface=lw_v6_space_alloc(2u*MEAL_BYTES);
    if (!bite_view.surface) return;
    cast.metrics->live_bytes+=2u*MEAL_BYTES;
    for(unsigned a=0;a<2;++a) {
        meal_actor_t *r=&bite_view.view[a];
        r->pixels=bite_view.surface+a*MEAL_BYTES;
        r->obj=lv_image_create(cast.front);
        if (!r->obj) {bite_dispose();return;}
        lv_obj_remove_flag(r->obj,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(r->obj,a?721:604,a?363:361);
        visible(r->obj,false);
    }
}
static bool bite_current(const lw_life_t *w,unsigned a,unsigned *key)
{
    const lw_life_person_t *p=&w->state.people[a];
    const lw_life_plan_t *t=&w->plan[a];
    const lw_v6_kitchen_t *k=&w->state.kitchen;
    const resident_view_t *r=&cast.actor[a];
    lw_v6_room_point_t anchor;
    if (w->caps.camera!=LW_V6_SPACE_KITCHEN || p->room!=LW_V6_SPACE_KITCHEN ||
        p->seat!=LW_LIFE_CHAIR || w->paused || !r->visible || !r->last.behind ||
        r->last.kind!=LW_CEL_RISE || r->last.frame!=0 || !t->token ||
        r->last.x!=p->x || r->last.y!=p->y || r->last.opacity!=255 ||
        r->last.token!=t->token || (t->ack!=t->token && r->pending!=t->token) ||
        t->phase!=LW_PHASE_BITE || t->duration_ms!=5300 ||
        t->intent.action!=LW_V6_ADVICE_EAT ||
        t->phase_ms>t->duration_ms || t->canceled || t->suspended ||
        k->phase!=LW_V6_KITCHEN_SERVED || !(k->seated&(1u<<a)) ||
        !k->bites[a] || k->bites[a]>LW_V6_KITCHEN_BITES ||
        (k->recipe!=LW_V6_KITCHEN_MILLET && k->recipe!=LW_V6_KITCHEN_SOUP) ||
        !lw_v6_rooms_chair_point(a,&anchor) || p->x!=anchor.x || p->y!=anchor.y ||
        p->x!=(a?754:643) || p->y!=527) return false;
    /* The native plan can present the end at t==5300 before the controller
     * deducts this bite. It is still the final hold, never index 32. */
    *key=t->phase_ms>=5300u?31u:(t->phase_ms*32u)/5300u;
    return true;
}
static bool bite_paint(unsigned a,const lw_light_scene_t *light)
{
    meal_actor_t *r=&bite_view.view[a];
    const lw_v6_kitchen_t *k=&cast.world->state.kitchen;
    unsigned key=0;
    if (!r->obj || !bite_current(cast.world,a,&key)) return false;
    const unsigned idx=meal_key[a][k->bites[a]==1u][key];
    if (r->shown && r->stamp==idx && r->recipe==k->recipe &&
        memcmp(light,&r->light,sizeof(*light))==0) return true;
    const meal_stamp_t *d=&meal_stamps[idx];
    uint8_t *raw=cast.scratch,*ids=cast.scratch+MEAL_BYTES;
    if ((size_t)d->at+d->n>sizeof(meal_ink) ||
        !lw_cel_expand(ids,MEAL_N,meal_ink+d->at,d->n)) return false;
    const unsigned soup=k->recipe==LW_V6_KITCHEN_SOUP;
    for (unsigned i=0;i<MEAL_N;++i) {
        const unsigned id=ids[i];
        if (id>=sizeof(meal_swatches)/sizeof(meal_swatches[0])) return false;
        const uint16_t pixel=meal_swatches[id][soup];
        raw[2*i]=(uint8_t)pixel;raw[2*i+1]=(uint8_t)(pixel>>8);
        raw[2*MEAL_N+i]=id?255u:0u;
    }
    if (!lw_lighting_rgb565a8(r->pixels,raw,NULL,MEAL_W,MEAL_H,
                             a?721:604,a?363:361,false,light)) return false;
    if (r->src.data) lv_image_cache_drop(&r->src);
    if (!r->shown) {
        r->src=lw_pixel_rgb565_image(r->pixels,MEAL_W,MEAL_H,true);
        lv_image_set_src(r->obj,&r->src);
        visible(r->obj,true);
    } else {
        /* Both old and new hands must be refreshed against the changing soup. */
        const meal_stamp_t *old=&meal_stamps[r->stamp];
        lv_area_t area;
        lv_obj_get_coords(r->obj,&area);
        area.x2=area.x1+((old->x1>d->x1)?old->x1:d->x1)-1;
        area.y2=area.y1+((old->y1>d->y1)?old->y1:d->y1)-1;
        area.x1+=(old->x0<d->x0)?old->x0:d->x0;
        area.y1+=(old->y0<d->y0)?old->y0:d->y0;
        if (lv_obj_invalidate_area(r->obj,&area)!=LV_RESULT_OK) lv_obj_invalidate(r->obj);
    }
    r->shown=true;r->stamp=idx;r->recipe=k->recipe;r->light=*light;
    return true;
}
static void bite_tick(const lw_light_scene_t *light)
{
    const bool linked=lw_v6_meal_pair_sync();
    if (!bite_view.surface) return;
    for (unsigned a=0;a<2;++a) {
        meal_actor_t *r=&bite_view.view[a];
        if ((!linked || !bite_paint(a,light)) && r->shown) {
            visible(r->obj,false);
            r->shown=false;
        }
    }
}
#else
static void bite_dispose(void) {}
static void bite_mount(void) {}
static void bite_tick(const lw_light_scene_t *light) {(void)light;}
#endif

bool lw_v6_meal_pair_sync(void)
{
#if LW_V6_MEAL_ANIMATION
    /* Either view can tick first. Complete a deferred mount before either
     * endpoint chooses an animation frame, not one frame afterwards. */
    if (!lw_v6_meal_dishes_ready()) return false;
    if (bite_view.awaiting_table) bite_mount();
    return cast.world && cast.world->caps.camera==LW_V6_SPACE_KITCHEN &&
           bite_view.surface && bite_view.view[0].obj && bite_view.view[1].obj;
#else
    return false;
#endif
}
