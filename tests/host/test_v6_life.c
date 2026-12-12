/* Native tests. No fake model, no scripted actions in the long run, no
 * mutation of a user save. Only a newly created experiment is writable. */
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "lw_v6_life_internal.h"
#include "lw_v6_store.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define MKDIR(x) _mkdir(x)
#define PID _getpid()
#else
#include <unistd.h>
#include <sys/stat.h>
#define MKDIR(x) mkdir(x,0700)
#define PID getpid()
#endif

static lw_life_t w;
static lw_cel_bank_t bank;
static lw_v6_library_t lib;
static lw_life_store_t store;
static lw_life_state_t saved;
static uint8_t scratch[LW_CEL_MAX_BYTES];
static unsigned hist[2][LW_V6_ADVICE_ACTION_COUNT];
static uint32_t last_seen[2], seen[2], repeats[2], longest[2], visited[2], confirmed;
static unsigned issued[2], days_checked, shares, linked, knowledge, last_version[2]={1,1};
static FILE *trace;

static void fail(const char *test,int line)
{
    fprintf(stderr,"FAIL line %d (%s) event=%u t=%u day=%u\n",line,test,
            w.state.sequence,w.state.world_s,w.state.day);
    for (unsigned i=0;i<2;++i) {
        lw_life_plan_t *t=&w.plan[i];
        lw_life_person_t *p=&w.state.people[i];
        fprintf(stderr,"role=%u room=%u feet=%d,%d seat=%u phase=%u action=%u target=%u "
                "ms=%u/%u drops=%u at=%u,%u hunger=%u energy=%u reason=%s\n",
                i,p->room,p->x,p->y,p->seat,t->phase,t->intent.action,t->intent.target,
                t->phase_ms,t->duration_ms,t->dropped,t->goal.x,t->goal.y,p->hunger,p->energy,t->status);
    }
    exit(1);
}
#define REQUIRE(x) do { if (!(x)) fail(#x,__LINE__); } while(0)

static void basic(const char *base)
{
    char folder[320],file[384];
    snprintf(folder,sizeof(folder),"%s/fault-%u-%lu",base,(unsigned)PID,(unsigned long)time(NULL));
    REQUIRE(!MKDIR(folder));
    REQUIRE(lw_life_store_open(&store,folder,&w.state,316)==LW_STORE_FRESH);
    REQUIRE(lw_life_valid_state(&w.state));
    REQUIRE(!lw_life_new_day(&w.state,20260229));
    REQUIRE(lw_life_new_day(&w.state,20261212));
    lw_life_event_t e={.actor=0,.action=LW_V6_ADVICE_READ,.flags=LW_RECEIPT_EXPERIMENT};
    REQUIRE(!lw_life_record(&w.state,&e,NULL,NULL));
    e.action=LW_V6_ADVICE_SHARE_READING;
    REQUIRE(!lw_life_record(&w.state,&e,NULL,NULL));
    e.flags=0; e.action=LW_V6_ADVICE_REST;
    REQUIRE(!lw_life_record(&w.state,&e,NULL,NULL));
    REQUIRE(!w.state.sequence && !w.state.people[0].pages);
    REQUIRE(lw_life_store_save(&store,&w.state));
    e.flags=LW_RECEIPT_EXPERIMENT;
    REQUIRE(lw_life_record(&w.state,&e,NULL,NULL));
    REQUIRE(!lw_life_record(&w.state,&e,NULL,NULL));
    REQUIRE(lw_life_store_save(&store,&w.state));
    REQUIRE(lw_life_store_open(&store,folder,&w.state,1)==LW_STORE_OK);
    REQUIRE(store.sequence==1 && store.generation==2);
    snprintf(file,sizeof(file),"%s/life/save/world.b",folder);
    FILE *f=fopen(file,"wb"); REQUIRE(f); fputs("L6S1",f); REQUIRE(!fclose(f));
    REQUIRE(lw_life_store_open(&store,folder,&w.state,1)==LW_STORE_RECOVERED);
    REQUIRE(w.state.sequence==1 && store.generation==1 && w.state.people[0].total==0);
    REQUIRE(lw_life_store_event(&store,1,&e) && e.action==LW_V6_ADVICE_REST);
    REQUIRE(lw_life_store_save(&store,&w.state));
    for (unsigned i=0;i<2;++i) {
        snprintf(file,sizeof(file),"%s/life/save/world.%c",folder,'a'+i);
        f=fopen(file,"r+b"); REQUIRE(f && !fseek(f,64,SEEK_SET));
        int b=fgetc(f); REQUIRE(b!=EOF && !fseek(f,64,SEEK_SET));
        REQUIRE(fputc(b^128,f)!=EOF); REQUIRE(!fclose(f));
    }
    REQUIRE(lw_life_store_open(&store,folder,&w.state,1)==LW_STORE_CORRUPT);
    REQUIRE(!store.writable && !lw_life_store_save(&store,&w.state));
    REQUIRE(!lw_life_adjacent(3,1) && !lw_life_adjacent(0,3) && lw_life_adjacent(0,2));
    puts("PASS missing receipts, actor isolation, impossible dates, A/B rollback, both sides corrupt");
}

