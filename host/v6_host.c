/* V6 capture is the ordinary LVGL application. The harness advances its
 * clock, observes native receipts and exports the software framebuffer.
 * Only --life-check injects gestures. SPDX-License-Identifier: MIT */
#include "v6_host.h"
#include "v5_host_test.h"
#include "host_runtime.h"
#include "host_display.h"
#include "lw_v6_runtime.h"
#include "lw_v6_reader.h"
#include "lw_v51_room.h"
#include "lw_v51_courtyard.h"
#include "lw_ui_clock.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void yield_io(void) {Sleep(1);}
#else
#include <time.h>
static void yield_io(void) {struct timespec ms={0,1000000};nanosleep(&ms,NULL);}
#endif

static struct {
    FILE *file;
    lv_timer_t *timer;
    unsigned seq,step,prev_ticks;
    double start, cpu;
    uint32_t prev_event,started;
} logbook;

int v6_host_param(int argc,char **argv,int pos,int def,int minimum,int maximum)
{
    if (argc<=pos) return def;
    char *end;
    long value=strtol(argv[pos],&end,10);
    if (*end || value<minimum || value>maximum) return def;
    return (int)value;
}

void v6_host_conditions(int wmo,int hour)
{
    v5_host_test_clock((lw_date_t){2026,12,12},(unsigned)hour,12,true);
    v5_host_test_weather((lw_weather_snapshot_t){
        .status=LW_WEATHER_READY,.valid=wmo>=0,.is_day=hour>=6 && hour<18,
        .temperature_c=wmo==71?0.0f:19.0f,.humidity_percent=58,
        .weather_code=wmo,.wind_kmh=8.0f,.wind_gust_kmh=17.0f,
        .precipitation_mm=wmo==95?4.5f:wmo==61?1.1f:0,
        .kind=wmo==71?LW_WEATHER_SNOW:wmo==95?LW_WEATHER_STORM:
            wmo==61?LW_WEATHER_RAIN:wmo?LW_WEATHER_CLOUDY:LW_WEATHER_CLEAR});
}

static void json(const char *s)
{
    FILE *f=logbook.file;
    fputc('"',f);
    if (s) for (const unsigned char *p=(const unsigned char *)s;*p;++p) {
        if (*p=='\\' || *p=='"') fputc('\\',f);
        if (*p<32 || *p=='<' || *p=='>') fprintf(f,"\\u%04x",*p);
        else fputc(*p,f);
    }
    fputc('"',f);
}

