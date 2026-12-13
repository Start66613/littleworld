/* Tracked requested bytes, not whole-process memory or true device heap. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "r5_meter.h"
typedef struct {void *addr;size_t bytes;unsigned tag;} entry;
static entry tracked[64];
static SRWLOCK lock=SRWLOCK_INIT;
static size_t current[4],peak,issue,live,nread;
static unsigned installed;
static void report(const char *label,unsigned t,unsigned cam,unsigned kind,unsigned key)
{
    fprintf(stderr,"R5_METER,%s,%u,%u,%u,%u,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n",
        label,t,cam,kind,key,current[0],current[1],current[2],current[3],live,peak,issue,nread);
}
static void finish(void){
    AcquireSRWLockExclusive(&lock);
    report("exit",0,0,0,0);
    ReleaseSRWLockExclusive(&lock);
}
void *r5_take(void *addr,size_t bytes,unsigned tag)
{
    AcquireSRWLockExclusive(&lock);
    if(!installed){atexit(finish);installed=1;}
    unsigned j=0;
    for(;j<64 && tracked[j].addr;++j);
    if(!addr || j==64 || tag>=4) ++issue;
    else {
        tracked[j]=(entry){addr,bytes,tag};
        current[tag]+=bytes;
        live+=bytes;
        if(live>peak)peak=live;
    }
    report("add",0,0,tag,(unsigned)bytes);
    ReleaseSRWLockExclusive(&lock);
    return addr;
}
void r5_release(void *addr)
{
    if(!addr)return;
    AcquireSRWLockExclusive(&lock);
    unsigned j=0;
    for(;j<64 && tracked[j].addr!=addr;++j);
    if(j==64)++issue;
    else {
        const entry e=tracked[j];
        current[e.tag]-=e.bytes;
        live-=e.bytes;
        tracked[j]=(entry){0};
        report("free",0,0,e.tag,(unsigned)e.bytes);
    }
    free(addr);
    ReleaseSRWLockExclusive(&lock);
}
void r5_sample(unsigned t,unsigned cam,unsigned kind,unsigned key)
{
    AcquireSRWLockExclusive(&lock);
    report("sample",t,cam,kind,key);
    ReleaseSRWLockExclusive(&lock);
}
void r5_painted(void)
{
    AcquireSRWLockExclusive(&lock);++nread;ReleaseSRWLockExclusive(&lock);
}
