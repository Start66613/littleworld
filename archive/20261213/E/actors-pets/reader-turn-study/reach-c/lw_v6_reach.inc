/* Early TAKE / late PUT: the shelf uses the existing 36x40 vacancy mask;
 * it never swaps in the painted-in lilac book while the reader is away.
 * The held and shelved versions are drawn by the same ink generator.
 * The phase, duration, original shelf cut and resident foot are read-only. */
#ifndef LW_V6_READER_REACH
#define LW_V6_READER_REACH 1
#endif
#if LW_V6_READER_REACH
enum { REACH_W=128,REACH_H=198,REACH_PIXELS=REACH_W*REACH_H,REACH_BYTES=3*REACH_PIXELS,
       REACH_PROP_BYTES=3*36*40,REACH_KEYS=9 };
_Static_assert(REACH_BYTES+130*196*3<=LW_CEL_MAX_BYTES,"shelf reach scratch");
typedef struct { uint8_t kind,key,sx,sy,w,h,x,y; } reach_cut_t;
typedef struct { uint8_t first,count,x,y,w,h; uint16_t pos,n; } reach_step_t;
#include "lw_v6_reach_ink.inc"
_Static_assert(sizeof(reach_steps)/sizeof(*reach_steps)==REACH_KEYS+1,"shelf key count");
static const lw_cel_clip_t reach_shape={.w=REACH_W,.h=REACH_H,.ax=50,.ay=198,.count=1,.ms=102};
static struct {
    lw_light_scene_t light;
    uint8_t shelf;
    bool ready;
} reach_cache;

/* Reject a different edition, or a cropped/missing dependent pose.
 * One check on a fresh room bind, not per frame. */
static bool reach_profile(const lw_cel_bank_t *b)
{
    if (!cast.spine || !cast.book || cast.prop.data!=cast.book ||
        cast.prop.data_size!=REACH_PROP_BYTES || !b ||
        b->crc!=0x1a78bfaau || b->bytes!=3732479u) return false;
    static const uint8_t spec[][8]={
        {0,LW_CEL_SPINE,36,40,25,31,1,110},
        {1,0,100,198,51,198,22,125}, {1,4,90,203,44,203,8,100},
        {1,7,94,202,48,201,8,100}, {1,8,96,201,50,198,8,100},
        {1,LW_CEL_TAKE,130,196,50,196,16,102},
        {1,LW_CEL_PUT,130,196,50,196,16,102}
    };
    for (size_t i=0;i<sizeof(spec)/sizeof(*spec);++i) {
        const uint8_t *s=spec[i];
        const lw_cel_clip_t *c=&b->clips[s[0]][s[1]];
        if (!c->block || c->w!=s[2] || c->h!=s[3] || c->ax!=s[4] ||
            c->ay!=s[5] || c->count!=s[6] || c->ms!=s[7]) return false;
    }
    return true;
}

static int reach_choose(const lw_life_pose_t *v)
{
    if (!reach_cache.ready || v->actor!=1 || v->room!=0 || v->frame>=16 ||
        v->x!=836 || v->y!=418) return -1;
    if (v->kind==LW_CEL_TAKE && v->frame<REACH_KEYS) return (int)v->frame;
    if (v->kind==LW_CEL_PUT && v->frame>=16-REACH_KEYS) return 15-(int)v->frame;
    return -1;
}

static bool reach_stamp(const reach_step_t *s,uint8_t *dst,unsigned w,unsigned h,
                        uint8_t *aux,unsigned room)
{
    if (!s->n) return true;
    const unsigned total=(unsigned)s->w*s->h;
    if (s->x+s->w>w || s->y+s->h>h || total>room ||
        (size_t)s->pos+s->n>sizeof(reach_ink) ||
        !lw_cel_expand(aux,total,reach_ink+s->pos,s->n)) return false;
    for (unsigned y=0;y<s->h;++y) {
        unsigned out=((unsigned)s->y+y)*w+s->x;
        for (unsigned x=0;x<s->w;++x,++out) {
            const unsigned id=*aux++;
            if (!id) continue;
            if (id>sizeof(reach_colors)/sizeof(*reach_colors)) return false;
            uint16_t p=reach_colors[id-1u];
            dst[2u*out]=(uint8_t)p;dst[2u*out+1]=(uint8_t)(p>>8);
            dst[2u*w*h+out]=id==1u?0u:255u;
        }
    }
    return true;
}