static void person(const lw_life_t *w,unsigned a)
{
    const lw_life_person_t *p=&w->state.people[a];
    const lw_life_plan_t *t=&w->plan[a];
    const lw_life_knowledge_t *k=lw_life_recall(p,0);
    lw_life_pose_t v=lw_life_pose(w,a);
    lw_v6_provider_actor_stats_t stats={0};
    lw_v6_provider_stats(a,&stats);
    FILE *f=logbook.file;
    fprintf(f,"{\"who\":%u,\"room\":%u,\"x\":%d,\"y\":%d,\"seat\":%u,\"clip\":%u,\"frame\":%u,"
            "\"phase\":%u,\"action\":%u,\"target\":%u,\"goal\":%u,\"cause\":%u,\"why\":%u,"
            "\"duration\":%u,\"elapsed\":%u,\"version\":%u,\"read\":%u,\"meals\":%u,"
            "\"affinity\":%u,\"numbers\":[%u,%u,%u,%u],\"topic\":[",
            a,p->room,p->x,p->y,p->seat,v.kind,v.frame,t->phase,t->intent.action,t->intent.target,
            p->goal,t->intent.cause,t->intent.reason,t->duration_ms,t->phase_ms,p->version,p->pages,
            p->meals,p->affinity,p->energy,p->hunger,p->comfort,p->mood);
    for (unsigned i=0;i<LW_V6_TOPIC_COUNT;++i) fprintf(f,"%s%u",i?",":"",p->interest[i]);
    fprintf(f,"],\"route\":[");
    for (unsigned i=t->route_index;i<t->route.length;++i)
        fprintf(f,"%s[%d,%d]",i==t->route_index?"":",",t->route.point[i].x,t->route.point[i].y);
    fprintf(f,"],\"choices\":[");
    for (unsigned i=0;i<t->count;++i)
        fprintf(f,"%s[%u,%u,%d,%u,%u]",i?",":"",t->choices[i].action,t->choices[i].target,
                t->choices[i].score,t->choices[i].reason,t->choices[i].cause);
    fprintf(f,"],\"phaseName\":");json(lw_life_phase_name(t->phase));
    fprintf(f,",\"intent\":");json(t->phase==LW_PHASE_OFFER?"等待模型建议":
        t->phase==LW_PHASE_DECIDE?"观察周围":lw_life_action_name(t->intent.action));
    fprintf(f,",\"status\":");json(t->status);
    fprintf(f,",\"motive\":");json(lw_life_motive_name(t->intent.reason));
    fprintf(f,",\"title\":");json(t->book_reserved && t->intent.target<w->book_count?w->catalog[t->intent.target].title:"");
    fprintf(f,",\"page\":%u,\"last\":%u,\"canceled\":%u,\"source\":%u,\"draftCount\":%u,"
            "\"journal\":%u,\"requests\":%u,\"replies\":%u,\"prompt\":%llu,\"completion\":%llu,"
            "\"noUsage\":%u,\"cached\":%llu,\"cost\":null,\"recall\":[",
            t->page.length?t->page.page+1:0,p->last_event,t->dropped,t->source,p->daily_count,p->diary.day,
            stats.submitted,stats.upstream_attempts,(unsigned long long)stats.prompt_tokens,
            (unsigned long long)stats.completion_tokens,stats.attempts_without_usage,
            (unsigned long long)stats.cached_tokens);
    if (k) {
        fprintf(f,"%u,%u,%u,%u,",k->id,k->page+1,k->page_crc,k->source);json(k->title);
        fputc(',',f);json(k->excerpt);
    }
    fprintf(f,"],\"growth\":[");
    for (unsigned i=0;i<p->history_count;++i) {
        const lw_life_change_t *c=&p->history[i];
        fprintf(f,"%s[%u,%u,%u,%u,%u,%u,%u,%u,%u]",i?",":"",c->version,c->at,c->topic,
                c->from,c->to,c->evidence[0],c->evidence[1],c->evidence[2],c->undo);
    }
    fputs("]}",f);
}

static void record(int frame)
{
    FILE *f=logbook.file;
    const lw_life_t *w=lw_v6_world();
    if (!f || !w) return;
    lw_life_metrics_t m;
    lw_v6_metrics(&m);
    const lw_life_state_t *s=&w->state;
    fprintf(f,"{\"t\":%u,\"v\":%u,\"frame\":%d,\"day\":%u,\"minute\":%u,\"sky\":%u,"
            "\"room\":%u,\"kitchen\":%u,\"speed\":%u,\"experiment\":%s,\"switching\":%s,"
            "\"receipt\":%u,\"fps10\":%u,\"memory\":%llu,\"bytes\":%u,\"load\":%u,"
            "\"peakLoad\":%u,\"switches\":%u,\"late\":%u,\"errors\":%u,\"rejected\":%u,"
            "\"model\":%u,\"provider\":%s,\"tf\":{\"generation\":%u,\"archive\":%u,\"writes\":%u,"
            "\"bytes\":%u,\"errors\":%u,\"ms\":%u,\"status\":",
            lv_tick_elaps(logbook.started),s->world_s,frame,s->day,s->minute,s->sky,w->caps.camera,
            s->kitchen.phase,m.speed,w->caps.experiment?"true":"false",m.transitioning?"true":"false",
            s->sequence,m.fps10,(unsigned long long)host_peak_working_set_bytes(),m.live_bytes,
            m.last_load_ms,m.peak_load_ms,m.switches,m.late_frames,m.failures,
            w->provider_late,w->provider_accepted,w->caps.model?"true":"false",
            m.io.generation,m.io.archived,m.io.commits,m.io.written,m.io.errors,m.io.pending_ms);
    json(lw_life_store_status(m.io.status));
    fputs("},\"people\":[",f);person(w,0);fputc(',',f);person(w,1);
    fputs("],\"events\":[",f);
    bool comma=false;
    if (s->sequence-logbook.prev_event>LW_LIFE_HOT) logbook.prev_event=s->sequence-LW_LIFE_HOT;
    while (logbook.prev_event<s->sequence) {
        const lw_life_event_t *e=lw_life_event(s,++logbook.prev_event);
        if (!e) continue;
        fprintf(f,"%s{\"id\":%u,\"who\":%u,\"actor\":%u,\"room\":%u,\"did\":%u,\"at\":%u,"
                "\"target\":%u,\"ref\":%u,\"book\":%u,\"page\":%u,\"crc\":%u,\"flags\":%u,"
                "\"source\":%u,\"action\":",comma?",":"",e->id,e->witnesses,e->actor,e->room,
                e->action,e->world_s,e->target,e->cause,e->book,e->page+1,e->page_crc,e->flags,e->source);
        json(lw_life_action_name(e->action));
        fputs(",\"title\":",f);json(e->title);fputs(",\"quote\":",f);json(e->excerpt);
        fputc('}',f);comma=true;
    }
    fputs("]}\n",f);fflush(f);
}