static void tick(unsigned dt,bool real_decode)
{
    REQUIRE(lw_life_verify(&w));
    for (unsigned a=0;a<2;++a) {
        lw_life_pose_t v=lw_life_pose(&w,a);
        REQUIRE(v.token && v.actor==a);
        if (real_decode) REQUIRE(lw_cel_frame(&bank.clips[a][v.kind],v.frame,scratch,sizeof(scratch)));
        if (w.plan[a].ack!=v.token)
            REQUIRE(lw_life_present(&w,a,v.token,LW_RECEIPT_EXPERIMENT));
        REQUIRE(!lw_life_present(&w,a,v.token,LW_RECEIPT_EXPERIMENT));
    }
    lw_life_step(&w,dt,w.uptime_ms+dt);
}

static void cancel_page(lw_life_caps_t caps)
{
    lw_life_init_state(&w.state,67);
    lw_life_resume(&w,&bank,caps,lw_life_fetch_sync,&lib);
    lw_life_observe(&w,20261210,540,0,255,0);
    REQUIRE(!lw_life_suggest(&w,1,LW_V6_ADVICE_SLEEP,255));
    REQUIRE(!lw_life_suggest(&w,0,LW_V6_ADVICE_MOVE,3));
    REQUIRE(lw_life_suggest(&w,1,LW_V6_ADVICE_READ,255));
    w.plan[0].suspended=true;
    unsigned token=w.plan[1].token;
    for (int i=0;i<10;++i) lw_life_step(&w,400,(i+1)*400);
    REQUIRE(token==w.plan[1].token && !w.state.sequence);
    for (int i=0;i<600 && w.plan[1].phase!=LW_PHASE_READ;++i) tick(50,true);
    REQUIRE(w.plan[1].phase==LW_PHASE_READ && !w.state.people[1].pages && !w.state.sequence);
    REQUIRE(!lw_life_present(&w,1,token,LW_RECEIPT_EXPERIMENT));
    lw_life_interrupt(&w,1,"test");
    REQUIRE(w.plan[1].phase==LW_PHASE_PUT);
    for (int i=0;i<100 && w.plan[1].phase!=LW_PHASE_DECIDE;++i) tick(50,true);
    REQUIRE(w.plan[1].phase==LW_PHASE_DECIDE && !w.state.sequence && !w.state.people[1].pages);
    REQUIRE(!w.plan[1].book_reserved && !w.state.people[1].knowledge_count);
    REQUIRE(lw_life_suggest(&w,1,LW_V6_ADVICE_READ,255));
    for (int i=0;i<600 && w.plan[1].phase!=LW_PHASE_READ;++i) tick(50,true);
    REQUIRE(w.plan[1].phase==LW_PHASE_READ);
    w.plan[1].page.text[0]^=1;
    for (int i=0;i<3000 && w.plan[1].phase!=LW_PHASE_DECIDE;++i) tick(lw_life_next_quantum(&w),false);
    REQUIRE(!w.state.sequence && !w.state.people[1].pages);
    lw_life_observe(&w,20261209,700,2,165,0);
    REQUIRE(w.day_invalid && w.state.day==20261210);
    memset(&w,0,sizeof(w));
    puts("PASS stale frame, canceled read, damaged page, no evidence from intent, clock rollback");
}

