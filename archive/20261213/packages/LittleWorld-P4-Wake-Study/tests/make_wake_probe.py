#!/usr/bin/env python3
"""Generate disposable host-only wake study captures on the pinned revision.
No git commands, file transfers, in-place edits, or board build targets.
"""
import argparse,hashlib
from pathlib import Path

def check(condition,msg):
    if not condition:raise ValueError(msg)

def sha(raw):return hashlib.sha256(raw).hexdigest()

PREVIEW=r'''
/* Diagnostic only. Original LCB1 sleep data is unchanged. The wake
 * sidecar is appended to a temporary host copy of the idle asset solely
 * to test it via the ordinary cache without extending the file whitelist.
 * Never ship the appended test container. */
#ifdef ESP_PLATFORM
#error "This camera probe is not firmware"
#endif
enum { PET_W_HEADER=16+6*74*55*16, PET_W_BYTES=6*96*92,
       PET_W_DATA=PET_W_HEADER+16, PET_W_PERIOD=16*125 };

static int pet_qa_wake_key(room_bed_t *b, lw_file_cache_t *cache)
{
    const lw_cat_life_t *cat=&lw_v52_cat_life;
    if (!cache || cat->phase!=CAT_NAPPING) return -1;
    const uint32_t age=lv_tick_get()-cat->nap_started;
    if (age>=cat->duration) return -1;
    const uint32_t remain=cat->duration-age;
    if (remain>PET_W_PERIOD+2900u) return -1;
    const char *const name=room_bed_names[1];
    room_bed_clip_t *c=&b->clips[2];
    if (c->invalid) return -1;
    if (!c->ready) {
        const uint8_t *p=lw_file_cache_borrow_ready(cache,name,PET_W_HEADER,16);
        if (p) {
            c->ready=memcmp(p,"LCB1",4)==0 &&
                room_bed_u16(p+4)==96 && room_bed_u16(p+6)==92 &&
                room_bed_u16(p+8)==876 && room_bed_u16(p+10)==335 &&
                room_bed_u16(p+12)==16 && room_bed_u16(p+14)==125;
            c->invalid=!c->ready;
            c->w=96; c->h=0; c->x=876; c->y=335; c->attempts=0; c->asked=0;
            lw_file_cache_unborrow(cache,p);
        } else if (!c->attempts || age-c->asked>=1000u) {
            if (c->attempts>=2) c->invalid=true;
            else if (lw_file_cache_prefetch(cache,name,PET_W_HEADER,16)) {
                c->asked=age; ++c->attempts;
            }
        }
    }
    if (!c->ready) return -1;
    /* A complete header alone cannot prove that all 16 cels are readable.
     * Verify the final bytes asynchronously before leaving the normal loop. */
    if (!c->h) {
        const unsigned end=PET_W_DATA+16u*PET_W_BYTES-16u;
        const uint8_t *tail=lw_file_cache_borrow_ready(cache,name,end,16);
        if (tail) {
            c->h=92;
            lw_file_cache_unborrow(cache,tail);
        } else if (!c->attempts || age-c->asked>=1000u) {
            if (c->attempts>=2) c->invalid=true;
            else if (lw_file_cache_prefetch(cache,name,end,16)) {
                c->asked=age; ++c->attempts;
            }
        }
        if (!c->h) return -1;
    }
    if (remain>PET_W_PERIOD) {
        if (remain<=PET_W_PERIOD+650u)
            (void)lw_file_cache_prefetch(cache,name,PET_W_DATA,PET_W_BYTES);
        return -1;
    }
    unsigned k=(PET_W_PERIOD-remain)/125u;
    if ((!b->shown || b->which!=2) && k>1) return -1; /* never skip straight to a late pose */
    return (int)k;
}
'''
MARK='                if (frame_bmp(out,name)) {result=7;break;}'
CAMERA=r'''                const lw_cat_life_t *pet=&lw_v52_cat_life;
                const unsigned phase=(unsigned)pet->phase;
                const uint32_t age=pet->phase==CAT_NAPPING ?
                    lv_tick_get()-pet->nap_started : pet->elapsed;
                /* Diagnostic camera gate only. All simulation ticks and
                 * receipts are retained in the unmodified main loop. */
                if (w->caps.camera==0 && (
                    (pet->phase==CAT_NAPPING && (age<2350u || age+2400u>=pet->duration)) ||
                    (pet->phase==CAT_FROM_BED && age<2450u))) {
                    printf("BED_QA,%u,%u,%u,%u,%u,%d,%d,%u,%u,%u\n",frames,t+50u,
                           phase,age,(unsigned)pet->authored_bed_entry,
                           pet->path_from,pet->path_to,(unsigned)pet->left,pet->duration,pet->rng);
                    if (frame_bmp(out,name)) {result=7;break;}
                }'''

