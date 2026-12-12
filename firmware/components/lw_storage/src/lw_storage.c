#include "lw_storage.h"
#include "lw_fault.h"
#include "lw_path.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif
#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif
/* Frame slots. Four was enough for the old static desktop, where only two
 * images were ever shown, but the animated characters cycle eight 196 KB frames
 * each. With four slots the cache evicted on every frame change, so each sprite
 * frame fell back to a synchronous ~9 ms read from the TF card on the LVGL
 * thread - measured as cache misses=666 evictions=610 over ten seconds of an
 * idle desktop, and as LVGL timer gaps of 128 ms average against a 20 ms period.
 * Sixteen slots cover two full eight-frame cycles of the 256x256 characters.
 *
 * V4.4: sixteen was still derived from 256x256 only. The pet page's daily.lwp
 * is 320x320, i.e. 307,200 B/frame, and its live set is couple.seated 16 +
 * dog.idle 8 = 24 frames (the dog is either on the floor or on the bed, never
 * both - joint_bed in lw_app_pet.c picks one branch for the whole run). 24
 * frames cannot fit in 16 slots no matter how large the byte budget is. The
 * slot count - not the budget - was the binding constraint there, so every pet
 * frame evicted and re-read. 32 slots hold the whole pet live set (24) plus
 * headroom, and the byte budget in
 * lw_art.c still bounds total memory, so a larger slot count cannot
 * over-allocate: reserve() refuses to place a frame unless both a free slot and
 * the remaining byte budget allow it. */
