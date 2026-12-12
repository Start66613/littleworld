/* Little World local resident memory. No network or private chat imports.
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "lw/lw_platform.h"
#include "lw/lw_state.h"
#include "lw/lw_time.h"

typedef enum {
    LW_BRAIN_BOOK_READ = 1, LW_BRAIN_BOOK_RETURNED, LW_BRAIN_WINDOW,
    LW_BRAIN_PET, LW_BRAIN_GARDEN
} lw_resident_brain_kind_t;

typedef struct {
    const char *name, *voice, *interest;
    lw_resident_brain_kind_t preferred;
} lw_resident_brain_profile_t;

typedef struct {
    uint32_t day, id;
    uint8_t kind, actor, scene, flags;
} lw_resident_brain_event_t;

enum { LW_RB_CAPACITY = 8, LW_RB_LANES = 5, LW_RB_VERSION = 1,
       LW_RB_RECORD_BYTES = 12, LW_RB_HEADER_BYTES = 20,
       LW_RB_PAYLOAD = LW_RB_HEADER_BYTES + LW_RB_LANES * LW_RB_CAPACITY * LW_RB_RECORD_BYTES,
       LW_RB_SAVE_BYTES = LW_RB_PAYLOAD + 4,
       LW_RB_SHARED = 2, LW_RB_TALK = 3,
       LW_RB_ROLE_MASK = 3, LW_RB_TOLD = 4, LW_RB_RECALLED = 8,
       LW_RB_LINE_MS = 3400, LW_RB_GAP_MS = 550, LW_RB_COOLDOWN_MS = 6500,
       LW_RB_RETRY_MS = 30000, LW_RB_REPLY_BYTES = 64 };

typedef struct {
    lw_resident_brain_event_t v[LW_RB_CAPACITY];
    uint8_t n;
} lw_resident_brain_lane_t;

typedef struct {
    lw_resident_brain_lane_t lanes[LW_RB_LANES];
    lw_resident_brain_event_t active;
    char model_reply[LW_RB_REPLY_BYTES+1];
    uint32_t generation, sequence, day, remaining_ms, cooldown_ms, retry_ms;
    uint8_t phase, scene, slot;
    bool visible, recall, saved, writable, dirty;
} lw_resident_brain_t;

static inline const lw_resident_brain_profile_t *lw_resident_brain_profile(unsigned actor)
{
    static const lw_resident_brain_profile_t p[2] = {
        {"住户 A", "话短，先观察现状再说；容易注意到门窗和光线。", "窗边、庭院", LW_BRAIN_WINDOW},
        {"住户 B", "说话轻松，常从一点生活小事接起。", "书、宠物", LW_BRAIN_BOOK_RETURNED},
    };
    return actor < 2u ? &p[actor] : NULL;
}

static inline bool lw_rb_valid_day(uint32_t day)
{
    return lw_date_valid((lw_date_t){(int)(day / 10000u), (int)(day / 100u % 100u), (int)(day % 100u)});
}
static inline int lw_rb_ordinal(uint32_t day)
{
    return lw_days_from_civil((int)(day / 10000u), (int)(day / 100u % 100u), (int)(day % 100u));
}
static inline uint32_t lw_rb_get32(const uint8_t *b)
{
    return b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
}
static inline void lw_rb_put32(uint8_t *b, uint32_t x)
{
    for (unsigned i=0; i<4u; ++i) b[i]=(uint8_t)(x>>(8u*i));
}
static inline const char *lw_rb_key(unsigned slot) { return slot ? "lwbrain_b" : "lwbrain_a"; }

static inline bool lw_rb_record_valid(lw_resident_brain_event_t e, unsigned lane, uint32_t latest)
{
    if (!e.id || e.id>latest || !lw_rb_valid_day(e.day) || e.actor>1u || e.scene>1u ||
        e.kind<LW_BRAIN_BOOK_READ || e.kind>LW_BRAIN_GARDEN || (e.flags & 0xf0u) != 0u) return false;
    if (!(e.flags & (1u<<e.actor))) return false;
    if (lane < 2u && !(e.flags & (1u<<lane))) return false;
    if (lane == LW_RB_SHARED && (e.flags&LW_RB_ROLE_MASK) != LW_RB_ROLE_MASK) return false;
    if (lane >= LW_RB_TALK && !(e.flags&LW_RB_TOLD)) return false;
    if ((e.flags & LW_RB_RECALLED) && !(e.flags & LW_RB_TOLD)) return false;
    return true;
}

static inline lw_resident_brain_event_t lw_rb_read_record(const uint8_t *b)
{
    return (lw_resident_brain_event_t){lw_rb_get32(b), lw_rb_get32(b+4), b[8], b[9], b[10], b[11]};
}

static inline bool lw_rb_decode(lw_resident_brain_t *s, const uint8_t *b, unsigned slot)
{
    if (memcmp(b,"LWRB",4) || b[4]!=LW_RB_VERSION || b[5] || b[11] ||
        lw_rb_get32(b+LW_RB_PAYLOAD)!=lw_crc32(b,LW_RB_PAYLOAD)) return false;
    const uint32_t gen=lw_rb_get32(b+12), seq=lw_rb_get32(b+16);
    for (unsigned j=0; j<LW_RB_LANES; ++j) {
        if (b[6+j]>LW_RB_CAPACITY) return false;
        for (unsigned i=0; i<b[6+j]; ++i) {
            const unsigned at=LW_RB_HEADER_BYTES+(LW_RB_CAPACITY*j+i)*LW_RB_RECORD_BYTES;
            if (!lw_rb_record_valid(lw_rb_read_record(b+at),j,seq)) return false;
        }
    }
    const uint32_t d=gen-s->generation;
    if (s->saved && (!d || d>=UINT32_C(0x80000000))) return true;
    s->saved=true; s->slot=(uint8_t)slot; s->generation=gen; s->sequence=seq;
    for (unsigned j=0; j<LW_RB_LANES; ++j) {
        s->lanes[j].n=b[6+j];
        for (unsigned i=0; i<s->lanes[j].n; ++i)
            s->lanes[j].v[i]=lw_rb_read_record(b+LW_RB_HEADER_BYTES+(LW_RB_CAPACITY*j+i)*LW_RB_RECORD_BYTES);
    }
    return true;
}
static inline void lw_resident_brain_init(lw_resident_brain_t *s)
{
    memset(s,0,sizeof(*s));
    s->cooldown_ms=1800u;
    const lw_platform_t *p=lw_platform_get();
    if (!p || !p->storage_read || !p->storage_write) return;
    bool found=false, future=false;
    for (unsigned i=0; i<2u; ++i) {
        /* Future compatible readers must retain this fixed slot size. Breaking
         * formats use distinct keys; legacy firmware will then write only its own pair. */
        uint8_t b[LW_RB_SAVE_BYTES+1]; size_t n=sizeof(b);
        if (!p->storage_read(lw_rb_key(i),b,&n)) continue;
        found=true;
        if (n>=5u && memcmp(b,"LWRB",4)==0 && b[4]>LW_RB_VERSION) future=true;
        else if (n==LW_RB_SAVE_BYTES) (void)lw_rb_decode(s,b,i);
    }
    s->writable=!future && (!found || s->saved);
}
static inline bool lw_resident_brain_flush(lw_resident_brain_t *s)
{
    if (!s->dirty) return true;
    const lw_platform_t *p=lw_platform_get();
    if (!s->writable || !p || !p->storage_write) return false;
    uint8_t b[LW_RB_SAVE_BYTES]={'L','W','R','B',LW_RB_VERSION};
    const uint32_t gen=s->generation+1u;
    const unsigned slot=s->saved ? 1u-s->slot : 0u;
    lw_rb_put32(b+12,gen); lw_rb_put32(b+16,s->sequence);
    for (unsigned j=0; j<LW_RB_LANES; ++j) {
        b[6+j]=s->lanes[j].n;
        for (unsigned i=0; i<s->lanes[j].n; ++i) {
            const lw_resident_brain_event_t e=s->lanes[j].v[i];
            uint8_t *r=b+LW_RB_HEADER_BYTES+(LW_RB_CAPACITY*j+i)*LW_RB_RECORD_BYTES;
            lw_rb_put32(r,e.day); lw_rb_put32(r+4,e.id); r[8]=e.kind; r[9]=e.actor; r[10]=e.scene; r[11]=e.flags;
        }
    }
    lw_rb_put32(b+LW_RB_PAYLOAD,lw_crc32(b,LW_RB_PAYLOAD));
    if (!p->storage_write(lw_rb_key(slot),b,sizeof(b))) return false;
    s->saved=true; s->dirty=false; s->slot=(uint8_t)slot; s->generation=gen;
    return true;
}

