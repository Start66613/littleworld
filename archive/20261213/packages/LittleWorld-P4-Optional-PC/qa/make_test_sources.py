#!/usr/bin/env python3
"""Build disposable, isolated camera source files for Windows validation.
The normal scene, drawing and scheduler sources stay untouched.
"""
import argparse,hashlib
from pathlib import Path

def check(condition,msg):
    if not condition:raise ValueError(msg)

def sha(raw):return hashlib.sha256(raw).hexdigest()

def trace_storage(buf):
 source=buf.decode('utf8')
 def edit(key,text):
  nonlocal source
  assert source.count(key)==1,key
  source=source.replace(key,key+text)
 edit('e->pins++; e->used=++c->clock; c->stats.hits++; c->stats.borrows++;',r'''
            if (!strcmp(e->key.file,"weather/room-cat-wake.lwbm"))
                printf("WAKE_LOAN,1,%u,%u,%u\n",(unsigned)e->key.bytes,e->pins,(unsigned)c->generation);''')
 edit('if (e->pins) e->pins--;',r'''
        if (!strcmp(e->key.file,"weather/room-cat-wake.lwbm"))
            printf("WAKE_LOAN,2,%u,%u,%u\n",(unsigned)e->key.bytes,e->pins,(unsigned)c->generation);''')
 edit('lock(c); c->generation++; c->head=c->count=0;',r'''
    for (unsigned wake_i=0;wake_i<ENTRIES;++wake_i) {
        const entry_t *e=&c->entries[wake_i];
        if (e->state && !strcmp(e->key.file,"weather/room-cat-wake.lwbm"))
            printf("WAKE_LOAN,3,%u,%u,%u\n",(unsigned)e->key.bytes,e->pins,(unsigned)c->generation);
    }''')
 return source.encode()

PROFILE=r'''
/* Disposable Windows instrumentation, not part of the proposed header. */
#ifndef _WIN32
#error Windows trace only
#endif
#include <windows.h>
static bool room_bed_draw(room_bed_t *b, lw_file_cache_t *cache, unsigned which,
                          unsigned frame, const lw_light_scene_t *scene, unsigned key)
{
    const int old=b->which,prior=b->frame;
    LARGE_INTEGER t0,t1,hz;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&t0);
    bool done=room_bed_draw_probe(b,cache,which,frame,scene,key);
    QueryPerformanceCounter(&t1);
    const uint32_t age=which==1 ? lv_tick_get()-lw_v52_cat_life.nap_started:0;
    const uint32_t duration=lw_v52_cat_life.duration;
    const unsigned elapsed=(unsigned)((t1.QuadPart-t0.QuadPart)*1000000LL/hz.QuadPart);
    if (which==1 && done && (old!=b->which || prior!=b->frame))
        printf("WAKE_DRAW,%u,%d,%u,%u,%d\n",lv_tick_get(),b->which==2 ? b->frame:-1,
              duration,age,b->frame);
    if (which==1 && age+5700u>=duration)
        printf("WAKE_COST,%u,%d,%d,%u,%u,%u,%u\n",age,b->which,b->frame,elapsed,
             (unsigned)GetCurrentThreadId(),(unsigned)sizeof(*b),(unsigned)(old!=b->which || prior!=b->frame));
    return done;
}
'''
MEMORY=r'''
                if (w->caps.camera==0 && (pet->phase==CAT_NAPPING || pet->phase==CAT_FROM_BED ||
                         pet->phase==CAT_TO_BED || pet->phase==CAT_WALK)) {
                    lw_file_cache_stats_t diag=lw_v52_weather_art_stats();
                    printf("WAKE_MEM,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                      frames,t+50u,phase,age,pet->duration,
                      (unsigned)diag.budget_bytes,(unsigned)diag.resident_bytes,
                      (unsigned)diag.peak_bytes,(unsigned)diag.pending,(unsigned)diag.loading,
                      diag.reads,diag.failures,diag.evictions,diag.queue_drops,diag.borrows,diag.borrow_misses);
                }
'''
SWITCH=r'''
                /* Only request scene changes in this standalone diagnostic.
                 * No pet state, clocks, renderer flags or path writes. */
                {
                    static int progress=0;
                    static unsigned next_t=0;
                    static int last=-1;
                    const char *route=getenv("LW_WAKE_HOP");
                    const int early=route && !strcmp(route,"early");
                    const int active=route && !strcmp(route,"active");
                    lw_life_metrics_t hopm={0};
                    lw_v6_metrics(&hopm);
                    if ((int)w->caps.camera!=last && (progress || pet->phase==CAT_NAPPING)) {
                        last=(int)w->caps.camera;
                        printf("WAKE_HOP,%u,%u,%u,%u,%u,%d,%u\n",
                            frames,phase,age,pet->duration,w->caps.camera,progress,0u);
                    }
                    if (!progress && (early||active) && !hopm.transitioning && w->caps.camera==0 &&
                        pet->phase==CAT_NAPPING && age<pet->duration &&
                        pet->duration-age<=(early ? 3600u : 1650u)) {
                        if (lw_v6_switch(LW_V6_SPACE_KITCHEN)) {
                            progress=1; next_t=t+200u;
                            printf("WAKE_HOP,%u,%u,%u,%u,%u,%d,%u\n",
                                frames,phase,age,pet->duration,w->caps.camera,progress,1u);
                        }
                    } else if (progress==1 && w->caps.camera==2 && !hopm.transitioning && t>=next_t) {
                        if (lw_v6_switch(LW_V6_SPACE_LIVING)) {
                            progress=2;
                            printf("WAKE_HOP,%u,%u,%u,%u,%u,%d,%u\n",
                                frames,phase,age,pet->duration,w->caps.camera,progress,1u);
                        }
                    }
                }
'''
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
MARK='                if (frame_bmp(out,name)) {result=7;break;}'

