/* Little World resident cognition end-to-end host test. SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include "lw_v52_resident_brain.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s\n", __LINE__, #x); exit(1); } } while (0)
static struct { uint8_t bytes[LW_RB_SAVE_BYTES]; size_t n; } disk[2];
static bool tear;
static unsigned writes;
static unsigned index_of(const char *key)
{
    CHECK(strcmp(key,"lwbrain_a")==0 || strcmp(key,"lwbrain_b")==0);
    return key[8]=='b' ? 1u : 0u;
}
static bool read_key(const char *key,void *buf,size_t *len)
{
    const unsigned i=index_of(key);
    if (!disk[i].n || *len<disk[i].n) return false;
    *len=disk[i].n; memcpy(buf,disk[i].bytes,*len); return true;
}
static bool write_key(const char *key,const void *buf,size_t n)
{
    const unsigned i=index_of(key);
    CHECK(n==LW_RB_SAVE_BYTES);
    ++writes;
    disk[i].n=tear ? n/2u : n;
    memcpy(disk[i].bytes,buf,disk[i].n);
    return !tear;
}
static void clear_storage(void) { memset(disk,0,sizeof(disk)); writes=0u; tear=false; }
static void step(lw_resident_brain_t *s,unsigned dt,uint32_t day) { lw_resident_brain_tick(s,dt,day,0,true); }
static void start(lw_resident_brain_t *s,uint32_t day)
{
    step(s,0u,day); lw_resident_brain_nudge(s); step(s,0u,day);
}
static void pass_first(lw_resident_brain_t *s,uint32_t day)
{
    step(s,99999u,day);
    CHECK(lw_resident_brain_line(s,NULL) && s->remaining_ms==LW_RB_LINE_MS-1000u);
    for (unsigned i=0;i<3u;++i) step(s,1000u,day);
    CHECK(!lw_resident_brain_line(s,NULL));
    step(s,LW_RB_GAP_MS,day);
    CHECK(lw_resident_brain_line(s,NULL));
}
static void end_reply(lw_resident_brain_t *s,uint32_t day)
{
    for (unsigned i=0;i<4u;++i) step(s,1000u,day);
    CHECK(!lw_resident_brain_line(s,NULL));
}
static void test_context_and_persistence(void)
{
    const uint32_t day=20261209u;
    lw_resident_brain_t s, r;
    lw_resident_brain_init(&s);
    CHECK(lw_resident_brain_profile(0)->preferred!=lw_resident_brain_profile(1)->preferred);
    CHECK(!lw_resident_brain_profile(2));
    start(&s,20260229u);
    CHECK(!lw_resident_brain_observe(&s,0,LW_BRAIN_PET,0));
    start(&s,day);
    CHECK(!lw_resident_brain_line(&s,NULL) && writes==0u);
    CHECK(!lw_resident_brain_observe(&s,2,LW_BRAIN_BOOK_RETURNED,3));
    CHECK(!lw_resident_brain_observe(&s,1,LW_BRAIN_BOOK_RETURNED,4));
    CHECK(!lw_resident_brain_observe(&s,1,(lw_resident_brain_kind_t)42,0));
    CHECK(lw_resident_brain_observe(&s,0,LW_BRAIN_WINDOW,0));
    CHECK(!lw_resident_brain_observe(&s,0,LW_BRAIN_WINDOW,0));
    CHECK(lw_resident_brain_diary_count(&s,0)==1u && !lw_resident_brain_diary_count(&s,1));
    CHECK(!lw_resident_brain_shared(&s,0) && !lw_resident_brain_memory(&s,1,0));
    start(&s,day);
    CHECK(!lw_resident_brain_line(&s,NULL));

    CHECK(lw_resident_brain_observe(&s,1,LW_BRAIN_BOOK_RETURNED,0));
    start(&s,day);
    unsigned who=9u,readback=0u;
    const lw_resident_brain_event_t *e=lw_resident_brain_offer_reply(&s,&who);
    CHECK(e && who==0u && e->kind==LW_BRAIN_BOOK_RETURNED && e->id==2u);
    CHECK(lw_resident_brain_line(&s,&readback) && readback==1u);
    CHECK(!lw_resident_brain_model_line(&s,e->id,day+1u,0,"No"));
    CHECK(!lw_resident_brain_model_line(&s,e->id+1u,day,0,"No"));
    CHECK(!lw_resident_brain_model_line(&s,e->id,day,1,"No"));
    CHECK(!lw_resident_brain_model_line(&s,e->id,day,0,"no\nway"));
    CHECK(!lw_resident_brain_model_line(&s,e->id,day,0,"<cue>"));
    CHECK(!lw_resident_brain_model_line(&s,e->id,day,0,"\xe0\x80\xbc"));
    CHECK(!lw_resident_brain_model_line(&s,e->id,day,0,"12345678901234567890123456789012345678901234567890123456789012345!!"));
    CHECK(lw_resident_brain_model_line(&s,e->id,day,0,"那我也想看看。"));
    CHECK(!lw_resident_brain_offer_reply(&s,NULL));
    pass_first(&s,day);
    CHECK(!strcmp(lw_resident_brain_line(&s,&readback),"那我也想看看。") && readback==0u);
    end_reply(&s,day);
    CHECK(lw_resident_brain_context(&s,0,0)->id==2u && lw_resident_brain_context(&s,1,0)->id==2u);
    CHECK(lw_resident_brain_memory(&s,0,0)->id==1u && lw_resident_brain_memory(&s,1,0)->id==2u);
    CHECK(!lw_resident_brain_shared(&s,0));

    lw_resident_brain_init(&r);
    CHECK(r.saved && r.writable && lw_resident_brain_context(&r,1,0)->id==2u);
    CHECK(!r.model_reply[0] && lw_resident_brain_diary_count(&r,1)==1u);
    uint32_t noted=0;
    CHECK(lw_resident_brain_diary(&r,1,0,&noted) && noted==day);
    start(&r,day);
    CHECK(!lw_resident_brain_line(&r,NULL) && !lw_resident_brain_observe(&r,1,LW_BRAIN_BOOK_RETURNED,0));
    start(&r,day+1u);
    CHECK(strstr(lw_resident_brain_line(&r,NULL),"昨天")!=NULL);
    pass_first(&r,day+1u); end_reply(&r,day+1u);
    CHECK(lw_resident_brain_context(&r,0,0)->day==day+1u);
    CHECK(lw_resident_brain_diary_count(&r,1)==1u); /* recall is not an action */
    start(&r,day+1u);
    CHECK(!lw_resident_brain_line(&r,NULL));
    CHECK(lw_resident_brain_observe(&r,0,LW_BRAIN_PET,3));
    CHECK(lw_resident_brain_shared(&r,0)->id==3u && lw_resident_brain_memory(&r,1,0)->id==3u);
    start(&r,day+1u);
    CHECK(lw_resident_brain_line(&r,NULL));
    lw_resident_brain_tick(&r,7000u,day+1u,1,false);
    CHECK(!lw_resident_brain_line(&r,NULL) && !lw_resident_brain_observe(&r,0,LW_BRAIN_GARDEN,3));
    CHECK(lw_resident_brain_context(&r,0,0)->id==2u); /* interrupted bubble not a full exchange */
}
static void test_recovery_and_bound(void)
{
    const uint32_t day=20261209u;
    lw_resident_brain_t s,r;
    clear_storage();
    lw_resident_brain_init(&s); step(&s,0,day);
    CHECK(lw_resident_brain_observe(&s,0,LW_BRAIN_GARDEN,3));
    tear=true;
    CHECK(lw_resident_brain_observe(&s,1,LW_BRAIN_WINDOW,0));
    CHECK(s.dirty && s.retry_ms>0u);
    lw_resident_brain_init(&r);
    CHECK(r.saved && r.sequence==1u && lw_resident_brain_memory(&r,1,0)->id==1u);
    tear=false;
    CHECK(lw_resident_brain_flush(&s));
    CHECK(!s.dirty && s.slot==1u);
    disk[1].bytes[20] ^=1u;
    lw_resident_brain_init(&r); CHECK(r.sequence==1u && r.writable);
    disk[1].bytes[4]=2u;
    lw_resident_brain_init(&r); CHECK(r.sequence==1u && !r.writable);
    const unsigned before=writes;
    step(&r,0,day); CHECK(lw_resident_brain_observe(&r,1,LW_BRAIN_WINDOW,0));
    CHECK(writes==before && disk[1].bytes[4]==2u);

    clear_storage();lw_resident_brain_init(&s);
    for (uint32_t d=20261211u;d<=20261225u;++d) {
        step(&s,0,d);CHECK(lw_resident_brain_observe(&s,0,LW_BRAIN_WINDOW,0));
    }
    lw_resident_brain_init(&r);
    CHECK(lw_resident_brain_diary_count(&r,0)==LW_RB_CAPACITY && !lw_resident_brain_diary_count(&r,1));
    CHECK(lw_resident_brain_memory(&r,0,0)->day==20261225u &&
          lw_resident_brain_memory(&r,0,LW_RB_CAPACITY-1u)->day==20261218u);
}
int main(void)
{
    static const lw_platform_t mock={.storage_read=read_key,.storage_write=write_key};
    lw_platform_set(&mock);
    clear_storage();test_context_and_persistence();test_recovery_and_bound();
    puts("resident recall, privacy, short replies, timing and A/B persistence passed");
    return 0;
}