static inline void lw_rb_push(lw_resident_brain_lane_t *l, lw_resident_brain_event_t e)
{
    const unsigned keep=l->n<LW_RB_CAPACITY ? l->n : LW_RB_CAPACITY-1u;
    memmove(l->v+1,l->v,keep*sizeof(l->v[0]));
    l->v[0]=e; l->n=(uint8_t)(keep+1u);
}

static inline bool lw_resident_brain_observe(lw_resident_brain_t *s, unsigned actor,
                                             lw_resident_brain_kind_t kind, unsigned witness_mask)
{
    if (!s->visible || !s->day || actor>1u || kind<LW_BRAIN_BOOK_READ || kind>LW_BRAIN_GARDEN ||
        (witness_mask&~(unsigned)LW_RB_ROLE_MASK) || s->sequence==UINT32_MAX) return false;
    lw_resident_brain_lane_t *owner=&s->lanes[actor];
    for (unsigned i=0; i<owner->n; ++i) {
        const lw_resident_brain_event_t e=owner->v[i];
        if (e.day==s->day && e.kind==kind && e.actor==actor && e.scene==s->scene) return false;
    }
    const unsigned mask=witness_mask|(1u<<actor);
    const lw_resident_brain_event_t e={s->day,++s->sequence,(uint8_t)kind,
                                      (uint8_t)actor,s->scene,(uint8_t)mask};
    lw_rb_push(owner,e);
    if (mask==LW_RB_ROLE_MASK) {
        lw_rb_push(&s->lanes[actor^1u],e);
        lw_rb_push(&s->lanes[LW_RB_SHARED],e);
    }
    s->dirty=true;
    if (!s->retry_ms) {
        if (!lw_resident_brain_flush(s)) s->retry_ms=LW_RB_RETRY_MS;
    }
    return true;
}

