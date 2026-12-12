/* Loads and saves own their input. No LVGL calls on workers, no shared
 * snapshot mutated during an FS transaction. SPDX-License-Identifier: MIT */
#include "lw_v6_io.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
typedef volatile LONG gate_t;
static void publish(gate_t *g,unsigned v) {InterlockedExchange(g,(LONG)v);}
static unsigned acquire(gate_t *g) {return (unsigned)InterlockedCompareExchange(g,0,0);}
#else
#include <stdatomic.h>
typedef atomic_uint gate_t;
static void publish(gate_t *g,unsigned v) {atomic_store_explicit(g,v,memory_order_release);}
static unsigned acquire(gate_t *g) {return atomic_load_explicit(g,memory_order_acquire);}
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#else
#include <pthread.h>
#include <time.h>
#endif
#endif

enum { IDLE, BUSY, DONE };
enum { OPEN, SAVE, PAGE };
struct lw_life_io {
    lw_life_t world;
    lw_cel_bank_t bank;
    lw_v6_library_t library;
    lw_life_store_t store;
    lw_life_state_t snapshot;
    char root[256],save[292];
    lw_v6_library_page_t page;
    lw_v6_library_entry_t book;
    lw_life_io_stats_t stats;
    uint32_t seed, page_no, last_write, requested, saved_serial, saved_sequence, saved_day;
    unsigned owner,op;
    bool booted, ready_page, can_save;
    int result;
    gate_t gate;
};

static bool exists(const char *root,const char *rel,long length)
{
    char path[340];
    struct stat s;
    return root && *root && snprintf(path,sizeof(path),"%s/%s",root,rel)<(int)sizeof(path) &&
           !stat(path,&s) && (length?s.st_size==length:s.st_size>0);
}

static int page_fetch(void *context,unsigned a,const lw_v6_library_entry_t *book,
                      uint32_t page,lw_v6_library_page_t *out);

static bool boot(lw_life_io_t *io)
{
    lw_life_t *w=&io->world;
    if (!lw_cel_bank_open(&io->bank,io->root)) return false;
    lw_life_caps_t caps=w->caps;
    caps.yard=caps.yard &&
        exists(io->root,"weather/courtyard-bench-empty-day.lwr",1228816) &&
        exists(io->root,"weather/courtyard-bench-empty-night.lwr",1228816);
    caps.kitchen=exists(io->root,"rooms/kitchen-day.lwrm",0) &&
        exists(io->root,"rooms/kitchen-dusk.lwrm",0) && exists(io->root,"rooms/kitchen-night.lwrm",0);
    caps.bedroom=caps.kitchen && exists(io->root,"rooms/bedroom.lwrm",0);
    const bool books=lw_v6_library_init(&io->library,io->root) && lw_life_catalog(w,&io->library);
    for (unsigned a=0;a<2;++a)
        caps.read[a]=books && io->bank.clips[a][LW_CEL_TAKE].count &&
            io->bank.clips[a][LW_CEL_READ].count && io->bank.clips[a][LW_CEL_PUT].count;
    lw_life_store_open(&io->store,io->save,&w->state,io->seed);
    /* A broken card may still be viewed with the established UI. Never
     * replace a future or damaged save with a fresh session on that card. */
    if (io->store.status==LW_STORE_CORRUPT || io->store.status==LW_STORE_CONFLICT ||
        io->store.status==LW_STORE_FUTURE) return false;
    for (unsigned a=0;a<2;++a) {
        unsigned r=w->state.people[a].room;
        if ((r==1 && !caps.yard) || (r==2 && !caps.kitchen) || (r==3 && !caps.bedroom)) return false;
    }
    lw_life_resume(w,&io->bank,caps,page_fetch,io);
    io->saved_serial=w->state.change_serial;
    io->saved_sequence=w->state.sequence;
    io->saved_day=w->state.day;
    io->can_save=io->store.writable;
    return lw_life_verify(w);
}

static void perform(lw_life_io_t *io)
{
    if (io->op==OPEN) io->result=boot(io)?1:-1;
    else if (io->op==PAGE)
        io->result=lw_life_fetch_sync(&io->library,io->owner,&io->book,io->page_no,&io->page);
    else io->result=lw_life_store_save(&io->store,&io->snapshot)?1:-1;
    publish(&io->gate,DONE);
}

#ifdef _WIN32
static unsigned __stdcall entry(void *arg) {perform(arg);return 0;}
#elif defined(ESP_PLATFORM)
static void entry(void *arg) {perform(arg);vTaskDeleteWithCaps(NULL);}
#else
static void *entry(void *arg) {perform(arg);return NULL;}
#endif