def preview_header(raw):
    check(sha(raw)=='f6c5f21357a8c03e328707ac55c8ab5478be0afbcaa2dd37ee10073557ce73da','Wrong bed player')
    text=raw.decode('utf-8')
    def edit(a,b):
        nonlocal text
        check(text.count(a)==1,'Source mismatch: '+a)
        text=text.replace(a,b)
    edit('room_bed_clip_t clips[2];','room_bed_clip_t clips[3];')
    edit('static bool room_bed_draw(',PREVIEW+'\nstatic bool room_bed_draw(')
    edit('    const room_bed_clip_t *c=&b->clips[which];','''    const int wk=which==1?pet_qa_wake_key(b,cache):-1;
    const char *clip_name=room_bed_names[which];
    const size_t header=wk>=0 ? PET_W_DATA : ROOM_BED_HEADER;
    int light_dx=0,light_dy=0;
    lw_light_scene_t lift;
    if (wk>=0) {
        which=2u;
        frame=(unsigned)wk;
        lift=*scene;
        lift.lamp[0].intensity=(uint16_t)((lift.lamp[0].intensity*(45u+frame)+22u)/45u);
        scene=&lift;
        light_dx=(wk*4+7)/15;
        light_dy=(wk*3+7)/15;
    }
    const room_bed_clip_t *c=&b->clips[which];''')
    edit('const size_t off=ROOM_BED_HEADER+frame*bytes;','const size_t off=header+frame*bytes;')
    text=text.replace('cache,room_bed_names[which],off,bytes','cache,clip_name,off,bytes')
    edit('return b->shown && b->which==(int)which;','return b->shown && (b->which==(int)which || (wk>=0 && b->which==1));')
    edit('(int)c->x,(int)c->y,false,scene','(int)c->x-light_dx,(int)c->y-light_dy,false,scene')
    edit('const unsigned next=which==0 ?','if (which>0) printf("WAKE_DRAW,%u,%d,%u,%u,%u\\n",lv_tick_get(),wk,lw_v52_cat_life.duration,lv_tick_get()-lw_v52_cat_life.nap_started,frame);'+
         '\n    const unsigned next=which!=1 ?')
    edit('cache,room_bed_names[which],ROOM_BED_HEADER+next*bytes,bytes','cache,clip_name,header+next*bytes,bytes')
    return text


def generate(repo,dest):
    if dest.exists() or dest.is_symlink():
        raise ValueError('Use a fresh host-only directory')
    src=repo/'firmware/components/lw_ui/src'
    bed=(src/'lw_v52_room_bed.h').read_text('utf-8').encode()
    room=(src/'lw_v51_room.c').read_text('utf-8').encode()
    host=(repo/'host/v6_host.c').read_text('utf-8')
    check(sha(room)=='afe3951bb103823a9f1b3082936602f1d96ecf5f46f7359eddeff4ea52ab5ca4','Expected stock room source')
    check(sha(host.encode())=='0d3d54224931b206dd9c2060b0b227b9c3e53a2dbc14599213b811495655879b','Expected stock host source')
    check(host.count(MARK)==1 and host.count('#include "v6_host.h"')==1,'Capture site changed')
    host=host.replace('#include "v6_host.h"','#include "v6_host.h"\n#include "lw_v52_cat_life.h"')
    capture=host.replace(MARK,CAMERA).encode()
    study=preview_header(bed).encode()
    check(sha(study)=='21a0dd43515775fcff442ced9856eabd5356ef64c2fc5476bb2154c738db5c08','Study mismatch')
    check(sha(capture)=='e648a0086bc7d98acde0b2d63507f016d85ebf44d926cf9f3ad6aaf4b114e48d','Recorder mismatch')
    for name,player in [('control',bed),('experiment',study)]:
        folder=dest/name
        folder.mkdir(parents=True,exist_ok=False)
        for k,v in [('lw_v51_room.c',room),('lw_v52_room_bed.h',player),('v6_host_pet.c',capture)]:
            with (folder/k).open('xb')as fp:fp.write(v)
            print(name,k,sha(v))

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('stock_checkout',type=Path)
    p.add_argument('new_test_directory',type=Path)
    a=p.parse_args()
    generate(a.stock_checkout,a.new_test_directory)

if __name__=='__main__':main()