static uint32_t date_for(unsigned index)
{
    uint32_t d=20260101;
    while (index--) {
        ++d;
        if (!lw_life_valid_day(d)) {
            d=d/100u*100u+101u;
            if (!lw_life_valid_day(d)) d=d/10000u*10000u+10101u;
        }
    }
    return d;
}

static void environment(void)
{
    unsigned t=w.state.world_s;
    unsigned minute=t/60u%1440u;
    static const unsigned skies[]={0,1,6,2,0,0,1,3,0,6,0,4,1,0,0,1,0,0,6};
    unsigned sky=skies[t/10020u%(sizeof(skies)/sizeof(skies[0]))];
    unsigned day=date_for(t/86400u);
    unsigned old=w.state.day;
    lw_life_observe(&w,day,minute,sky,(minute<360 || minute>1120)?12:220,minute>1040&&minute<1120?235:0);
    if (day!=old && old) {
        REQUIRE(lw_life_store_save(&store,&w.state));
        for (unsigned a=0;a<2;++a) {
            lw_life_diary_t d;
            REQUIRE(lw_life_store_diary(&store,a,old,&d));
            REQUIRE(d.day==old && d.actor==a && d.count && d.bytes==strlen(d.text));
            for (unsigned i=0;i<d.count;++i) {
                lw_life_event_t e;
                REQUIRE(lw_life_store_event(&store,d.evidence[i],&e));
                REQUIRE(e.day==old && (e.witnesses&(1u<<a)));
                for (unsigned j=0;j<i;++j) REQUIRE(d.evidence[j]!=d.evidence[i]);
            }
            fprintf(trace,"{\"diary\":%u,\"actor\":%u,\"events\":%u,\"bytes\":%u}\n",old,a,d.count,d.bytes);
        }
        ++days_checked;
    }
}

static void verify_growth(unsigned a)
{
    const lw_life_person_t *p=&w.state.people[a];
    if (last_version[a]==p->version) return;
    const lw_life_change_t *c=lw_life_last_change(p);
    REQUIRE(c && c->version==last_version[a]+1u && c->day>=20260103 && c->to==c->from+2);
    REQUIRE(c->to<=p->initial_interest[c->topic]+18);
    REQUIRE(lw_life_store_save(&store,&w.state));
    for (unsigned i=0;i<3;++i) {
        lw_life_event_t e;
        REQUIRE(lw_life_store_event(&store,c->evidence[i],&e) && e.id<=c->at && e.actor==a);
        for (unsigned j=0;j<i;++j) REQUIRE(c->evidence[j]!=c->evidence[i]);
    }
    saved=w.state;
    REQUIRE(!lw_life_rollback(&saved,a,(uint16_t)(c->version-1)));
    REQUIRE(lw_life_rollback(&saved,a,c->version));
    REQUIRE(saved.people[a].interest[c->topic]==c->from);
    REQUIRE(!lw_life_rollback(&saved,a,c->version+1));
    REQUIRE(!memcmp(&saved.people[a^1],&w.state.people[a^1],sizeof(*p)));
    fprintf(trace,"{\"growth\":%u,\"actor\":%u,\"new\":%u,\"old\":%u,\"topic\":%u,"
            "\"version\":%u,\"evidence\":[%u,%u,%u]}\n",c->at,a,c->to,c->from,
            c->topic,c->version,c->evidence[0],c->evidence[1],c->evidence[2]);
    last_version[a]=c->version;
}