static inline const lw_resident_brain_event_t *lw_rb_record_at(const lw_resident_brain_t *s,
                                                               unsigned lane, unsigned i)
{
    return i<s->lanes[lane].n ? &s->lanes[lane].v[i] : NULL;
}
static inline const lw_resident_brain_event_t *lw_resident_brain_memory(const lw_resident_brain_t *s,
                                                                      unsigned actor,unsigned i)
{
    return actor<2u ? lw_rb_record_at(s,actor,i) : NULL;
}
static inline const lw_resident_brain_event_t *lw_resident_brain_shared(const lw_resident_brain_t *s,unsigned i)
{
    return lw_rb_record_at(s,LW_RB_SHARED,i);
}
static inline const lw_resident_brain_event_t *lw_resident_brain_context(const lw_resident_brain_t *s,
                                                                        unsigned actor,unsigned i)
{
    return actor<2u ? lw_rb_record_at(s,LW_RB_TALK+actor,i) : NULL;
}

static inline unsigned lw_resident_brain_diary_count(const lw_resident_brain_t *s,unsigned actor)
{
    return actor<2u ? s->lanes[actor].n : 0u;
}
static inline const char *lw_resident_brain_diary(const lw_resident_brain_t *s, unsigned actor,
                                                  unsigned index,uint32_t *day)
{
    static const char *own[2][5] = {
        {"我在书架旁读了一会书。","书读了一会，最后放回了书架。","到窗边站了一小会。",
         "今天跟宠物待了一会。","今天去庭院里走了一小会。"},
        {"在书架旁读了一会，想下次再看。","今天借书架上的书看了一会，读了一会就放回去了。","去了窗边，安静地看了一会。",
         "今天陪宠物待了一会，想下次再陪它。","在庭院转了一会，很安静。"}
    };
    static const char *seen[5] = {"看见对方在书架旁读书。","看见对方把刚读的书放回了书架。",
        "看见对方到窗边站了一会。","看见对方在陪宠物。","看见对方在庭院散步。"};
    const lw_resident_brain_event_t *e=lw_resident_brain_memory(s,actor,index);
    if (!e) return NULL;
    if (day) *day=e->day;
    return e->actor==actor ? own[actor][e->kind-1u] : seen[e->kind-1u];
}

