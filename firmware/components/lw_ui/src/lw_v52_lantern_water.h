/* Broken lamp reflections in the stone below the right lantern.
 * No new clock, RNG, actor state, SD files or full-screen intermediate.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lw_pixel_utils.h"
#include "lw_v52_rain_motion.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <string.h>

enum { LW_GL_X=700, LW_GL_Y=436, LW_GL_W=128, LW_GL_H=112, LW_GL_MS=88 };
typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    uint8_t *pixels;
    uint32_t begun, updated;
    uint8_t mode;
    bool failed, lantern, stone;
    uint32_t warm_drops;
} lw_glint_t;

static void lw_glint_mount(lw_glint_t *g, lv_obj_t *parent)
{
    g->object = lv_image_create(parent);
    if (!g->object) return;
    lv_obj_remove_flag(g->object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g->object, LV_OBJ_FLAG_HIDDEN);
    lv_image_set_antialias(g->object, false);
    lv_obj_set_pos(g->object, LW_GL_X, LW_GL_Y);
}

static void lw_glint_release(lw_glint_t *g)
{
    if (g->object) {
        lv_image_set_src(g->object, NULL);
        lv_obj_delete(g->object);
    }
    if (g->pixels) {
        lv_image_cache_drop(&g->image);
        free(g->pixels);
    }
    memset(g, 0, sizeof(*g));
}

/* Reject substitutes, daylight and blank V6 test cards. The glass, not the
 * sky model or appearance of a weather file, is the source of warm light. */
static bool lw_glint_lit(const lv_image_dsc_t *plate)
{
    if (!plate || !plate->data || plate->header.cf!=LV_COLOR_FORMAT_RGB565 ||
        plate->header.w!=1024 || plate->header.h!=600 || plate->header.stride!=2048 ||
        plate->data_size<1024u*600u*2u) return false;
    const uint16_t *src=(const uint16_t *)plate->data;
    unsigned lit=0;
    for (unsigned y=75;y<=95;y+=5) for (unsigned x=775;x<=789;x+=3) {
        const uint16_t p=src[1024*y+x];
        lit+=((p>>11)>=27u && ((p>>5)&63u)>=27u && (p&31u)<25u);
    }
    return lit>=6;
}

/* Only after the lamp and RGB565 descriptor have passed validation.
 * Check the spatial contrast of two neighbouring stones, not a file CRC.
 * This accepts local flower/ivy revisions but rejects the day plate,
 * translated layouts and the two incompatible baked rain paintings. */
static bool lw_glint_stone(const lv_image_dsc_t *plate)
{
    const uint16_t *src=(const uint16_t *)plate->data;
    unsigned upper=0,lower=0;
    for (unsigned y=452;y<=464;y+=4) for (unsigned x=752;x<=808;x+=8) {
        const uint16_t p=src[1024*y+x];
        unsigned r=p>>11,g=(p>>5)&63,b=p&31;
        upper+=r>=14u && r<=24u && r>b && g>=19u && g<=35u;
    }
    for (unsigned y=511;y<=531;y+=5) for (unsigned x=728;x<=792;x+=8) {
        const uint16_t p=src[1024*y+x];
        unsigned r=p>>11,g=(p>>5)&63,b=p&31;
        lower+=r>=5u && r<=12u && g>=12u && g<=23u && b>=11u && b>=r+3u;
    }
    return upper>=24u && lower>=36u;
}

/* Existing streaks cross a short cone around the actual lantern. No extra
 * moving nodes; restore their original color when they leave the light. */
static void lw_glint_drop(lw_glint_t *g, lv_obj_t *drop, unsigned i, int x, int y, bool enabled)
{
    const int dx=x-781, dy=y-92;
    const bool warm=enabled && g->lantern && dx*dx*2+dy*dy<=130*130;
    const uint32_t bit=UINT32_C(1)<<i;
    if (warm==((g->warm_drops&bit)!=0)) return;
    g->warm_drops^=bit;
    lv_obj_set_style_bg_color(drop,lv_color_hex(warm ? (i%3==0 ? 0xffeac1 : 0xffcb8c) :
                                               (i%3==0 ? 0xd9edff : 0xaec8df)),0);
}

static int lw_glint_wave(unsigned phase)
{
    unsigned t=phase&127u;
    return (int)(t<=64u?t:128u-t)-32;
}

static unsigned lw_glint_hash(unsigned n)
{
    n^=n>>16; n*=UINT32_C(0x7feb352d); n^=n>>15;
    return n;
}

/* Distinct, separated traces on the compatible baked-rain stones and
 * the aligned storm painting. Gaps are mortar, not surfaces to gloss.
 * Each knot stores y, perspective-projected light axis and half width.
 * Coordinates deliberately stay below both pairs of shoes and all pets. */