static void receipts(void)
{
    while (confirmed<w.state.sequence) {
        const lw_life_event_t *e=lw_life_event(&w.state,++confirmed);
        REQUIRE(e && e->id==confirmed && e->cause<e->id && e->world_s>=e->began_s);
        REQUIRE((e->flags&LW_RECEIPT_EXPERIMENT) && !(e->flags&LW_RECEIPT_WITH_MODEL));
        if (e->witnesses==3) {
            REQUIRE((e->flags&LW_RECEIPT_TOGETHER) && w.state.people[0].room==w.state.people[1].room);
            ++shares;
        }
        if (e->action==LW_V6_ADVICE_READ) {
            const lw_v6_library_entry_t *b=&w.catalog[e->target];
            lw_v6_library_page_t page;
            REQUIRE(e->flags&LW_RECEIPT_BODY);
            REQUIRE(lw_v6_library_read(&lib,b,e->page,&page)==LW_V6_LIB_OK);
            REQUIRE(e->page_crc==page.page_crc32 && e->begin==page.begin && e->end==page.end);
            REQUIRE(strstr(page.text,e->excerpt) && *e->excerpt && e->book==b->id);
            REQUIRE(w.state.people[e->actor].progress[e->target].next_page==e->page+1);
        }
        if (e->cause) {
            lw_life_event_t disk;
            const lw_life_event_t *c=lw_life_event(&w.state,e->cause);
            if (!c) {REQUIRE(lw_life_store_event(&store,e->cause,&disk)); c=&disk;}
            REQUIRE(c->witnesses&(1u<<e->actor));
            ++linked;
            if (c->action==LW_V6_ADVICE_READ && e->action!=LW_V6_ADVICE_READ) ++knowledge;
            if (e->action==LW_V6_ADVICE_SHARE_READING) REQUIRE(c->action==LW_V6_ADVICE_READ);
        }
        for (unsigned a=0;a<2;++a) if (e->witnesses&(1u<<a)) {
            ++issued[a]; ++hist[a][e->action];
            if (seen[a] && last_seen[a]==e->action) ++repeats[a]; else repeats[a]=1;
            if (longest[a]<repeats[a]) longest[a]=repeats[a];
            last_seen[a]=e->action; ++seen[a]; visited[a]|=1u<<e->room;
        }
        fprintf(trace,"{\"id\":%u,\"t\":%u,\"day\":%u,\"actor\":%u,\"who\":%u,"
                "\"did\":%u,\"where\":%u,\"sky\":%u,\"why\":%u,\"ref\":%u,\"flags\":%u,"
                "\"target\":%u,\"book\":%u,\"page\":%u,\"crc\":%u,\"xy\":[%d,%d]}\n",
                e->id,e->world_s,e->day,e->actor,e->witnesses,e->action,e->room,e->weather,
                e->reason,e->cause,e->flags,e->target,e->book,e->page,e->page_crc,e->x,e->y);
    }
    REQUIRE(lw_life_valid_state(&w.state));
    for (unsigned a=0;a<2;++a) verify_growth(a);
    if (confirmed-store.sequence>=16) REQUIRE(lw_life_store_save(&store,&w.state));
}