def generate(repo,preview,dest,pressure=False):
    if dest.exists() or dest.is_symlink():
        raise ValueError('Choose a new host-only folder')
    fw=repo/'firmware/components'
    ui=fw/'lw_ui/src'
    room=(ui/'lw_v51_room.c').read_text('utf-8').encode()
    old=(ui/'lw_v52_room_bed.h').read_text('utf-8')
    trial=preview.read_text('utf-8')
    storage=(fw/'lw_storage/src/lw_storage.c').read_text('utf-8').encode()
    host=(repo/'host/v6_host.c').read_text('utf-8')
    check(sha(room)=='afe3951bb103823a9f1b3082936602f1d96ecf5f46f7359eddeff4ea52ab5ca4','Wrong room')
    check(sha(old.encode())=='f6c5f21357a8c03e328707ac55c8ab5478be0afbcaa2dd37ee10073557ce73da','Wrong bed source')
    check(sha(trial.encode())=='af09cd86744fe721f09c36191607ead255a8b164f1eba992de4c415cf4416cb8','Wrong optional header')
    check(sha(storage)=='38c7027f2375b204c782f6ae5b955253b4dd97f278696f74039bf93550fb1957','Wrong storage')
    check(sha(host.encode())=='0d3d54224931b206dd9c2060b0b227b9c3e53a2dbc14599213b811495655879b','Wrong host')
    if pressure:storage=trace_storage(storage)
    host=host.replace('#include "v6_host.h"','#include "v6_host.h"\n#include "lw_v52_cat_life.h"\n#include "lw_v52_weather_art.h"')
    at='                /* Diagnostic camera gate only.'
    check(host.count(MARK)==1 and CAMERA.count(at)==1,'No recorder site')
    host=host.replace(MARK,CAMERA).replace(at,MEMORY+(SWITCH if pressure else '')+at)
    for name,header in [('control',old),('experiment',trial)]:
        folder=dest/name
        folder.mkdir(parents=True,exist_ok=False)
        header=header.replace('static bool room_bed_draw(','static bool room_bed_draw_probe(')+PROFILE
        for k,v in [('lw_v51_room.c',room),('lw_storage.c',storage),
                    ('lw_v52_room_bed.h',header.encode()),('v6_host_pet.c',host.encode())]:
            with (folder/k).open('xb')as fp:fp.write(v)
            print(name,k,sha(v))

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('clean_tree',type=Path)
    p.add_argument('preview_header',type=Path)
    p.add_argument('fresh_directory',type=Path)
    p.add_argument('--pressure',action='store_true',help='Trace cache pins and add test-only camera routing')
    a=p.parse_args()
    generate(a.clean_tree,a.preview_header,a.fresh_directory,a.pressure)

if __name__=='__main__':main()
