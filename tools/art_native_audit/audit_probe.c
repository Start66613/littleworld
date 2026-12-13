/* Optional, headless-only observer of real LVGL flushes, clocks and native poses.
 * Does not draw, substitute state, manufacture motions or change the game.
 * SPDX-License-Identifier: MIT */
#define v6_host_run lw_art_stock_host_run
#include "v6_host.c"
#undef v6_host_run
#include "lw_v51_perf.h"

enum { AUDIT_SAMPLE_COUNT = 160, AUDIT_QUANTUM_MS = 25 };
static lw_v51_perf_t observer;
static struct {
    unsigned count;
    uint64_t total_us, total_px;
    uint32_t ticks[AUDIT_SAMPLE_COUNT], us[AUDIT_SAMPLE_COUNT], pixels[AUDIT_SAMPLE_COUNT];
    bool enabled, overflow;
} sample;

static uint64_t art_clock_us(void) { return (uint64_t)(host_wall_ms()*1000.0); }

/* Installed after lw_v51_perf_attach, so these are the same per-refresh
 * intervals used by production host performance counters. */
static void art_ready(lv_event_t *event)
{
    (void)event;
    const lw_v51_perf_result_t *p=&observer.result;
    if (!sample.enabled || p->frames==sample.count) return;
    if (p->frames!=sample.count+1 || sample.count>=AUDIT_SAMPLE_COUNT) {
        sample.overflow=true;
        return;
    }
    unsigned i=sample.count++;
    sample.ticks[i]=lv_tick_get();
    sample.us[i]=(uint32_t)(p->total_us-sample.total_us);
    sample.pixels[i]=(uint32_t)(p->pixels-sample.total_px);
    sample.total_us=p->total_us;
    sample.total_px=p->pixels;
}

static int compare_u32(const void *a,const void *b)
{
    uint32_t x=*(const uint32_t *)a, y=*(const uint32_t *)b;
    return (x>y)-(x<y);
}

static FILE *new_report(const char *out,const char *file)
{
    char path[880];
    int n=snprintf(path,sizeof(path),"%s/%s.csv",out,file);
    return n>0 && (size_t)n<sizeof(path)?fopen(path,"wbx"):NULL;
}

static int sequence_frame(const char *out,FILE *poses,const char *label,unsigned t)
{
    char name[120];
    int n=snprintf(name,sizeof(name),"%s-%04u",label,t);
    const lw_life_t *w=lw_v6_world();
    if (!w || n<=0 || (size_t)n>=sizeof(name) || frame_bmp(out,name)) return 1;
    lw_life_metrics_t m;
    lw_v6_metrics(&m);
    for (unsigned a=0;a<2;++a) {
        lw_life_pose_t p=lw_life_pose(w,a);
        if (fprintf(poses,"%s,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%u,%u,%u\n",
            name,t,lv_tick_get(),w->caps.camera,m.transitioning,a,p.room,p.kind,p.frame,p.x,p.y,
            p.opacity,w->plan[a].phase,w->plan[a].intent.action)<0) return 1;
    }
    return 0;
}

