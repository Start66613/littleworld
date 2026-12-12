/* Local utility policy and optional asynchronous proposal leases.
 * No schedule of activities and no writes of experience from a model.
 * SPDX-License-Identifier: MIT */
#include "lw_v6_life_internal.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

uint32_t lw_life_random(lw_life_person_t *p)
{
    uint32_t x = p->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return p->rng = x;
}

static uint32_t mix(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

bool lw_life_adjacent(unsigned from, unsigned to)
{
    if (from > LW_V6_SPACE_BEDROOM || to > LW_V6_SPACE_BEDROOM) return false;
    return (from==0 && (to==1 || to==2)) || (to==0 && (from==1 || from==2)) ||
           (from==2 && to==3) || (from==3 && to==2);
}

static bool wet(const lw_life_t *w)
{
    return w->state.sky == LW_LIFE_RAIN || w->state.sky == LW_LIFE_STORM ||
           w->state.sky == LW_LIFE_SNOW;
}

bool lw_life_passable(const lw_life_t *w, unsigned from, unsigned to)
{
    if (!lw_life_adjacent(from,to)) return false;
    if (to == LW_V6_SPACE_YARD) return w->caps.yard && !wet(w) &&
        !(w->caps.temperature_valid && (w->caps.temperature < 5 || w->caps.temperature > 36));
    if (to == LW_V6_SPACE_KITCHEN) return w->caps.kitchen;
    if (to == LW_V6_SPACE_BEDROOM) return w->caps.bedroom;
    return true;
}

static bool in_range(const lw_life_person_t *p, const lw_life_person_t *other)
{
    return p->room == other->room && abs(p->x-other->x) <= 335 && abs(p->y-other->y) <= 135;
}

static bool readable(const lw_life_t *w, unsigned a, unsigned row)
{
    return w->fetch && w->caps.read[a] && row < w->book_count && row < LW_LIFE_BOOKS &&
        w->catalog[row].id && w->blocked[a]!=w->catalog[row].id && !(w->bad_books[row/32] & (1u << (row%32))) &&
        w->state.world_s >= w->plan[a].retry_read_s &&
        !w->plan[a^1u].book_reserved &&
        !(w->plan[a^1u].intent.action == LW_V6_ADVICE_PET_CAT &&
          w->plan[a^1u].phase > LW_PHASE_OFFER);
}

bool lw_life_available(const lw_life_t *w, unsigned a, unsigned action, unsigned target)
{
    if (a>1) return false;
    const lw_life_person_t *p=&w->state.people[a], *b=&w->state.people[a^1u];
    const lw_life_plan_t *other=&w->plan[a^1u];
    const lw_v6_kitchen_t *k=&w->state.kitchen;
    unsigned room=p->room;
    const bool kitchen=room==LW_V6_SPACE_KITCHEN;
    switch (action) {
    case LW_V6_ADVICE_IDLE: return true;
    case LW_V6_ADVICE_MOVE: return lw_life_passable(w,room,target);
    case LW_V6_ADVICE_READ: return room==LW_V6_SPACE_LIVING && readable(w,a,target);
    case LW_V6_ADVICE_REST: return room!=LW_V6_SPACE_YARD || !wet(w);
    case LW_V6_ADVICE_STROLL: return room==LW_V6_SPACE_YARD && !wet(w);
    case LW_V6_ADVICE_OBSERVE_GARDEN: return room==LW_V6_SPACE_YARD && !wet(w);
    case LW_V6_ADVICE_LOOK_WINDOW: return room!=LW_V6_SPACE_YARD;
    case LW_V6_ADVICE_TALK:
    case LW_V6_ADVICE_SHARE_READING:
        return other->phase==LW_PHASE_DECIDE && in_range(p,b) &&
            (action != LW_V6_ADVICE_SHARE_READING || p->knowledge_count>0) &&
            b->energy>1300 && b->hunger<8500 && !other->suspended;
    case LW_V6_ADVICE_PET_CAT:
        return room==LW_V6_SPACE_LIVING && a==1 && w->caps.cat && !other->book_reserved;
    case LW_V6_ADVICE_THINK: return p->last_event && lw_life_event(&w->state,p->last_event);
    case LW_V6_ADVICE_CHECK_WARDROBE: return room==LW_V6_SPACE_BEDROOM;
    case LW_V6_ADVICE_COOK:
        return kitchen && (target==LW_V6_KITCHEN_PREPARE || target==LW_V6_KITCHEN_HEAT ||
            target==LW_V6_KITCHEN_SERVE) && !(other->phase>LW_PHASE_OFFER &&
            other->intent.action==action) && lw_v6_kitchen_can(k,w->state.world_s,a,
            (lw_v6_kitchen_command_t)target,LW_V6_KITCHEN_MILLET);
    case LW_V6_ADVICE_EAT:
        return kitchen && k->phase==LW_V6_KITCHEN_SERVED && k->bites[a]>0;
    case LW_V6_ADVICE_INSPECT_FRIDGE: return kitchen;
    case LW_V6_ADVICE_TIDY:
        return kitchen && lw_v6_kitchen_can(k,w->state.world_s,a,LW_V6_KITCHEN_CLEAR,LW_V6_KITCHEN_NO_RECIPE)
               && !(other->phase>LW_PHASE_OFFER && other->intent.action==action);
    case LW_V6_ADVICE_WAIT_AT_TABLE: return kitchen && k->phase!=LW_V6_KITCHEN_EMPTY;
    case LW_V6_ADVICE_WATCH_STOVE: return kitchen && k->phase==LW_V6_KITCHEN_HEATING;
    default: return false;  /* No sleep, dog stroke or unsupported gait on a wish. */
    }
}

static void offer(lw_life_t *w,unsigned a,unsigned action,unsigned target,int base,
                  unsigned reason,uint32_t cause)
{
    lw_life_plan_t *plan=&w->plan[a];
    const lw_life_person_t *p=&w->state.people[a];
    if (!lw_life_available(w,a,action,target) ||
        (plan->avoid_until>w->state.world_s && action==plan->blocked_action && target==plan->blocked_target))
        return;
    const unsigned n=plan->count;
    const uint32_t age=w->state.world_s-p->last_action_s[action];
    /* Fixed actor-local noise resolves near ties. Hard constraints cannot
     * be outvoted and the base is inspectable in the offer snapshot. */
    int score=base+(int)(mix(p->rng + 71u*action + 107u*target)%23u);
    if (base < 125 && action!=LW_V6_ADVICE_COOK) {
        if (p->last_action==action) score-=48;
        else if (p->previous_action==action) score-=18;
        if (p->practice[action] && age < 360) score-=19;
        else if (!p->practice[action]) score+=7;
    }
    if (action == LW_V6_ADVICE_MOVE && p->last_action == LW_V6_ADVICE_MOVE &&
        base < 120 && p->goal!=LW_LIFE_GOAL_EAT && p->goal!=LW_LIFE_GOAL_RECOVER)
        score-=23;
    const lw_life_option_t choice={(uint8_t)action,(uint8_t)target,(uint8_t)reason,
                                   (int16_t)score,cause};
    /* Keep the best legal choices in priority order for diagnostics. */
    unsigned i=n;
    if (i==LW_V6_PROVIDER_MAX_OPTIONS && score<=plan->choices[i-1].score) return;
    if (i<LW_V6_PROVIDER_MAX_OPTIONS) ++plan->count;
    else --i;
    while (i && plan->choices[i-1].score < score) {
        plan->choices[i]=plan->choices[i-1]; --i;
    }
    plan->choices[i]=choice;
}

static void books(lw_life_t *w,unsigned a)
{
    lw_life_person_t *p=&w->state.people[a];
    if (!w->caps.read[a]) return;
    int first=-1, second=-1, best=-999, alt=-999;
    const lw_life_knowledge_t *last=lw_life_recall(p,0);
    for (unsigned row=0;row<w->book_count;++row) {
        if (!readable(w,a,row)) continue;
        const lw_v6_library_entry_t *b=&w->catalog[row];
        const lw_life_bookmark_t *mark=&p->progress[row];
        const bool resume=mark->book==b->id && mark->revision==b->revision && mark->next_page;
        int score=p->interest[b->topic] + (int)(mix(p->rng^b->id)%23);
        if (resume && last && last->book==b->id && mark->next_page%4) score+=24;
        if (resume && mark->next_page>=4) score-=15;
        if (score>best) { second=first; alt=best; first=(int)row; best=score; }
        else if (score>alt) {second=(int)row; alt=score;}
    }
    for (unsigned i=0;i<2;++i) {
        int row=i?second:first;
        if (row<0) continue;
        const lw_v6_library_entry_t *b=&w->catalog[row];
        const bool continuation=last && last->book==b->id && last->edition==b->revision;
        int value=29 + (int)p->interest[b->topic]/2 + (a ? 8 : 0) + (wet(w)?8:0);
        if (continuation) value+=9;
        if (p->goal==LW_LIFE_GOAL_READ) value+=15;
        if (i) value-=10;
        offer(w,a,LW_V6_ADVICE_READ,(unsigned)row,value,
              continuation?LW_V6_ADVICE_REASON_CONTINUE:LW_V6_ADVICE_REASON_INTEREST,
              continuation?last->id:0);
    }
}

void lw_life_options(lw_life_t *w,unsigned a)
{
    lw_life_person_t *p=&w->state.people[a];
    const lw_life_person_t *other=&w->state.people[a^1u];
    const lw_life_knowledge_t *leaf=lw_life_recall(p,LW_LIFE_CUE_PLANT);
    const lw_life_knowledge_t *last=lw_life_recall(p,0);
    const lw_life_knowledge_t *sky=lw_life_recall(p,LW_LIFE_CUE_SKY);
    const lw_v6_kitchen_t *k=&w->state.kitchen;
    const unsigned room=p->room, elapsed=w->state.world_s;
    const bool meal_ready=k->phase==LW_V6_KITCHEN_SERVED && k->bites[a];
    const bool peckish=p->hunger>5150;
    const bool company=k->phase!=LW_V6_KITCHEN_EMPTY && other->room==LW_V6_SPACE_KITCHEN;
    const bool cold=w->caps.temperature_valid && (w->caps.temperature<11 || w->caps.temperature>32);
    const unsigned need=LW_V6_ADVICE_REASON_NEED, weather=LW_V6_ADVICE_REASON_WEATHER;
    const unsigned interest=LW_V6_ADVICE_REASON_INTEREST, quiet=LW_V6_ADVICE_REASON_QUIET;
    const unsigned shared=LW_V6_ADVICE_REASON_COMPANY, novelty=LW_V6_ADVICE_REASON_NOVELTY;
    const unsigned follow=LW_V6_ADVICE_REASON_CONTINUE;
    const bool tired=p->energy<3300 || p->comfort<3100;
    if (p->energy<1600 || p->comfort<1000) p->goal=LW_LIFE_GOAL_RECOVER;
    else if (w->caps.kitchen && (peckish || (meal_ready && p->hunger>1900) ||
             (company && p->hunger>2800 && k->phase!=LW_V6_KITCHEN_SERVED)))
        p->goal=LW_LIFE_GOAL_EAT;
    else if (tired) p->goal=LW_LIFE_GOAL_RECOVER;
    else if (elapsed > p->last_action_s[LW_V6_ADVICE_TALK]+2700u &&
             elapsed > p->last_action_s[LW_V6_ADVICE_SHARE_READING]+2700u && p->affinity>4200)
        p->goal=LW_LIFE_GOAL_TOGETHER;
    else if (p->last_action==LW_V6_ADVICE_READ && leaf) p->goal=LW_LIFE_GOAL_EXPLORE;
    else if (a ? elapsed>=p->last_action_s[LW_V6_ADVICE_READ]+900u :
        elapsed>=p->last_action_s[LW_V6_ADVICE_READ]+2100u) p->goal=LW_LIFE_GOAL_READ;
    else if (p->total) p->goal=LW_LIFE_GOAL_EXPLORE;
    w->plan[a].count=0;
    const bool eat=p->goal==LW_LIFE_GOAL_EAT;
    const bool recover=p->goal==LW_LIFE_GOAL_RECOVER;
    const bool together=p->goal==LW_LIFE_GOAL_TOGETHER;
    const bool explore=p->goal==LW_LIFE_GOAL_EXPLORE;
    const bool read=p->goal==LW_LIFE_GOAL_READ;
    offer(w,a,LW_V6_ADVICE_IDLE,room,22+(int)(10000-p->mood)/350,quiet,0);
    offer(w,a,LW_V6_ADVICE_REST,room,recover && (room==3 || room==0) ? 166 :
          (room==2?7:23)+(10000-p->energy)/185+(10000-p->comfort)/270+
          (w->state.daylight<65?12:0),tired?need:quiet,0);
    offer(w,a,LW_V6_ADVICE_TALK,room,together?113:37+(int)p->affinity/450,shared,p->last_shared);
    if (last) offer(w,a,LW_V6_ADVICE_SHARE_READING,room,(together?108:51)+
          (last->id>p->last_shared?19:-25),shared,last->id);
    offer(w,a,LW_V6_ADVICE_THINK,room,25+(p->mood<4500?20:0),quiet,p->last_event);
    offer(w,a,LW_V6_ADVICE_LOOK_WINDOW,room,36+(a?0:8)+(wet(w)?14:0)+(sky?11:0),
          sky?follow:weather,sky?sky->id:0);
    if (room==0) {
        books(w,a);
        const lw_life_knowledge_t *cat=lw_life_recall(p,LW_LIFE_CUE_PET);
        offer(w,a,LW_V6_ADVICE_PET_CAT,0,29+p->cat_affinity/215+(cat?13:0),
              cat?follow:interest,cat?cat->id:0);
    } else if (room==1) {
        offer(w,a,LW_V6_ADVICE_STROLL,1,48+p->energy/450,interest,0);
        offer(w,a,LW_V6_ADVICE_OBSERVE_GARDEN,1,22+p->interest[LW_V6_TOPIC_NATURE_TECH]/2+
              (leaf?26:0),leaf?follow:interest,leaf?leaf->id:0);
    } else if (room==2) {
        int cook=eat?158:other->hunger>5900?112:25;
        if (k->phase==LW_V6_KITCHEN_EMPTY && (peckish || other->hunger>5200 || p->hunger>4000))
            offer(w,a,LW_V6_ADVICE_COOK,LW_V6_KITCHEN_PREPARE,cook,need,0);
        offer(w,a,LW_V6_ADVICE_COOK,LW_V6_KITCHEN_HEAT,163,follow,p->last_event);
        offer(w,a,LW_V6_ADVICE_COOK,LW_V6_KITCHEN_SERVE,163,follow,p->last_event);
        offer(w,a,LW_V6_ADVICE_EAT,2,177,need,0);
        offer(w,a,LW_V6_ADVICE_TIDY,2,148,follow,p->last_event);
        offer(w,a,LW_V6_ADVICE_INSPECT_FRIDGE,2,44+(a?0:9),interest,0);
        if (k->phase==LW_V6_KITCHEN_HEATING || k->phase==LW_V6_KITCHEN_PREPARED)
            offer(w,a,LW_V6_ADVICE_WAIT_AT_TABLE,2,eat?100:53,company?shared:need,0);
        offer(w,a,LW_V6_ADVICE_WATCH_STOVE,2,k->cook==a?125:52,follow,p->last_event);
    } else {
        offer(w,a,LW_V6_ADVICE_CHECK_WARDROBE,3,(cold||wet(w))?70:47,weather,0);
    }
    for (unsigned to=0;to<4;++to) {
        if (!lw_life_passable(w,room,to)) continue;
        int score=37;
        unsigned reason=novelty;
        uint32_t cause=0;
        if (to==1) {
            score=16+p->interest[LW_V6_TOPIC_NATURE_TECH]/2+(explore?12:0)+(a?0:10)-
                  (cold?27:0)-(w->state.daylight<55?17:0);
            if (leaf && elapsed>p->last_action_s[LW_V6_ADVICE_OBSERVE_GARDEN]+420u) {
                score+=25; reason=follow; cause=leaf->id;
            } else reason=weather;
        } else if (to==3) {
            score=46+(w->state.daylight<50?22:0);
        } else if (to==2) {
            score=32+p->hunger/230;
        } else if (to==0) score=44+(read?32:0);
        if (together && (to==other->room || (room==3 && to==2) || (room==1 && to==0) ||
            (room==0 && other->room==3 && to==2))) {score=103;reason=shared;}
        if (recover && ((room==2 && to==3) || (room==1 && to==0) || (room==2 && !w->caps.bedroom))) {
            score=149; reason=need;
        }
        if (eat && (to==2 || (room==1 && to==0))) {score=153;reason=need;}
        if (room==1 && wet(w)) {score=230;reason=weather;}
        if (read && ((room==3 && to==2) || (room==2 && to==0) || (room==1 && to==0))) {
            if (score<115) {score=115;reason=interest;}
        }
        offer(w,a,LW_V6_ADVICE_MOVE,to,score,reason,cause);
    }
}

static void request_context(lw_life_t *w, unsigned a)
{
    lw_life_plan_t *t=&w->plan[a];
    const lw_life_person_t *p=&w->state.people[a];
    lw_v6_provider_request_t *q=&t->request;
    memset(q,0,sizeof(*q));
    if (!++w->next_lease) ++w->next_lease;
    q->id=w->next_lease; q->generation=t->lease; q->actor=(uint8_t)a;
    q->day=w->state.day; q->hour=(uint8_t)(w->state.minute/60);
    q->room=p->room; q->weather=w->state.sky;
    q->energy=(uint8_t)(p->energy/100); q->hunger=(uint8_t)(p->hunger/100);
    q->comfort=(uint8_t)(p->comfort/100); q->mood=(uint8_t)(p->mood/100);
    q->affinity=(uint8_t)(p->affinity/100);
    q->plant=p->interest[LW_V6_TOPIC_NATURE_TECH]; q->literary=p->interest[LW_V6_TOPIC_STORIES];
    q->count=t->count;
    for (unsigned i=0;i<t->count;++i)
        q->choices[i]=(lw_v6_provider_choice_t){t->choices[i].action,t->choices[i].target};
    for (unsigned i=0;i<LW_LIFE_HOT && i<w->state.sequence &&
             q->memory_count<LW_V6_PROVIDER_MAX_MEMORIES; ++i) {
        const lw_life_event_t *e=lw_life_event(&w->state,w->state.sequence-i);
        if (!e || !(e->witnesses & (1u<<a)) || e->world_s>w->state.world_s) continue;
        unsigned age=(w->state.world_s-e->world_s)/3600;
        if (age<=168) q->memories[q->memory_count++]=(lw_v6_provider_memory_t){e->action,e->room,(uint8_t)age};
    }
    const lw_life_knowledge_t *k=lw_life_recall(p,0);
    if (k && *k->slug && k->source<LW_V6_SOURCE_NEWS) {
        q->reading.event=k->id; q->reading.revision=k->edition;
        q->reading.page=k->page; q->reading.page_crc32=k->page_crc;
        memcpy(q->reading.slug,k->slug,sizeof(k->slug));
    }
}

static void local_pick(lw_life_t *w,unsigned a)
{
    lw_life_plan_t *t=&w->plan[a];
    for (unsigned i=0;i<t->count;++i) {
        if (lw_life_start_option(w,a,t->choices[i],LW_V6_PROVIDER_OFFLINE)) return;
    }
    ++t->rejected;
    lw_life_phase(w,a,LW_PHASE_DECIDE,3000);
}

void lw_life_decide(lw_life_t *w,unsigned a,uint32_t now)
{
    lw_life_plan_t *t=&w->plan[a];
    lw_life_person_t *p=&w->state.people[a];
    if (t->phase==LW_PHASE_OFFER) {
        if (now-t->offer_at < LW_V6_PROVIDER_LEASE_MS) return;
        ++t->timeout; ++t->lease;
        t->offered=false;
        snprintf(t->status,sizeof(t->status),"模型建议超时，重新观察");
        lw_life_options(w,a);
        local_pick(w,a);
        return;
    }
    lw_life_random(p);
    ++t->lease;
    t->last_decision_s=w->state.world_s;
    lw_life_options(w,a);
    /* Re-evaluate real constraints locally, including before an online
     * proposal. Needs that cannot safely wait do not consume a model call. */
    if (w->caps.model && lw_v6_provider_enabled() && t->count>1 &&
        t->choices[0].score<150 && w->state.world_s>=t->next_online_s &&
        w->state.day && !w->day_invalid) {
        request_context(w,a);
        t->next_online_s=w->state.world_s+300u;
        if (lw_v6_provider_submit(&t->request)) {
            t->offer_at=now; t->offered=true;
            lw_life_phase(w,a,LW_PHASE_OFFER,LW_V6_PROVIDER_LEASE_MS);
            return;
        }
    }
    local_pick(w,a);
}

void lw_life_poll(lw_life_t *w,uint32_t now)
{
    lw_v6_provider_reply_t r;
    while (w->caps.model && lw_v6_provider_poll(&r)) {
        if (r.actor>1) {++w->provider_late;continue;}
        lw_life_plan_t *t=&w->plan[r.actor];
        lw_life_person_t *p=&w->state.people[r.actor];
        const lw_v6_provider_request_t *q=&t->request;
        if (!t->offered || t->phase!=LW_PHASE_OFFER || t->lease!=q->generation ||
            q->id!=r.id || now-t->offer_at>=LW_V6_PROVIDER_LEASE_MS) {
            ++w->provider_late;continue;
        }
        t->offered=false;
        if (q->room==p->room && q->weather==w->state.sky && q->day==w->state.day &&
            r.slot<t->count && lw_v6_provider_reply_matches(&r,q) &&
            (r.status==LW_V6_PROVIDER_MODEL_LOCAL || r.status==LW_V6_PROVIDER_MODEL_DEEPSEEK)) {
            lw_life_option_t option=t->choices[r.slot];
            if (r.reason && r.reason<LW_V6_ADVICE_REASON_COUNT) option.reason=r.reason;
            if (lw_life_start_option(w,r.actor,option,r.status)) {
                ++w->provider_accepted;
                const lw_life_knowledge_t *k=lw_life_recall(p,0);
                /* Only keep a labelled interpretation with an exact local
                 * quote. It is not a fact, action, diary or instruction. */
                if (k && k->id==r.evidence && r.quote[0] && r.reflection[0] &&
                    q->reading.event==k->id && strstr(k->excerpt,r.quote) &&
                    p->interpretation_event!=k->id) {
                    lw_life_utf8(p->interpretation,sizeof(p->interpretation),r.reflection,sizeof(r.reflection));
                    p->interpretation_event=k->id;
                    ++w->state.change_serial;
                }
                continue;
            }
        }
        ++t->rejected;
        lw_life_options(w,r.actor);
        local_pick(w,r.actor);
    }
}

bool lw_life_suggest(lw_life_t *w, unsigned a, unsigned action, unsigned target)
{
    if (!w || a>1 || w->paused || w->plan[a].phase>LW_PHASE_OFFER) return false;
    lw_life_plan_t *t=&w->plan[a];
    lw_life_options(w,a);
    for (unsigned i=0;i<t->count;++i) {
        const lw_life_option_t choice=t->choices[i];
        if (choice.action!=action || (target!=UINT8_MAX && choice.target!=target)) continue;
        if (!lw_life_start_option(w,a,choice,LW_V6_PROVIDER_OFFLINE)) continue;
        ++t->lease; t->offered=false;
        return true;
    }
    return false;
}