static void monitor(lv_timer_t *timer) {(void)timer;record(-1);}
static bool open_log(const char *out)
{
    char name[700];
    if (!out || !host_ensure_directory(out) ||
        snprintf(name,sizeof(name),"%s/life.jsonl",out)>=(int)sizeof(name)) return false;
    logbook.file=fopen(name,"wbx");
    if (!logbook.file) return false;
    logbook.started=lv_tick_get();
    logbook.start=host_wall_ms();logbook.cpu=host_cpu_ms();
    return true;
}
void v6_host_monitor(const char *out)
{
    if (open_log(out)) logbook.timer=lv_timer_create(monitor,500,NULL);
}

void v6_host_monitor_end(void)
{
    if (logbook.timer) lv_timer_delete(logbook.timer);
    if (logbook.file) fclose(logbook.file);
    memset(&logbook,0,sizeof(logbook));
}

static void tap(int x,int y)
{
    lw_host_pointer_t *p=lw_host_pointer();
    *p=(lw_host_pointer_t){x,y,1};
    v5_host_test_advance(75);
    *p=(lw_host_pointer_t){x,y,0};
    v5_host_test_advance(90);
    *p=(lw_host_pointer_t){0};
}
static int frame_bmp(const char *out,const char *file)
{
    char path[760];
    if (snprintf(path,sizeof(path),"%s/%s.bmp",out,file)>=(int)sizeof(path)) return 1;
    return lw_host_screenshot_bmp(path);
}

static bool settle(unsigned room)
{
    lw_life_metrics_t m={0};
    for (unsigned i=0;i<200;++i) {
        v5_host_test_advance(50);yield_io();
        const lw_life_t *w=lw_v6_world();
        lw_v6_metrics(&m);
        if (w && w->caps.camera==room && !m.transitioning &&
            (room!=0 || lw_v51_room_has_full_scene()) && (room!=1 || lw_v51_courtyard_ready())) {
            v5_host_test_advance(125);
            return true;
        }
    }
    fprintf(stderr,"Timeout room %u current=%u active=%d pending=%d\n",
        room,lw_v5_page(),lw_v6_active(),lw_v6_starting());
    return false;
}

static int exercise_scenes(const char *out)
{
    const lw_life_t *w=lw_v6_world();
    lw_v6_host_speed(1,false);
    if (frame_bmp(out,"01-living")) return 1;
    if (lw_v6_switch(LW_V6_SPACE_BEDROOM)) return 1;
    uint8_t sky=w->state.sky;
    if (!lw_v6_switch(LW_V6_SPACE_KITCHEN) || !settle(2)) return 1;
    if (frame_bmp(out,"02-kitchen") || sky!=w->state.sky) return 1;
    if (!lw_v6_switch(LW_V6_SPACE_BEDROOM) || !settle(3)) return 1;
    if (frame_bmp(out,"03-bedroom") || sky!=w->state.sky) return 1;
    if (!lw_v6_switch(LW_V6_SPACE_KITCHEN) || !settle(2)) return 1;
    if (!lw_v6_switch(LW_V6_SPACE_LIVING) || !settle(0)) return 1;
    if (!lw_v6_switch(LW_V6_SPACE_YARD) || !settle(1)) return 1;
    if (frame_bmp(out,"04-yard") || sky!=w->state.sky) return 1;
    if (!lw_v6_switch(LW_V6_SPACE_LIVING) || !settle(0)) return 1;
    if (frame_bmp(out,"05-back") || sky!=w->state.sky) return 1;
    if (!lw_v6_shelf_open()) return 1;
    for (int i=0;i<48;++i) {yield_io();v5_host_test_advance(45);}
    if (!lw_v6_reader_active() || frame_bmp(out,"06-library")) return 1;
    lw_v6_reader_close();v5_host_test_advance(160);
    lw_v6_host_speed(60,false);
    for (unsigned i=0;i<1800 && w->state.sequence<7;++i) {
        v5_host_test_advance(50); if (i%6==0) yield_io();
        if (i%8==0) record(-1);
        if (!lw_life_verify(w)) return 1;
    }
    if (w->state.sequence<4 || !lw_v6_journal_open()) return 1;
    v5_host_test_advance(400);
    if (frame_bmp(out,"07-diary-a")) return 1;
    tap(129,204);
    if (frame_bmp(out,"08-diary-b")) return 1;
    tap(304,516);
    if (frame_bmp(out,"09-receipt")) return 1;
    tap(904,67);
    if (lw_v6_overlay()) return 1;
    printf("PASS scene sequence, sky=%u, shelf and diary\n",sky);
    return 0;
}