static bool launch(lw_life_io_t *io,unsigned op)
{
    io->op=op;io->result=0;
    publish(&io->gate,BUSY);
#ifdef _WIN32
    uintptr_t thread=_beginthreadex(NULL,0,entry,io,0,NULL);
    if (thread) {CloseHandle((HANDLE)thread);return true;}
#elif defined(ESP_PLATFORM)
    if (xTaskCreateWithCaps(entry,"lw-life-io",10240,io,tskIDLE_PRIORITY+1,NULL,
                           MALLOC_CAP_8BIT|MALLOC_CAP_SPIRAM)==pdPASS) return true;
#else
    pthread_t thread;
    if (pthread_create(&thread,NULL,entry,io)==0) {pthread_detach(thread);return true;}
#endif
    ++io->stats.failures;
    publish(&io->gate,IDLE);
    return false;
}

static void report(lw_life_io_t *io)
{
    lw_life_store_t *s=&io->store;
    io->stats.status=s->status;
    io->stats.commits=s->commits;
    io->stats.errors=s->errors;
    io->stats.written=s->bytes_written;
    io->stats.archived=s->archived;
    io->stats.generation=s->generation;
    io->stats.readonly=!io->can_save;
}

lw_life_io_t *lw_life_io_begin(const char *root,const char *save,lw_life_caps_t caps,uint32_t seed)
{
    if (!root || !save || !*save || strlen(root)>=sizeof(((lw_life_io_t *)0)->root) ||
        strlen(save)>=sizeof(((lw_life_io_t *)0)->save) || !exists(root,"life/actors.lwa6",0))
        return NULL;
    lw_life_io_t *io=lw_v6_space_alloc(sizeof(*io));
    if (!io) return NULL;
    memset(io,0,sizeof(*io));
    io->seed=seed;
    memcpy(io->root,root,strlen(root)+1u);
    memcpy(io->save,save,strlen(save)+1u);
    io->world.caps=caps;
    if (launch(io,OPEN)) return io;
    free(io);return NULL;
}

int lw_life_io_boot(lw_life_io_t *io,lw_life_t **world,const lw_v6_library_t **library)
{
    if (!io || io->op!=OPEN) return -1;
    if (acquire(&io->gate)!=DONE) return 0;
    report(io);
    if (io->result!=1) return -1;
    io->booted=true;
    *world=&io->world;
    *library=&io->library;
    publish(&io->gate,IDLE);
    return 1;
}

static int page_fetch(void *context,unsigned a,const lw_v6_library_entry_t *book,
                      uint32_t page,lw_v6_library_page_t *out)
{
    lw_life_io_t *io=context;
    if (acquire(&io->gate)!=IDLE) return 0;
    if (io->ready_page) {
        io->ready_page=false;
        if (io->owner==a && io->book.id==book->id && io->book.revision==book->revision &&
            io->page_no==page) {
            if (io->result==1) *out=io->page;
            return io->result;
        }
    }
    io->owner=a; io->page_no=page; io->book=*book;
    return launch(io,PAGE)?0:-1;
}

void lw_life_io_tick(lw_life_io_t *io,uint32_t now)
{
    if (!io || !io->booted) return;
    unsigned state=acquire(&io->gate);
    if (state==BUSY) return;
    if (state==DONE) {
        if (io->op==PAGE) {
            io->ready_page=true;
            ++io->stats.loads;
            if (io->result==-1) ++io->stats.failures;
        } else if (io->op==SAVE) {
            io->stats.pending_ms=now-io->requested;
            io->last_write=now;
            if (io->result==1) {
                io->saved_serial=io->snapshot.change_serial;
                io->saved_sequence=io->snapshot.sequence;
                io->saved_day=io->snapshot.day;
            } else if (io->store.status==LW_STORE_CONFLICT) io->can_save=false;
            report(io);
        }
        publish(&io->gate,IDLE);
    }
    if (io->ready_page && io->world.plan[io->owner].phase!=LW_PHASE_WAIT_PAGE) io->ready_page=false;
    if (!io->can_save || io->ready_page) return;
    const lw_life_state_t *s=&io->world.state;
    if (s->change_serial==io->saved_serial) return;
    if (io->stats.errors && now-io->last_write<10000u) return;
    if (s->sequence==io->saved_sequence && s->day==io->saved_day &&
        now-io->last_write<20000u) return;
    io->snapshot=*s;
    io->requested=now;
    (void)launch(io,SAVE);
}

void lw_life_io_stats(const lw_life_io_t *io,lw_life_io_stats_t *out)
{
    if (io && out) { *out=io->stats;out->busy=acquire((gate_t *)&io->gate)==BUSY; }
}

void lw_life_io_stop(lw_life_io_t *io)
{
    if (!io) return;
    /* Called only during teardown. Never free a buffer held by a worker. */
    while (acquire(&io->gate)==BUSY) {
#ifdef _WIN32
        Sleep(1);
#elif defined(ESP_PLATFORM)
        vTaskDelay(1);
#else
        struct timespec ms={0,1000000}; nanosleep(&ms,NULL);
#endif
    }
    if (io->booted && io->can_save)
        (void)lw_life_store_save(&io->store,&io->world.state);
    lw_cel_bank_close(&io->bank);
    free(io);
}
