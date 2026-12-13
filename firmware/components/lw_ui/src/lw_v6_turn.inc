/* TAKE last five / PUT first five. No new action, clock, file or heap.
 * Each key composes original directional poses and freshly drawn hands,
 * book and tailoring in the cast's existing scratch, before shared light.
 * The original pose is used if the source profile is not recognized. */
#ifndef LW_V6_READER_TURN
#define LW_V6_READER_TURN 1
#endif
#if LW_V6_READER_TURN
enum { TURN_W=132, TURN_H=210, TURN_N=TURN_W*TURN_H, TURN_BYTES=3*TURN_N };
_Static_assert(TURN_BYTES+130*196*3<=LW_CEL_MAX_BYTES,"book turn scratch");
typedef struct { uint8_t kind,key,sx,sy,w,h,x,y; } turn_cut_t;
typedef struct { uint8_t first,count; uint16_t pos,n; } turn_step_t;
#include "lw_v6_turn_ink.inc"

static const lw_cel_clip_t turn_shape={.w=TURN_W,.h=TURN_H,.ax=54,.ay=210,.count=1,.ms=102};
static int turn_choose(const lw_cel_bank_t *b,const lw_life_pose_t *v)
{
    if (v->actor!=1 || v->room!=0 || v->frame>=16 ||
        !((v->kind==LW_CEL_TAKE && v->frame>=11) ||
          (v->kind==LW_CEL_PUT && v->frame<=4))) return -1;
    if (!b || b->crc!=0x1a78bfaau || b->bytes!=3732479u) return -1;
    const lw_cel_clip_t *c=&b->clips[1][v->kind];
    if (!c->block || c->w!=130 || c->h!=196 || c->ax!=50 || c->ay!=196 ||
        c->count!=16 || c->ms!=102) return -1;
    return v->kind==LW_CEL_TAKE ? (int)v->frame-11 : 4-(int)v->frame;
}
static bool turn_frame(const lw_cel_bank_t *b,int key,uint8_t *dst)
{
    if (key<0 || key>=(int)(sizeof(turn_steps)/sizeof(*turn_steps))) return false;
    const turn_step_t *step=&turn_steps[key];
    if ((unsigned)step->first+step->count>sizeof(turn_cuts)/sizeof(*turn_cuts) ||
        (size_t)step->pos+step->n>sizeof(turn_ink)) return false;
    uint8_t *aux=dst+TURN_BYTES;
    unsigned prev_kind=LW_CEL_COUNT,prev_key=0;
    memset(dst,0,TURN_BYTES);
    for (unsigned i=0;i<step->count;++i) {
        const turn_cut_t *cut=&turn_cuts[step->first+i];
        if (cut->kind>=LW_CEL_COUNT) return false;
        const lw_cel_clip_t *c=&b->clips[1][cut->kind];
        if (cut->sx+cut->w>c->w || cut->sy+cut->h>c->h ||
            cut->x+cut->w>TURN_W || cut->y+cut->h>TURN_H) return false;
        if (prev_kind!=cut->kind || prev_key!=cut->key) {
            if (!lw_cel_frame(c,cut->key,aux,LW_CEL_MAX_BYTES-TURN_BYTES)) return false;
            prev_kind=cut->kind;prev_key=cut->key;
        }
        const unsigned n=(unsigned)c->w*c->h;
        for (unsigned y=0;y<cut->h;++y) {
            unsigned src=((unsigned)cut->sy+y)*c->w+cut->sx;
            unsigned out=((unsigned)cut->y+y)*TURN_W+cut->x;
            memcpy(dst+2u*out,aux+2u*src,2u*cut->w);
            memcpy(dst+2u*TURN_N+out,aux+2u*n+src,cut->w);
        }
    }
    if (!step->n) return true;
    if (!lw_cel_expand(aux,TURN_N,turn_ink+step->pos,step->n)) return false;
    for (unsigned i=0;i<TURN_N;++i) {
        const unsigned index=aux[i];
        if (!index) continue;
        if (index>sizeof(turn_colors)/sizeof(*turn_colors)) return false;
        uint16_t pixel=turn_colors[index-1u];
        dst[2u*i]=(uint8_t)pixel;dst[2u*i+1]=(uint8_t)(pixel>>8);
        dst[2u*TURN_N+i]=index==1u ? 0u:255u;
    }
    return true;
}
#endif