typedef struct { uint16_t y, x, half; } lw_glint_knot_t;
static bool lw_glint_profile(bool storm,bool stone,int y,int *axis,int *span)
{
    static const lw_glint_knot_t ordinary[]={
        {436,732,19},{440,734,29},{444,740,0},{448,753,0},
        {452,769,24},{458,777,42},{466,780,31},{472,775,0},
        {482,746,0},{488,740,26},{494,748,38},{498,759,0},
        {502,765,0},{506,767,31},{516,759,49},{526,766,59},
        {536,773,46},{542,777,27},{546,777,0}};
    static const lw_glint_knot_t thunder[]={
        {436,734,30},{440,741,32},{444,743,0},{448,757,0},
        {452,772,36},{460,774,42},{468,764,38},{474,762,0},
        {480,741,0},{486,746,34},{492,749,40},{498,752,0},
        {502,753,0},{506,754,39},{516,755,48},{526,763,54},
        {536,775,38},{542,776,23},{546,779,0}};
    /* V6 shares a single stone layout across rain and storm. Its unpainted
     * ground has different seams from BOTH pre-lit compatibility scenes. */
    static const lw_glint_knot_t live[]={
        {436,732,22},{440,736,26},{444,733,0},{448,771,0},
        {452,778,30},{458,782,42},{466,778,34},{472,775,0},
        {480,745,0},{486,744,31},{492,748,43},{498,751,0},
        {502,775,0},{508,773,35},{516,770,51},{524,763,55},
        {532,765,43},{540,767,31},{546,762,0}};
    const lw_glint_knot_t *k=stone?live:storm?thunder:ordinary;
    const unsigned count=stone?sizeof(live)/sizeof(live[0]):
                         storm?sizeof(thunder)/sizeof(thunder[0]):sizeof(ordinary)/sizeof(ordinary[0]);
    for (unsigned j=1;j<count;++j) {
        if (y>k[j].y) continue;
        const int d=k[j].y-k[j-1].y, t=y-k[j-1].y;
        *axis=k[j-1].x+(k[j].x-k[j-1].x)*t/d;
        *span=k[j-1].half+(k[j].half-k[j-1].half)*t/d;
        return *span>5;
    }
    return false;
}

/* A drop passing through a reflected band bends it locally. The same
 * ripple state draws the bright rim immediately above this layer. */
static int lw_glint_disturb(const lw_v52_rain_motion_t *rain, int x, int y)
{
    int offset=0;
    for (unsigned i=0;i<LW_RAIN_RIPPLES;++i) {
        const lw_rain_ripple_t *r=rain->rings+i;
        if (!r->frame || !r->alpha || abs(y-r->y)>7 || abs(x-r->x)>22) continue;
        const int distance=abs(x-r->x)+3*abs(y-r->y)-r->frame;
        if (abs(distance)<5) offset+=distance*(int)r->alpha/80;
    }
    return offset;
}