int v6_host_run(const char *out,int argc,char **argv,bool exercise)
{
    if (!v5_host_enter_resident_room()) return 3;
    for (unsigned i=0;i<850 && !lw_v6_active();++i) {
        if (!lw_v6_starting()) break;
        yield_io();v5_host_test_advance(36);
    }
    if (!lw_v6_active() || !settle(0)) {
        fputs("V6 boot failed or TF resources unavailable.\n",stderr);return 4;
    }
    const lw_life_t *w=lw_v6_world();
    printf("V6 native LVGL. Isolated experiment. catalog=%u yard=%u kitchen=%u bedroom=%u sky=%u\n",
            w->book_count,w->caps.yard,w->caps.kitchen,w->caps.bedroom,w->state.sky);
    fflush(stdout);
    if (!open_log(out)) {fputs("Need a fresh output path for life.jsonl\n",stderr);return 5;}
    int result=0;
    record(-1);
    if (exercise) result=exercise_scenes(out);
    else {
        unsigned seconds=(unsigned)v6_host_param(argc,argv,4,90,1,36000);
        unsigned fps=(unsigned)v6_host_param(argc,argv,9,2,0,25);
        unsigned frames=0;
        unsigned next=0;
        uint32_t previous=0;
        const unsigned initial=(unsigned)v6_host_param(argc,argv,8,10,0,23)*60u+12u;
        unsigned minute=initial;
        for (unsigned t=0;t<seconds*1000u;t+=50) {
            if (minute!=initial+w->state.world_s/60u) {
                minute=initial+w->state.world_s/60u;
                int days=lw_days_from_civil(2026,12,12)+(int)(minute/1440u);
                lw_date_t civil;
                lw_civil_from_days(days,&civil);
                v5_host_test_clock(civil,(minute/60u)%24u,minute%60u,true);
            }
            v5_host_test_advance(50);
            if (!lw_life_verify(w)) {fprintf(stderr,"invalid native state at %u\n",t);result=6;break;}
            if (fps && t>=next) {
                char name[80];
                snprintf(name,sizeof(name),"frame-%06u",frames);
                if (frame_bmp(out,name)) {result=7;break;}
                record((int)frames++);
                next=(uint32_t)((uint64_t)frames*1000u/fps);
            } else if (t%500u==0 || w->state.sequence!=previous) record(-1);
            previous=w->state.sequence;
            if (t%800==0 || w->plan[0].phase==LW_PHASE_WAIT_PAGE ||
                w->plan[1].phase==LW_PHASE_WAIT_PAGE) yield_io();
        }
        printf("native frames exported=%u elapsed_ms=%.0f cpu_ms=%.0f working_set_peak=%llu\n",
                frames,host_wall_ms()-logbook.start,host_cpu_ms()-logbook.cpu,
                (unsigned long long)host_peak_working_set_bytes());
    }
    lw_life_metrics_t m;
    lw_v6_metrics(&m);record(-1);
    printf("world_s=%u events=%u room=%u switches=%u peak_load_ms=%u boot_ms=%u missed=%u "
           "drawn=%u/%u background=%u/%u archived=%u errors=%u/%u\n",
           w->state.world_s,w->state.sequence,w->caps.camera,m.switches,m.peak_load_ms,m.boot_ms,
           w->missed_frames,m.drawn[0],m.drawn[1],m.background[0],m.background[1],m.io.archived,
           m.failures,m.io.errors);
    if (m.failures || m.io.errors || !m.drawn[0] || !m.drawn[1]) result=8;
    v6_host_monitor_end();
    return result;
}
