#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "lw_storage.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#endif
static unsigned checks,failures;
#define CHECK(name,expr) do { checks++; if (!(expr)) { failures++; printf("FAIL %s line %d\n",name,__LINE__); } } while(0)
#define FRAME 2048
static void pause_worker(void)
{
#ifdef _WIN32
    Sleep(1);
#else
    const struct timespec delay={0,1000000};
    nanosleep(&delay,NULL);
#endif
}
static long open_handles(void)
{
#ifdef _WIN32
    DWORD count;
    return GetProcessHandleCount(GetCurrentProcess(),&count) ? (long)count : -1;
#else
    DIR *dir=opendir("/proc/self/fd");
    if (!dir) return -1;
    long count=0;
    while (readdir(dir)) count++;
    closedir(dir);
    return count;
#endif
}
static bool idle(lw_file_cache_t *c)
{
    for (unsigned i=0;i<3000;i++) { lw_file_cache_stats_t s=lw_file_cache_stats(c); if (!s.pending && !s.loading) return true; pause_worker(); }
    return false;
}
static bool pattern(const uint8_t *data,unsigned frame)
{ for (unsigned i=0;i<FRAME;i++) if (data[i]!=(uint8_t)(frame*37+i)) return false; return true; }
int main(int argc,char **argv)
{
    if (argc!=2) return 2;
#ifdef _WIN32
    _mkdir(argv[1]);
#else
    mkdir(argv[1],0700);
#endif
    char file[600]; snprintf(file,sizeof(file),"%s/frames.dat",argv[1]);
    FILE *f=fopen(file,"wb"); if (!f) return 2;
    for (unsigned i=0;i<16*FRAME;i++) fputc((int)((i/FRAME*37+i%FRAME)&255),f);
    fclose(f);
    const char *bad[]={"../frames.dat","a/../frames.dat","/frames.dat","C:/frames.dat","a\\frames.dat","a//b","a/",".","..",""};
    for (unsigned i=0;i<sizeof(bad)/sizeof(bad[0]);i++) CHECK("reject unsafe relative paths",!lw_storage_relative_path(bad[i]));
    CHECK("nested ASCII paths accepted",lw_storage_relative_path("characters/boy/idle_01.dat"));
    CHECK("missing root gracefully fails",lw_file_cache_open("D:/__littleworld_missing_root__",4096)==NULL);
    lw_file_cache_t *c=lw_file_cache_open(argv[1],3*FRAME); CHECK("existing local filesystem opens",c!=NULL); if (!c) return 2;
    uint8_t data[FRAME],large[4*FRAME];
    CHECK("read precise file slice",lw_file_cache_read(c,"frames.dat",FRAME,data,FRAME) && pattern(data,1));
    uint32_t reads=lw_file_cache_stats(c).reads;
    CHECK("cached read is correct",lw_file_cache_read(c,"frames.dat",FRAME,data,FRAME) && pattern(data,1));
    CHECK("cache hit avoids I/O",lw_file_cache_stats(c).reads==reads && lw_file_cache_stats(c).hits>0);
    CHECK("enqueue actual asynchronous read",lw_file_cache_prefetch(c,"frames.dat",2*FRAME,FRAME)); CHECK("worker finishes",idle(c));
    reads=lw_file_cache_stats(c).reads;
    CHECK("prefetched bytes are correct",lw_file_cache_read(c,"frames.dat",2*FRAME,data,FRAME) && pattern(data,2));
    CHECK("prefetch produced a cache hit",lw_file_cache_stats(c).reads==reads && lw_file_cache_stats(c).prefetched>0);
    CHECK("third frame",lw_file_cache_read(c,"frames.dat",3*FRAME,data,FRAME));
    CHECK("touch LRU",lw_file_cache_read(c,"frames.dat",FRAME,data,FRAME));
    CHECK("evict least recently used",lw_file_cache_read(c,"frames.dat",4*FRAME,data,FRAME) && lw_file_cache_stats(c).evictions>0);
    reads=lw_file_cache_stats(c).reads; CHECK("recent frame survived eviction",lw_file_cache_read(c,"frames.dat",FRAME,data,FRAME) && lw_file_cache_stats(c).reads==reads);
    CHECK("larger-than-budget bypass still reads",lw_file_cache_read(c,"frames.dat",0,large,sizeof(large)) && pattern(large,0));
    CHECK("memory cap includes in-flight buffers",lw_file_cache_stats(c).peak_bytes<=3*FRAME);
    reads=lw_file_cache_stats(c).reads;
    CHECK("nonresident borrow stays on the fast path",
          lw_file_cache_borrow_ready(c,"frames.dat",7*FRAME,FRAME)==NULL &&
          lw_file_cache_stats(c).reads==reads);
    CHECK("requested frame loads on the worker",lw_file_cache_prefetch(c,"frames.dat",7*FRAME,FRAME) && idle(c));
    reads=lw_file_cache_stats(c).reads;
    const uint8_t *ready=lw_file_cache_borrow_ready(c,"frames.dat",7*FRAME,FRAME);
    CHECK("resident borrow pins exact bytes without I/O",ready && pattern(ready,7) &&
          lw_file_cache_stats(c).reads==reads);
    lw_file_cache_invalidate(c);
    CHECK("invalidated pinned data remains valid for the renderer",ready && pattern(ready,7) &&
          lw_file_cache_stats(c).resident_bytes==FRAME &&
          lw_file_cache_borrow_ready(c,"frames.dat",7*FRAME,FRAME)==NULL);
    lw_file_cache_unborrow(c,ready);
    CHECK("last pin frees invalidated resident bytes",lw_file_cache_stats(c).resident_bytes==0);

    uint32_t crc=0;
    CHECK("CRC borrow is non-blocking until the worker is done",
          lw_file_cache_borrow_ready_crc(c,"frames.dat",7*FRAME,FRAME,&crc)==NULL);
    CHECK("enqueue an exact range CRC on the worker",
          lw_file_cache_prefetch_crc(c,"frames.dat",7*FRAME,FRAME) && idle(c));
    reads=lw_file_cache_stats(c).reads;
    const uint8_t *checked=lw_file_cache_borrow_ready_crc(c,"frames.dat",7*FRAME,FRAME,&crc);
    CHECK("optional CRC matches standard CRC32 with no foreground I/O",
          checked && pattern(checked,7) && crc==UINT32_C(0x8d130b07) &&
          lw_file_cache_stats(c).reads==reads);
    lw_file_cache_unborrow(c,checked);
    lw_file_cache_invalidate(c);

    /* A phase change detaches the old background but can reuse it while its
     * bytes still fit. Motion reads must be able to evict the old phase. */
    CHECK("two scene phases can be prefetched",
          lw_file_cache_prefetch(c,"frames.dat",0,FRAME) &&
          lw_file_cache_prefetch(c,"frames.dat",FRAME,FRAME) && idle(c));
    const uint8_t *day=lw_file_cache_borrow_ready(c,"frames.dat",0,FRAME);
    const uint8_t *night=lw_file_cache_borrow_ready(c,"frames.dat",FRAME,FRAME);
    CHECK("both scene phases were ready",day && pattern(day,0) && night && pattern(night,1));
    lw_file_cache_unborrow(c,day);
    CHECK("motion frames fit after changing phases",
          lw_file_cache_prefetch(c,"frames.dat",2*FRAME,FRAME) &&
          lw_file_cache_prefetch(c,"frames.dat",3*FRAME,FRAME) && idle(c));
    CHECK("old phase may be evicted while active pixels stay pinned",
          lw_file_cache_borrow_ready(c,"frames.dat",0,FRAME)==NULL && night && pattern(night,1));
    lw_file_cache_unborrow(c,night);

    CHECK("missing file returns failure",!lw_file_cache_read(c,"missing.dat",0,data,FRAME));
    CHECK("truncated frame fails",!lw_file_cache_read(c,"frames.dat",16*FRAME-4,data,FRAME));
    CHECK("32bit offset overflow rejected",!lw_file_cache_read(c,"frames.dat",UINT64_MAX,data,FRAME));
    lw_file_cache_invalidate(c); CHECK("invalidate frees ready cache",lw_file_cache_stats(c).resident_bytes==0);
    f=fopen(file,"r+b"); if (!f) return 2; fputc(99,f); fclose(f);
    CHECK("invalidate reads changed file",lw_file_cache_read(c,"frames.dat",0,data,FRAME) && data[0]==99);
    for (unsigned i=0;i<100;i++) { (void)lw_file_cache_prefetch(c,"frames.dat",(i%16)*FRAME,FRAME); lw_file_cache_invalidate(c); }
    CHECK("invalidation finishes bounded",idle(c) && lw_file_cache_stats(c).peak_bytes<=3*FRAME);
    lw_file_cache_close(c);
    long before=open_handles();
    bool clean=true;
    for (unsigned i=0;i<100;i++) { c=lw_file_cache_open(argv[1],FRAME); if (!c) { clean=false; break; } (void)lw_file_cache_prefetch(c,"frames.dat",FRAME,FRAME); lw_file_cache_close(c); }
    long after=open_handles();
    CHECK("100 close cycles join active workers",clean && before>=0 && after>=0 && after<=before);
    printf("Storage: %u checks, %u failures; handles %ld -> %ld\n",checks,failures,before,after);
    return failures ? 1 : 0;
}