static inline bool lw_rb_pick(lw_resident_brain_t *s)
{
    const lw_resident_brain_event_t *best=NULL;
    bool recall=false;
    const int ordinal=lw_rb_ordinal(s->day);
    for (unsigned a=0; a<2u; ++a) {
        const lw_resident_brain_lane_t *l=&s->lanes[a];
        for (unsigned i=0; i<l->n; ++i) {
            const lw_resident_brain_event_t *e=&l->v[i];
            if (e->actor!=a || e->scene!=s->scene) continue;
            /* Keep unwitnessed observations private except this explicit,
             * harmless author-originated report of reading and returning a book. */
            if ((e->flags&LW_RB_ROLE_MASK)!=LW_RB_ROLE_MASK && e->kind!=LW_BRAIN_BOOK_RETURNED) continue;
            const int age=ordinal-lw_rb_ordinal(e->day);
            const bool r=age==1 && (e->flags&LW_RB_TOLD) && !(e->flags&LW_RB_RECALLED);
            if (!r && (age!=0 || (e->flags&LW_RB_TOLD))) continue;
            if (!best || (recall && !r) || (recall==r && e->id>best->id)) { best=e; recall=r; }
        }
    }
    if (!best) return false;
    s->model_reply[0]='\0';
    s->active=*best; s->recall=recall; s->phase=1u; s->remaining_ms=LW_RB_LINE_MS;
    return true;
}

static inline void lw_rb_complete(lw_resident_brain_t *s)
{
    lw_resident_brain_event_t sent=s->active;
    const unsigned mark=LW_RB_TOLD|(s->recall ? LW_RB_RECALLED : 0u);
    for (unsigned j=0; j<=LW_RB_SHARED; ++j)
        for (unsigned i=0; i<s->lanes[j].n; ++i)
            if (s->lanes[j].v[i].id==sent.id)
                s->lanes[j].v[i].flags=(uint8_t)(s->lanes[j].v[i].flags|mark);
    sent.day=s->day; sent.flags=(uint8_t)(sent.flags|mark);
    lw_rb_push(&s->lanes[LW_RB_TALK],sent);
    lw_rb_push(&s->lanes[LW_RB_TALK+1],sent);
    s->dirty=true;
    if (!s->retry_ms && !lw_resident_brain_flush(s)) s->retry_ms=LW_RB_RETRY_MS;
}

static inline void lw_resident_brain_tick(lw_resident_brain_t *s, uint32_t dt_ms, uint32_t day,
                                          unsigned scene, bool visible)
{
    if (!lw_rb_valid_day(day)) day=0u;
    if (scene>1u) visible=false;
    if (!visible || !day || day!=s->day || scene!=s->scene || !s->visible) {
        s->phase=0u; s->remaining_ms=0u;
        if (s->cooldown_ms<1800u) s->cooldown_ms=1800u;
    }
    s->visible=visible; s->day=day; s->scene=(uint8_t)scene;
    if (!visible || !day) return;
    /* Do not skip past visible lines following a frame hitch or sleep. */
    if (dt_ms>1000u) dt_ms=1000u;
    if (s->retry_ms) {
        s->retry_ms=s->retry_ms>dt_ms ? s->retry_ms-dt_ms : 0u;
        if (!s->retry_ms && !lw_resident_brain_flush(s)) s->retry_ms=LW_RB_RETRY_MS;
    }
    if (s->phase) {
        if (s->remaining_ms>dt_ms) { s->remaining_ms-=dt_ms; return; }
        if (s->phase==3u) {
            lw_rb_complete(s);
            s->phase=0u; s->remaining_ms=0u;s->cooldown_ms=LW_RB_COOLDOWN_MS;
        } else {
            ++s->phase;
            s->remaining_ms=s->phase==2u ? LW_RB_GAP_MS : LW_RB_LINE_MS;
        }
    } else {
        s->cooldown_ms=s->cooldown_ms>dt_ms ? s->cooldown_ms-dt_ms : 0u;
        if (!s->cooldown_ms && !lw_rb_pick(s)) s->cooldown_ms=1800u;
    }
}