static void lw_glint_paint(lw_glint_t *g,const lv_image_dsc_t *plate,
                           const lw_v52_rain_motion_t *rain,unsigned age,bool storm)
{
    const int width=LW_GL_W;
    const uint16_t *src=(const uint16_t *)plate->data;
    uint16_t *color=(uint16_t *)g->pixels;
    uint8_t *alpha=g->pixels+2*LW_GL_W*LW_GL_H;
    memset(alpha,0,LW_GL_W*LW_GL_H);
    const unsigned phase=age/(storm?21u:31u);
    /* Motion is coherent along a shallow wavefront. A 2x2 sampling grid
     * follows the painting's pixel clusters rather than white-noise shimmer. */
    for (int row=0;row<LW_GL_H;row+=2) {
        const int y=LW_GL_Y+row;
        int axis,span;
        if (!lw_glint_profile(storm,g->stone,y,&axis,&span)) continue;
        const unsigned hash=lw_glint_hash((unsigned)y*39u);
        const int surf=lw_glint_wave(phase*2u+row*7u+(hash&15u));
        const int wobble=lw_glint_wave(phase+row*3u+17u);
        const int center=axis+surf/6+wobble/7+((int)(hash%13u)-6);
        const int core=7+(int)((hash>>6)%13u)+surf/11;
        const int skew=(int)((hash>>17)%11u)-5;
        /* Break the vertical path into islands. Neither rail is a mirror
         * of its mate. The near lip loses intensity as it leaves the water. */
        const int notch=center+((int)((hash>>11)%31u)-15)+wobble/8;
        const int fall=y<502?70:y>530?100-3*(y-530):100;
        const int row_light=78+(int)((hash>>22)%39u);
        const int first=axis-span<LW_GL_X?0:(axis-span-LW_GL_X)&~1;
        const int right=axis+span<LW_GL_X+width?axis+span-LW_GL_X:width;
        for (int col=first;col<right;col+=2) {
            const int x=LW_GL_X+col;
            const int edge=span-abs(x-axis);
            if (edge<=0) continue;
            const int kink=lw_glint_disturb(rain,x,y);
            const int dx=abs(x-center+kink);
            const int wing=core+(x<center?-skew:skew);
            const int crest=lw_glint_wave(phase+row*13u+col/3u+(hash&63u));
            const unsigned fleck=lw_glint_hash((unsigned)(x/(5+(int)(hash%6u)))+hash);
            const int shard=(int)(fleck&15u);
            const int fringe=20*edge/span;
            const int focus=dx>=wing?0:(wing-dx)*84/wing;
            int strand=crest+shard>11 && dx<wing+8 ? (crest+shard-11)*2 : 0;
            if (strand>46) strand=46;
            int opacity=(fringe+focus+strand)*fall*row_light/10000;
            /* The gaps move with the same phase, never fresh random noise. */
            const int gap=abs(x-notch+kink/2);
            if (gap<4) opacity=opacity*(1+gap)/5;
            if ((fleck>>4)%5u==0) opacity=opacity*2/5;
            if (edge<6) opacity=opacity*edge/6;
            if (opacity<4) continue;
            const unsigned layer=(unsigned)(row*width+col);
            const int shift=(surf+crest)/24+kink;
            const int sy=y+(wobble+surf)/25;
            const uint16_t sample=src[(unsigned)(sy*1024+x+shift)];
            const int red=sample>>11;
            uint16_t tint;
            if (g->stone) {
                /* The V6 plate starts dry. Warm specular shards sit on the
                 * lamp-facing faces; don't mirror dry colour or glaze moss. */
                const uint16_t ground=src[1024*y+x];
                if ((ground>>11)<5u || (ground&31u)<10u) continue;
                tint=focus+strand>84?0xff15:focus+strand>34?0xfe2e:0xeccc;
                opacity=opacity*(storm?102:83)/100;
                if (y<475) opacity=opacity*3/4;
            } else if (storm) {
                /* The storm source already carries an amber path. Refract
                 * it in short rows instead of painting a second bright path. */
                tint=sample;
                opacity=opacity*7/5;
                if (strand>16 && red>=16) {tint=0xff54;opacity=opacity*2/3;}
            } else {
                tint=focus+strand>80?0xff13:focus+strand>33?0xfdcd:0xec89;
                opacity=opacity*(128+red)/100;
            }
            if (opacity>165) opacity=165;
            color[layer]=color[layer+1]=color[layer+width]=color[layer+width+1]=tint;
            alpha[layer]=alpha[layer+1]=alpha[layer+width]=alpha[layer+width+1]=(uint8_t)opacity;
        }
    }
}

static void lw_glint_update(lw_glint_t *g,const lv_image_dsc_t *plate,
                            const lw_v52_rain_motion_t *rain,bool enabled,bool storm,bool night,uint32_t now)
{
    if (!g->object || g->failed) return;
    const bool valid=enabled && plate && plate->data && plate->header.cf==LV_COLOR_FORMAT_RGB565 &&
        plate->header.w==1024 && plate->header.h==600 && plate->header.stride==2048 &&
        plate->data_size>=1024u*600u*2u && night && g->lantern;
    const uint8_t mode=valid?(uint8_t)((g->stone?3u:1u)+(unsigned)storm):0u;
    if (mode!=g->mode) {
        g->mode=mode;
        g->begun=g->updated=now;
        lv_obj_add_flag(g->object, LV_OBJ_FLAG_HIDDEN);
    }
    if (!mode || now-g->updated<LW_GL_MS) return;
    g->updated=now;
    if (!g->pixels) {
        g->pixels=lw_pixel_alloc(3u*LW_GL_W*LW_GL_H);
        if (!g->pixels) {g->failed=true;return;}
        memset(g->pixels,0,3u*LW_GL_W*LW_GL_H);
        g->image=lw_pixel_rgb565_image(g->pixels,LW_GL_W,LW_GL_H,true);
        lv_image_set_src(g->object,&g->image);
    }
    const unsigned age=now-g->begun;
    lw_glint_paint(g,plate,rain,age,storm);
    lv_image_cache_drop(&g->image);
    const unsigned opacity=age>=352u ? 255u : age*255u/352u;
    if (lv_obj_get_style_image_opa(g->object,0)!=opacity)
        lv_obj_set_style_image_opa(g->object,(lv_opa_t)opacity,0);
    lv_obj_remove_flag(g->object,LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(g->object);
}