#define ENTRIES 64
#define QUEUE 24
#define MAX_FRAME (4u*1024u*1024u)
typedef struct { char file[128]; uint64_t offset; size_t bytes; uint32_t generation; bool checksum; } cache_key_t;
typedef struct { cache_key_t key; uint8_t *data; uint64_t used; unsigned state; unsigned pins; uint32_t crc; } entry_t;
struct lw_file_cache {
    char root[512]; entry_t entries[ENTRIES]; cache_key_t queue[QUEUE]; unsigned head,count;
    uint32_t generation; uint64_t clock; bool stop,active; lw_file_cache_stats_t stats;
#ifdef ESP_PLATFORM
    SemaphoreHandle_t mutex,event,done; TaskHandle_t worker;
#elif defined(_WIN32)
    CRITICAL_SECTION mutex; HANDLE event,worker;
#else
    pthread_mutex_t mutex;
    pthread_cond_t event;
    pthread_t worker;
#endif
};
static void lock(lw_file_cache_t *c) {
#ifdef ESP_PLATFORM
    xSemaphoreTake(c->mutex,portMAX_DELAY);
#elif defined(_WIN32)
    EnterCriticalSection(&c->mutex);
#else
    pthread_mutex_lock(&c->mutex);
#endif
}
static void unlock(lw_file_cache_t *c) {
#ifdef ESP_PLATFORM
    xSemaphoreGive(c->mutex);
#elif defined(_WIN32)
    LeaveCriticalSection(&c->mutex);
#else
    pthread_mutex_unlock(&c->mutex);
#endif
}
static void signal_worker(lw_file_cache_t *c) {
#ifdef ESP_PLATFORM
    xSemaphoreGive(c->event);
#elif defined(_WIN32)
    SetEvent(c->event);
#else
    pthread_cond_signal(&c->event);
#endif
}
static void *pixels(size_t bytes) {
#ifdef ESP_PLATFORM
    return heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
    return malloc(bytes);
#endif
}
bool lw_storage_relative_path(const char *path)
{
    if (!path || !*path || strlen(path)>=128 || path[0]=='/' || path[strlen(path)-1]=='/') return false;
    const char *part=path;
    for (const char *p=path;;p++) {
        unsigned char ch=(unsigned char)*p;
        if (!ch || ch=='/') {
            size_t n=(size_t)(p-part); if (!n || (n==1 && *part=='.') || (n==2 && part[0]=='.' && part[1]=='.')) return false;
            if (!ch) break;
            part=p+1;
        } else if (!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'||ch=='-'||ch=='.')) return false;
    }
    return true;
}
static bool make_key(lw_file_cache_t *c,const char *file,uint64_t offset,size_t bytes,cache_key_t *key)
{
    if (!c || !lw_storage_relative_path(file) || !bytes || bytes>MAX_FRAME || offset>INT32_MAX || bytes>(uint64_t)INT32_MAX-offset) return false;
    memset(key,0,sizeof(*key)); strcpy(key->file,file); key->offset=offset; key->bytes=bytes; return true;
}
static bool same(const cache_key_t *a,const cache_key_t *b)
{ return a->offset==b->offset && a->bytes==b->bytes && a->generation==b->generation && a->checksum==b->checksum && !strcmp(a->file,b->file); }
static bool read_current(lw_file_cache_t *c, const cache_key_t *key)
{
    lock(c);
    const bool current = !c->stop && key->generation == c->generation;
    unlock(c);
    return current;
}
static bool read_file(lw_file_cache_t *c,const cache_key_t *key,void *dst,bool read_ahead)
{
    if (read_ahead && !read_current(c,key)) return false;
    char path[648]; if (!lw_path_join(path,sizeof(path),c->root,key->file)) return false;
    /* Injected read failure: reported exactly like a missing file, so the
     * caller keeps whatever frame is already on screen. */
    const bool injected=lw_fault_should_fail(LW_FAULT_CACHE_READ);
    bool ok=false;
#if defined(_WIN32)
    FILE *f=injected ? NULL : fopen(path,"rb");
    if (f) {
        if (fseek(f,(long)key->offset,SEEK_SET)==0) {
            size_t done=0;
            while (done<key->bytes && (!read_ahead || read_current(c,key))) {
                size_t chunk=key->bytes-done;
                if (read_ahead && chunk>128u*1024u) chunk=128u*1024u;
                if (fread((uint8_t *)dst+done,1,chunk,f)!=chunk) break;
                done+=chunk;
            }
            ok=done==key->bytes;
        }
        fclose(f);
    }
#else
    /* Bypass newlib's per-FILE mutex allocation. On a mounted card a
     * transient failure must remain an ordinary cache miss, not abort(). */
    const int fd=injected ? -1 : open(path,O_RDONLY);
    if (fd>=0) {
        off_t at;
        do { at=lseek(fd,(off_t)key->offset,SEEK_SET); } while (at<0 && errno==EINTR);
        if (at==(off_t)key->offset) {
            size_t done=0;
            while (done<key->bytes && (!read_ahead || read_current(c,key))) {
                size_t chunk=key->bytes-done;
                if (read_ahead && chunk>128u*1024u) chunk=128u*1024u;
                const ssize_t got=read(fd,(uint8_t *)dst+done,chunk);
                if (got<0 && errno==EINTR) continue;
                if (got<=0) break;
                done+=(size_t)got;
            }
            ok=done==key->bytes;
        }
        (void)close(fd);
    }
#endif
    lock(c);
    c->stats.reads++;
    if (!ok && (!read_ahead || (key->generation==c->generation && !c->stop))) c->stats.failures++;
    unlock(c);
    return ok;
}
/* Called while locked. In-flight buffers count against the same byte cap. */
static entry_t *reserve(lw_file_cache_t *c,const cache_key_t *key)
{
    if (key->bytes>c->stats.budget_bytes) return NULL;
    entry_t *slot=NULL;
    for (;;) {
        slot=NULL; entry_t *old=NULL;
        for (unsigned i=0;i<ENTRIES;i++) {
            entry_t *e=&c->entries[i];
            if (!e->state) slot=e;
            /* A borrowed frame is being drawn from right now: evicting it would
             * hand the renderer freed bytes. */
            if (e->state==2 && !e->pins && (!old || e->used<old->used)) old=e;
        }
        if (slot && key->bytes<=c->stats.budget_bytes-c->stats.resident_bytes) break;
        if (!old) return NULL;
        c->stats.resident_bytes-=old->key.bytes; free(old->data); memset(old,0,sizeof(*old)); c->stats.evictions++;
    }
    slot->data=pixels(key->bytes); if (!slot->data) return NULL;
    slot->key=*key; slot->state=1; slot->used=++c->clock;
    c->stats.resident_bytes+=key->bytes; c->stats.loading++;
    if (c->stats.resident_bytes>c->stats.peak_bytes) c->stats.peak_bytes=c->stats.resident_bytes;
    return slot;
}
static uint32_t range_crc32(const uint8_t *data, size_t bytes)
{
    /* A nibble table keeps the optional manifest integrity check bounded
     * without adding a second pass to regular sprite cache reads. */
    static const uint32_t table[16] = {
        0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu,
        0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
        0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
        0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu,
    };
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < bytes; ++i) {
        crc ^= data[i];
        crc = table[crc & 15u] ^ (crc >> 4);
        crc = table[crc & 15u] ^ (crc >> 4);
    }
    return ~crc;
}
static bool load_key(lw_file_cache_t *c,cache_key_t key,void *dst)
{
    lock(c);
    if (dst) key.generation=c->generation;
    else if (c->stop || key.generation != c->generation) { unlock(c); return false; }
    for (unsigned i=0;i<ENTRIES;i++) {
        entry_t *e=&c->entries[i];
        if (e->state && same(&e->key,&key)) {
            if (e->state==2) { e->used=++c->clock; c->stats.hits++; if (dst) memcpy(dst,e->data,key.bytes); unlock(c); return true; }
            /* A worker already owns this key. Demand may read into its own
             * destination without waiting for worker I/O or extra cache RAM. */
            c->stats.misses++; unlock(c); return dst ? read_file(c,&key,dst,false) : true;
        }
    }
    c->stats.misses++; entry_t *e=reserve(c,&key); unlock(c);
    if (!e) return dst ? read_file(c,&key,dst,false) : false;
    bool ok=read_file(c,&key,e->data,dst==NULL);
    if (ok && key.checksum) e->crc = range_crc32(e->data,key.bytes);
    lock(c); c->stats.loading--;
    if (ok && dst) memcpy(dst,e->data,key.bytes);
    if (ok && key.generation==c->generation && !c->stop) { e->state=2; if (!dst) c->stats.prefetched++; }
    else { c->stats.resident_bytes-=e->key.bytes; free(e->data); memset(e,0,sizeof(*e)); }
    unlock(c); return ok;
}
static const uint8_t *borrow(lw_file_cache_t *c, const char *relative, uint64_t offset,
                             size_t bytes, bool allow_read, uint32_t *crc)
{
    if (!c) return NULL;
    cache_key_t key;
    if (!make_key(c,relative,offset,bytes,&key)) return NULL;
    key.checksum = crc != NULL;
    lock(c); key.generation=c->generation;
    for (unsigned i=0;i<ENTRIES;i++) {
        entry_t *e=&c->entries[i];
        if (e->state==2 && same(&e->key,&key)) {
            e->pins++; e->used=++c->clock; c->stats.hits++; c->stats.borrows++;
            if (crc) *crc=e->crc;
            const uint8_t *data=e->data; unlock(c); return data;
        }
    }
    /* Not resident. Claim a slot before reading so the bytes can stay pinned;
     * reserve() only skips pinned and in-flight entries, so a cache that is
     * entirely borrowed returns NULL here and the caller copies through
     * lw_file_cache_read as before. */
    c->stats.misses++; c->stats.borrow_misses++;
    entry_t *e=allow_read ? reserve(c,&key) : NULL;
    unlock(c);
    if (!e) return NULL;
    bool ok=read_file(c,&key,e->data,false);
    lock(c); c->stats.loading--;
    if (ok && key.generation==c->generation && !c->stop) {
        e->state=2; e->pins=1; e->used=++c->clock;
        unlock(c); return e->data;
    }
    c->stats.resident_bytes-=e->key.bytes; free(e->data); memset(e,0,sizeof(*e));
    unlock(c); return NULL;
}
const uint8_t *lw_file_cache_borrow(lw_file_cache_t *c, const char *relative, uint64_t offset, size_t bytes)
{
    return borrow(c, relative, offset, bytes, true, NULL);
}
const uint8_t *lw_file_cache_borrow_ready(lw_file_cache_t *c, const char *relative, uint64_t offset, size_t bytes)
{
    return borrow(c, relative, offset, bytes, false, NULL);
}
const uint8_t *lw_file_cache_borrow_ready_crc(lw_file_cache_t *c,const char *relative,
                                              uint64_t offset,size_t bytes,uint32_t *crc)
{
    return crc ? borrow(c, relative, offset, bytes, false, crc) : NULL;
}
void lw_file_cache_unborrow(lw_file_cache_t *c,const void *data)
{
    if (!c || !data) return;
    lock(c);
    for (unsigned i=0;i<ENTRIES;i++) {
        entry_t *e=&c->entries[i];
        if (e->data != data) continue;
        if (e->pins) e->pins--;
        /* Invalidation discards the key immediately but preserves the bytes
         * already loaned to a live draw until its last pin is released. */
        if (!e->pins && e->key.generation != c->generation) {
            c->stats.resident_bytes -= e->key.bytes;
            free(e->data);
            memset(e, 0, sizeof(*e));
        }
        break;
    }
    unlock(c);
}
static void worker_loop(lw_file_cache_t *c){
    for (;;) {
        cache_key_t key={0}; bool work=false;
        lock(c);
#if !defined(ESP_PLATFORM) && !defined(_WIN32)
        while (!c->stop && !c->count) pthread_cond_wait(&c->event,&c->mutex);
#endif
        bool stop=c->stop;
        if (!stop && c->count) { key=c->queue[c->head]; c->head=(c->head+1)%QUEUE; c->count--; work=true; c->active=true; }
        unlock(c); if (stop) break;
        if (work) {
            /* Verify the generation under the same lock that reserves the
             * buffer. A check before dispatch races with invalidation. */
            (void)load_key(c,key,NULL);
            lock(c); c->active=false; unlock(c);
        } else {
#ifdef ESP_PLATFORM
            xSemaphoreTake(c->event,portMAX_DELAY);
#elif defined(_WIN32)
            WaitForSingleObject(c->event,INFINITE);
#endif
        }
    }
}
#ifdef ESP_PLATFORM
static void worker(void *arg) { lw_file_cache_t *c=arg; worker_loop(c); xSemaphoreGive(c->done); vTaskDelete(NULL); }
#elif defined(_WIN32)
static DWORD WINAPI worker(void *arg) { worker_loop(arg); return 0; }
#else
static void *worker(void *arg) { worker_loop(arg); return NULL; }
#endif
static lw_file_cache_t *open_cache(const char *root,size_t budget,bool validate_root)
{
    struct stat info;
    if (!root || !*root || strlen(root)>=512 || !budget || budget>16u*1024u*1024u) return NULL;
    if (validate_root && (stat(root,&info) || !(info.st_mode&S_IFDIR))) return NULL;
#ifdef ESP_PLATFORM
    /* Cache keys/queues are plain data; FreeRTOS handles and task stacks
     * keep their own internal allocations. Preserve internal RAM for them
     * and other system users, irrespective of the malloc size threshold. */
    lw_file_cache_t *c=heap_caps_calloc(1,sizeof(*c),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
    lw_file_cache_t *c=calloc(1,sizeof(*c));
#endif
    if (!c) return NULL;
    strcpy(c->root,root); c->stats.budget_bytes=budget; c->stats.metadata_bytes=sizeof(*c);
#ifdef ESP_PLATFORM
    c->mutex=xSemaphoreCreateMutex(); c->event=xSemaphoreCreateBinary(); c->done=xSemaphoreCreateBinary();
    if (!c->mutex || !c->event || !c->done) {
        if (c->mutex) vSemaphoreDelete(c->mutex);
        if (c->event) vSemaphoreDelete(c->event);
        if (c->done) vSemaphoreDelete(c->done);
        free(c); return NULL;
    }
    if (xTaskCreate(worker,"lw-read-ahead",4096,c,3,&c->worker)!=pdPASS) c->worker=NULL;
#elif defined(_WIN32)
    InitializeCriticalSection(&c->mutex); c->event=CreateEventA(NULL,FALSE,FALSE,NULL);
    if (c->event) c->worker=CreateThread(NULL,0,worker,c,0,NULL);
#else
    if (pthread_mutex_init(&c->mutex,NULL) != 0) { free(c); return NULL; }
    if (pthread_cond_init(&c->event,NULL) != 0) {
        pthread_mutex_destroy(&c->mutex);
        free(c);
        return NULL;
    }
    if (pthread_create(&c->worker,NULL,worker,c) != 0) {
        pthread_cond_destroy(&c->event);
        pthread_mutex_destroy(&c->mutex);
        free(c);
        return NULL;
    }
#endif
#if defined(ESP_PLATFORM) || defined(_WIN32)
    if (!c->worker) { lw_file_cache_close(c); return NULL; }
#endif
    return c;
}
lw_file_cache_t *lw_file_cache_open(const char *root,size_t budget)
{ return open_cache(root,budget,true); }

lw_file_cache_t *lw_file_cache_open_async(const char *root,size_t budget)
{ return open_cache(root,budget,false); }

bool lw_file_cache_read(lw_file_cache_t *c,const char *file,uint64_t offset,void *dst,size_t bytes)
{ cache_key_t key; return dst && make_key(c,file,offset,bytes,&key) && load_key(c,key,dst); }
static bool prefetch(lw_file_cache_t *c,const char *file,uint64_t offset,size_t bytes,bool checksum)
{
    cache_key_t key; if (!make_key(c,file,offset,bytes,&key)) return false;
    key.checksum=checksum;
    lock(c); key.generation=c->generation;
    for (unsigned i=0;i<ENTRIES;i++) if (c->entries[i].state && same(&c->entries[i].key,&key)) { unlock(c); return true; }
    for (unsigned i=0;i<c->count;i++) if (same(&c->queue[(c->head+i)%QUEUE],&key)) { unlock(c); return true; }
    if (c->count==QUEUE || c->stop) { c->stats.queue_drops++; unlock(c); return false; }
    c->queue[(c->head+c->count)%QUEUE]=key; c->count++; unlock(c); signal_worker(c); return true;
}
bool lw_file_cache_prefetch(lw_file_cache_t *c,const char *file,uint64_t offset,size_t bytes)
{ return prefetch(c,file,offset,bytes,false); }
bool lw_file_cache_prefetch_crc(lw_file_cache_t *c,const char *file,uint64_t offset,size_t bytes)
{ return prefetch(c,file,offset,bytes,true); }
void lw_file_cache_invalidate(lw_file_cache_t *c)
{
    if (!c) return;
    lock(c); c->generation++; c->head=c->count=0;
    for (unsigned i = 0; i < ENTRIES; ++i) {
        entry_t *e = &c->entries[i];
        if (e->state != 2 || e->pins) continue;
        c->stats.resident_bytes -= e->key.bytes;
        free(e->data);
        memset(e, 0, sizeof(*e));
    }
    unlock(c);
}
lw_file_cache_stats_t lw_file_cache_stats(lw_file_cache_t *c)
{ lw_file_cache_stats_t stats={0}; if (c) { lock(c); stats=c->stats; stats.pending=c->count+(c->active ? 1u : 0u); unlock(c); } return stats; }
void lw_file_cache_close(lw_file_cache_t *c)
{
    if (!c) return;
    lock(c); c->stop=true; c->count=0; unlock(c);
#if defined(ESP_PLATFORM) || defined(_WIN32)
    if (c->worker) {
        signal_worker(c);
#ifdef ESP_PLATFORM
        xSemaphoreTake(c->done,portMAX_DELAY);
#else
        WaitForSingleObject(c->worker,INFINITE); CloseHandle(c->worker);
#endif
    }
#else
    signal_worker(c);
    pthread_join(c->worker,NULL);
#endif
    for (unsigned i=0;i<ENTRIES;i++) free(c->entries[i].data);
#ifdef ESP_PLATFORM
    vSemaphoreDelete(c->mutex); vSemaphoreDelete(c->event); vSemaphoreDelete(c->done);
#elif defined(_WIN32)
    if (c->event) CloseHandle(c->event);
    DeleteCriticalSection(&c->mutex);
#else
    pthread_cond_destroy(&c->event);
    pthread_mutex_destroy(&c->mutex);
#endif
    free(c);
}