static inline void lw_resident_brain_nudge(lw_resident_brain_t *s)
{
    if (s->visible && s->day && !s->phase) s->cooldown_ms=0u;
}

static inline const char *lw_resident_brain_line(const lw_resident_brain_t *s,unsigned *speaker)
{
    static const char *first[2][5] = {
        {"我在书架旁看了几页。","书我看过了，已经放回去了。","我刚去窗边站了一会。",
         "刚跟宠物待了会儿。","我在院子里走了走。"},
        {"我在书架旁读了点东西。","我从书架借了本书，刚放回去。","我刚过去窗边了。",
         "刚才我去陪宠物啦。","我刚刚绕庭院走了一小圈。"}
    };
    static const char *reply[2][5] = {
        {"哪天还想看，就再去书架看看。","好，想再看就去书架找。","想再看就过去吧。","它有空也会自己来。","慢慢走就好。"},
        {"下次也可以接着看呀。","那下次想翻书，就知道去哪找啦。","那边坐会儿也不错。","下次我也想陪它待一会。","改天我们一起逛逛吧。"}
    };
    static const char *remember[5] = {"我想起昨天在书架旁读过书。","昨天那本书，我记得已经放回去了。",
        "我还记得昨天去窗边站过一会。","说起来，昨天我陪过宠物。","昨天我还去院子里走过一圈。"};
    if (s->phase!=1u && s->phase!=3u) return NULL;
    const unsigned a=s->active.actor, k=s->active.kind-1u;
    if (speaker) *speaker=a^(s->phase==3u);
    if (s->phase==1u) return s->recall ? remember[k] : first[a][k];
    if (s->model_reply[0]) return s->model_reply;
    return s->recall ? (a ? "今天想继续的话也行呀。" : "那今天要不要再试一次？") : reply[a^1u][k];
}

static inline const lw_resident_brain_event_t *lw_resident_brain_offer_reply(const lw_resident_brain_t *s,
                                                                             unsigned *responder)
{
    if (!s->visible || !(s->phase==1u || s->phase==2u) || s->model_reply[0]) return NULL;
    if (responder) *responder=s->active.actor^1u;
    return &s->active;
}

static inline bool lw_rb_valid_reply(const char *text, size_t *size)
{
    /* Short display-safe plain text; reject invalid UTF-8, directional/control
       characters, tag delimiters, and unsupported supplementary glyphs. */
    size_t n=0;
    if (!text) return false;
    while (n<LW_RB_REPLY_BYTES && text[n]) ++n;
    if (!n || text[n] || text[0]==' ' || text[n-1u]==' ') return false;
    for (size_t i=0;i<n;) {
        const unsigned x=(uint8_t)text[i++];
        if (x<0x80u) {
            if (x<0x20u || x>0x7eu || x=='<' || x=='>' || x=='{' || x=='}') return false;
        } else {
            if (x<0xe0u || x>0xefu || i+2u>n) return false;
            const unsigned y=(uint8_t)text[i++],z=(uint8_t)text[i++];
            if ((y&0xc0u)!=0x80u || (z&0xc0u)!=0x80u) return false;
            const unsigned cp=((x&0x0fu)<<12)|((y&0x3fu)<<6)|(z&0x3fu);
            if (!((cp>=0x3400u && cp<=0x9fffu) || (cp>=0x3001u && cp<=0x3011u) ||
                  cp==0x2018u || cp==0x2019u || cp==0x201cu || cp==0x201du || cp==0x2026u ||
                  cp==0xff01u || cp==0xff08u || cp==0xff09u || cp==0xff0cu ||
                  cp==0xff1au || cp==0xff1bu || cp==0xff1fu)) return false;
        }
    }
    *size=n; return true;
}

static inline bool lw_resident_brain_model_line(lw_resident_brain_t *s, uint32_t event_id,
                                                 uint32_t current_day, unsigned responder,
                                                 const char *text)
{
    unsigned expected=2u; size_t n=0;
    const lw_resident_brain_event_t *e=lw_resident_brain_offer_reply(s,&expected);
    if (!e || e->id!=event_id || s->day!=current_day || responder!=expected ||
        !lw_rb_valid_reply(text,&n)) return false;
    memcpy(s->model_reply,text,n+1u);
    return true;
}