static bool reach_frame(const lw_cel_bank_t *bank,int key,uint8_t *dst)
{
    if (key<0 || key>=REACH_KEYS) return false;
    const reach_step_t *s=&reach_steps[key];
    if ((unsigned)s->first+s->count>sizeof(reach_cuts)/sizeof(*reach_cuts)) return false;
    uint8_t *aux=dst+REACH_BYTES;
    unsigned kind=LW_CEL_COUNT,id=0;
    memset(dst,0,REACH_BYTES);
    for (unsigned i=0;i<s->count;++i) {
        const reach_cut_t *r=&reach_cuts[s->first+i];
        if (r->kind>=LW_CEL_COUNT) return false;
        const lw_cel_clip_t *c=&bank->clips[1][r->kind];
        if (r->sx+r->w>c->w || r->sy+r->h>c->h ||
            r->x+r->w>REACH_W || r->y+r->h>REACH_H) return false;
        if (kind!=r->kind || id!=r->key) {
            if (!lw_cel_frame(c,r->key,aux,LW_CEL_MAX_BYTES-REACH_BYTES)) return false;
            kind=r->kind;id=r->key;
        }
        const unsigned pixels=(unsigned)c->w*c->h;
        for (unsigned y=0;y<r->h;++y) {
            unsigned src=((unsigned)r->sy+y)*c->w+r->sx;
            unsigned out=((unsigned)r->y+y)*REACH_W+r->x;
            memcpy(dst+2u*out,aux+2u*src,2u*r->w);
            memcpy(dst+2u*REACH_PIXELS+out,aux+2u*pixels+src,r->w);
        }
    }
    /* Bridge the rose-black idle and the cooler rear braid. Only the
     * exact two hair inks shift; no global hue rotation or rescaling. */
    if (key==1 || key==3) {
        for (unsigned j=0;j<118u*REACH_W;++j) {
            uint8_t *pair=dst+2u*j;
            uint16_t c=(uint16_t)(pair[0]|((uint16_t)pair[1]<<8));
            if (c==0x39c6u) c=key==1?0x41c7u:0x31a6u;
            else if (key==1 && c==0x2124u) c=0x2925u;
            else continue;
            pair[0]=(uint8_t)c;pair[1]=(uint8_t)(c>>8);
        }
    }
    return reach_stamp(s,dst,REACH_W,REACH_H,aux,LW_CEL_MAX_BYTES-REACH_BYTES);
}

static void reach_install(const uint8_t *src)
{
    if (memcmp(cast.book,src,REACH_PROP_BYTES)==0) return;
    lv_image_cache_drop(&cast.prop);
    memcpy(cast.book,src,REACH_PROP_BYTES);
    if (cast.spine) lv_obj_invalidate(cast.spine);
}

/* Light points have a trailing alignment byte on supported ABIs. That
 * byte is not a lamp parameter and must not re-invalidate a still slot. */
static bool reach_same_light(const lw_light_scene_t *a,const lw_light_scene_t *b)
{
    if (a->ambient_r!=b->ambient_r || a->ambient_g!=b->ambient_g ||
        a->ambient_b!=b->ambient_b || a->lamp_count!=b->lamp_count ||
        a->lamp_count>3u) return false;
    for (unsigned i=0;i<a->lamp_count;++i) {
        const lw_light_point_t *u=&a->lamp[i],*v=&b->lamp[i];
        if (u->x!=v->x || u->y!=v->y || u->depth!=v->depth || u->radius!=v->radius ||
            u->intensity!=v->intensity || u->r!=v->r || u->g!=v->g || u->b!=v->b) return false;
    }
    return true;
}

static void reach_shelf(bool present,const lw_light_scene_t *light)
{
    const unsigned state=present?1u:2u;
    if (reach_cache.ready &&
        (reach_cache.shelf!=state || !reach_same_light(&reach_cache.light,light))) {
        const lw_cel_clip_t *c=&cast.world->bank->clips[0][LW_CEL_SPINE];
        uint8_t *buf=cast.scratch,*lit=buf+REACH_PROP_BYTES;
        if (lw_cel_frame(c,0,buf,REACH_PROP_BYTES) &&
            (!present || reach_stamp(&reach_steps[REACH_KEYS],buf,36,40,
                                    lit,LW_CEL_MAX_BYTES-REACH_PROP_BYTES)) &&
            lw_lighting_rgb565a8(lit,buf,NULL,36,40,898,326,false,light)) {
            reach_install(lit);
            reach_cache.shelf=(uint8_t)state;
            reach_cache.light=*light;
        } else {
            reach_cache.ready=false;
        }
    }
    if (!reach_cache.ready && reach_cache.shelf) {
        const lw_cel_clip_t *c=&cast.world->bank->clips[0][LW_CEL_SPINE];
        if (lw_cel_frame(c,0,cast.scratch,REACH_PROP_BYTES)) reach_install(cast.scratch);
        reach_cache.shelf=0;
    }
    visible(cast.spine,reach_cache.ready || present);
}
#endif