static int visit(const char *out,unsigned step,unsigned room,bool film,FILE *poses,
                 FILE *switches,FILE *perf,FILE *trace)
{
    static const char *const labels[]={"living","yard","kitchen","bedroom"};
    char label[48];
    double start=host_wall_ms();
    uint32_t begin=lv_tick_get();
    if (step) {
        if (!lw_v6_switch((lw_v6_space_t)room)) return 1;
        if (film) {
            snprintf(label,sizeof(label),"move-%u-%s",step,labels[room]);
            for (unsigned t=0;t<600;t+=50) {
                if (sequence_frame(out,poses,label,t)) return 1;
                v5_host_test_advance(50);
                yield_io();
            }
        }
        if (!settle(room)) return 1;
    }
    lw_life_metrics_t m;
    lw_v6_metrics(&m);
    if (fprintf(switches,"%u,%s,%u,%u,%.3f,%u,%u,%u\n",step,labels[room],step?m.last_load_ms:0,
                lv_tick_get()-begin,host_wall_ms()-start,m.switches,m.failures,m.io.errors)<0) return 1;
    if (step==3 || step==4 || step==6) return 0; /* Revisited connecting rooms. */

    /* Warm-up is not part of the timed window; no disk capture during perf. */
    for (int i=0;i<8;++i) {v5_host_test_advance(100);yield_io();}
    (void)lw_v51_perf_take(&observer);
    memset(&sample,0,sizeof(sample));
    uint32_t active_start=lv_tick_get();
    start=host_wall_ms();
    double cpu=host_cpu_ms();
    sample.enabled=true;
    for (unsigned i=0;i<AUDIT_SAMPLE_COUNT;++i) {
        v5_host_test_advance(AUDIT_QUANTUM_MS);
        if ((i % 16)==15) yield_io();
        if (film && (i % 4)==3 && sequence_frame(out,poses,labels[room],(i+1)*AUDIT_QUANTUM_MS)) return 1;
    }
    sample.enabled=false;
    double wall=host_wall_ms()-start;
    cpu=host_cpu_ms()-cpu;
    lw_v51_perf_result_t p=lw_v51_perf_take(&observer);
    lw_v6_metrics(&m);
    const lw_life_t *w=lw_v6_world();
    if (sample.overflow || p.frames!=sample.count || p.total_us!=sample.total_us ||
        p.pixels!=sample.total_px || !w || w->caps.camera!=room || !lw_life_verify(w) ||
        !w->caps.experiment || w->caps.model || m.failures || m.io.errors) return 1;
    for (unsigned i=0;i<sample.count;++i)
        if (fprintf(trace,"%s,%u,%u,%u,%u\n",labels[room],i,sample.ticks[i]-active_start,
                    sample.us[i],sample.pixels[i])<0) return 1;
    qsort(sample.us,sample.count,sizeof(sample.us[0]),compare_u32);
    unsigned median=sample.count?sample.us[(sample.count-1)/2]:0;
    unsigned p95=sample.count?sample.us[sample.count-1-sample.count/20]:0;
    if (fprintf(perf,"%s,%s,%u,%u,%u,%llu,%llu,%.3f,%u,%u,%u,%u,%u,%.3f,%.3f,%llu,%u,%u,%u,%u\n",
            labels[room],film?"film":"perf",lv_tick_get()-active_start,p.frames,p.full_frames,
            (unsigned long long)p.pixels,(unsigned long long)p.total_us,p.frames?(double)p.total_us/p.frames:0,
            median,p95,p.largest_us,p.over_16ms,p.over_25ms,wall,cpu,
            (unsigned long long)host_peak_working_set_bytes(),m.live_bytes,m.late_frames,
            w->missed_frames,w->state.sequence)<0) return 1;
    snprintf(label,sizeof(label),"hot-%s",labels[room]);
    return frame_bmp(out,label);
}

static int art_tour(const char *out,bool film)
{
    /* Same normal entry and readiness checks as v6_host_run, always fresh save. */
    if (!v5_host_enter_resident_room()) return 3;
    for (unsigned i=0;i<850 && !lw_v6_active();++i) {
        if (!lw_v6_starting()) break;
        yield_io();v5_host_test_advance(36);
    }
    if (!lw_v6_active() || !settle(0)) return 4;
    const lw_life_t *w=lw_v6_world();
    if (!w || !w->caps.experiment || w->caps.model || !w->caps.kitchen ||
        !w->caps.bedroom || !w->caps.yard) return 5;
    FILE *poses=new_report(out,"poses"),*switches=new_report(out,"switches"),
         *perf=new_report(out,"performance"), *trace=new_report(out,"frames");
    int result=6;
    if (!poses || !switches || !perf || !trace) goto done;
    fputs("image,clip_ms,tick,camera,switching,actor,room,clip,frame,x,y,opacity,phase,action\n",poses);
    fputs("step,destination,app_load_ms,simulated_settle_ms,host_settle_ms,switches,failures,io_errors\n",switches);
    fputs("room,mode,simulated_ms,frames,full_frames,pixels,total_us,mean_us,p50_us,p95_us,max_us,over16,over25,"
          "wall_ms,cpu_ms,host_peak_bytes,live_bytes,late_total,missed_total,receipts\n",perf);
    fputs("room,index,simulated_ms,refresh_us,pixels\n",trace);
    lw_v6_host_speed(1,false);
    lw_v51_perf_attach(lv_display_get_default(),&observer,art_clock_us);
    lv_display_add_event_cb(lv_display_get_default(),art_ready,LV_EVENT_REFR_READY,NULL);
    /* Mirrors stock --life-check. Never teleport an actor or fake a fixture. */
    static const unsigned rooms[]={0,2,3,2,0,1,0};
    for (unsigned i=0;i<sizeof(rooms)/sizeof(rooms[0]);++i) {
        if (visit(out,i,rooms[i],film,poses,switches,perf,trace)) {
            fprintf(stderr,"art probe failed step=%u room=%u samples=%u overflow=%d\n",
                    i,rooms[i],sample.count,sample.overflow);
            result=7;goto done;
        }
    }
    result=0;
done:
    if (poses && fclose(poses)) result=8;
    if (switches && fclose(switches)) result=8;
    if (perf && fclose(perf)) result=8;
    if (trace && fclose(trace)) result=8;
    if (!result) printf("PASS native art tour: 4 spaces, 6 transitions, mode=%s\n",film?"film":"perf");
    return result;
}

int v6_host_run(const char *out,int argc,char **argv,bool exercise)
{
    const char *mode=getenv("LW_ART_TRACE");
    if (!mode || !*mode) return lw_art_stock_host_run(out,argc,argv,exercise);
    if (!exercise || (strcmp(mode,"perf") && strcmp(mode,"film"))) return 2;
    return art_tour(out,!strcmp(mode,"film"));
}