int main(int argc,char **argv)
{
    if (argc==2) {basic(argv[1]);return 0;}
    if (argc<4) {puts("V6LifeTests <resource-root> <fresh-output-dir> <hours> [seed]");return 2;}
    unsigned hours=(unsigned)atoi(argv[3]);
    unsigned seed=argc>4?(unsigned)strtoul(argv[4],NULL,0):61212u;
    REQUIRE(hours && hours<=24*365);
    REQUIRE(lw_cel_bank_open(&bank,argv[1]));
    REQUIRE(lw_v6_library_init(&lib,argv[1]));
    REQUIRE(lw_life_catalog(&w,&lib));
    lw_life_caps_t caps={.kitchen=true,.bedroom=true,.yard=true,.read={true,true},
        .experiment=true,.temperature=19,.temperature_valid=true};
    cancel_page(caps);
    REQUIRE(!MKDIR(argv[2]));
    REQUIRE(lw_life_store_open(&store,argv[2],&w.state,seed)==LW_STORE_FRESH);
    REQUIRE(lw_life_catalog(&w,&lib));
    lw_life_resume(&w,&bank,caps,lw_life_fetch_sync,&lib);
    char path[384]; snprintf(path,sizeof(path),"%s/events.jsonl",argv[2]);
    trace=fopen(path,"wb"); REQUIRE(trace);
    unsigned steps=0;
    clock_t start=clock();
    environment();
    unsigned minute=0;
    while (w.state.world_s<hours*3600u) {
        unsigned dt=lw_life_next_quantum(&w);
        unsigned until=60000u-(w.state.world_s%60u*1000+w.subsecond);
        if (dt>until) dt=until;
        unsigned before[2]={w.plan[0].phase,w.plan[1].phase};
        tick(dt,false);
        if (argc>5 && w.state.world_s>=(uint32_t)atoi(argv[5])) {
            for (unsigned a=0;a<2;++a) if (w.plan[a].phase!=before[a]) {
                const lw_life_plan_t *t=&w.plan[a];
                fprintf(stderr,"%u %u @%d,%d phase=%u action=%u target=%u %s\n",w.state.world_s,a,
                        w.state.people[a].x,w.state.people[a].y,t->phase,t->intent.action,t->intent.target,t->status);
            }
        }
        ++steps;
        if (confirmed!=w.state.sequence) receipts();
        if (minute!=w.state.world_s/60) {
            minute=w.state.world_s/60;
            environment();
            for (unsigned a=0;a<2;++a) {
                REQUIRE(w.state.world_s-w.plan[a].last_completion_s<900u);
                REQUIRE(w.state.people[a].hunger<9500 && w.state.people[a].energy>100);
            }
        }
    }
    REQUIRE(!fclose(trace));
    REQUIRE(lw_life_store_save(&store,&w.state));
    printf("experiment native-C offline | hours=%u seed=%u books=%u ticks=%u events=%u shared=%u linked=%u "
           "read_to_other=%u diaries=%u provider=%u collisions=%u interrupts=%u\n",
           hours,seed,w.book_count,steps,w.state.sequence,shares,linked,knowledge,
           w.state.journals,w.provider_accepted,w.collisions,w.interrupts);
    REQUIRE(hours/24==days_checked && w.state.journals==days_checked*2u);
    for (unsigned a=0;a<2;++a) {
        lw_life_person_t *p=&w.state.people[a];
        lw_life_plan_t *t=&w.plan[a];
        printf("role=%u events=%u visits=0x%x read=%u meals=%u walks=%u garden=%u "
               "version=%u max_repeat=%u max_gap_s=%u canceled=%u histogram=",
            a,issued[a],visited[a],p->pages,p->meals,p->walks,p->observations,
            p->version,longest[a],t->longest_wait,t->dropped);
        for (unsigned i=0;i<LW_V6_ADVICE_ACTION_COUNT;++i) printf("%s%u",i?",":"",hist[a][i]);
        printf("\n");
        REQUIRE(p->total==issued[a]);
        if (hours>=24) REQUIRE(p->pages && p->meals && p->observations && visited[a]==15 && shares);
        if (hours>=7*24) REQUIRE(p->version>1 && knowledge);
    }
    printf("commits=%u bytes=%u errors=%u state=%zu engine=%zu\n",store.commits,store.bytes_written,
           store.errors,sizeof(w.state),sizeof(w));
    REQUIRE(lw_life_store_open(&store,argv[2],&saved,seed+1)==LW_STORE_OK);
    w.state.generation=saved.generation;
    REQUIRE(!memcmp(&saved,&w.state,sizeof(saved)));
    for (unsigned id=1;id<=w.state.sequence;++id) {
        lw_life_event_t disk;
        REQUIRE(lw_life_store_event(&store,id,&disk) && disk.id==id);
    }
    lw_cel_bank_close(&bank);
    printf("PASS all archived records, duplicate guard, witnesses, body ranges, growth and reopen (%.3f s clock)\n",
           (double)(clock()-start)/CLOCKS_PER_SEC);
    return 0;
}
