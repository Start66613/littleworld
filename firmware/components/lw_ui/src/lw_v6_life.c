/* The native world is the sole owner of position, activity, books and meals.
 * Camera changes never call init, advance a pending action or rewrite weather.
 * SPDX-License-Identifier: MIT */
#include "lw_v6_life_internal.h"
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef lw_v6_room_point_t point_t;
typedef lw_v6_room_route_t route_t;
#define POINT(px,py) ((point_t){(int16_t)(px),(int16_t)(py)})

const char *lw_life_phase_name(unsigned phase)
{
    static const char *const names[] = {
        "观察","等候建议","起身","行走","走到椅边","离开餐椅","坐下","停留",
        "取正文","取书","阅读","放回书架","出门","进门","交谈","倾听","进餐"
    };
    return phase < LW_PHASE_COUNT ? names[phase] : "?";
}

static point_t feet(const lw_life_person_t *p) {return POINT(p->x,p->y);}
static bool same(point_t p,point_t q) {return p.x==q.x && p.y==q.y;}
static point_t sofa(unsigned a) { return POINT(a?575:455,367); }
static point_t bench(unsigned a) { return POINT(a?602:476,406); }
static point_t chair(unsigned a)
{
    point_t q={0};
    (void)lw_v6_rooms_chair_point(a,&q);
    return q;
}
static bool blocked(point_t a, point_t b)
{
    return abs(a.x-b.x)<86 && abs(a.y-b.y)<41;
}

static unsigned clip_ms(const lw_life_t *w,unsigned a,unsigned kind)
{
    const lw_cel_clip_t *c=&w->bank->clips[a][kind];
    return c->count*c->ms;
}
static void invalidate(lw_life_t *w,lw_life_plan_t *t)
{
    if (!++w->frame_token) ++w->frame_token;
    t->token=w->frame_token;
    t->ack=0;
}
void lw_life_phase(lw_life_t *w,unsigned a,unsigned phase,unsigned ms)
{
    lw_life_plan_t *t=&w->plan[a];
    t->phase=(uint8_t)phase; t->phase_ms=0; t->duration_ms=ms;
    t->blocked_ms=0;
    invalidate(w,t);
}

bool lw_life_present(lw_life_t *w, unsigned a, uint32_t token, unsigned flags)
{
    if (!w || a>1 || !token || w->paused) return false;
    lw_life_plan_t *t=&w->plan[a];
    if (t->token!=token || t->ack==token) return false;
    if ((flags!=LW_RECEIPT_DRAWN && flags!=LW_RECEIPT_BACKGROUND && flags!=LW_RECEIPT_EXPERIMENT) ||
        (flags==LW_RECEIPT_EXPERIMENT && !w->caps.experiment) ||
        (flags==LW_RECEIPT_DRAWN && w->state.people[a].room!=w->caps.camera) ||
        (flags==LW_RECEIPT_BACKGROUND && w->state.people[a].room==w->caps.camera)) return false;
    t->ack=token;
    t->ack_flags=(uint8_t)(flags | (w->caps.experiment?LW_RECEIPT_EXPERIMENT:0));
    return true;
}

static point_t threshold(unsigned room, unsigned other,unsigned a)
{
    point_t q={0};
    if (room==LW_V6_SPACE_LIVING) return other==LW_V6_SPACE_KITCHEN?
        POINT(827,a?457:420):POINT(151,a?489:444);
    if (room==LW_V6_SPACE_YARD) return POINT(165,a?486:435);
    (void)lw_v6_rooms_target((lw_v6_space_t)room,
        room==LW_V6_SPACE_KITCHEN && other==LW_V6_SPACE_BEDROOM?
        LW_V6_ROOM_RIGHT_DOOR:LW_V6_ROOM_LEFT_DOOR,a,&q);
    return q;
}

bool lw_life_catalog(lw_life_t *w, const lw_v6_library_t *lib)
{
    if (!w || !lib) return false;
    uint32_t count=lw_v6_library_count(lib,LW_V6_SHELF_PUBLIC);
    w->book_count=0;
    memset(w->bad_books,0,sizeof(w->bad_books));
    if (!count || count>LW_LIFE_BOOKS) return false;
    for (uint32_t i=0;i<count;++i) {
        lw_v6_library_entry_t *e=&w->catalog[i];
        if (lw_v6_library_entry(lib,LW_V6_SHELF_PUBLIC,i,e)!=LW_V6_LIB_OK ||
            e->topic>=LW_V6_TOPIC_COUNT || !e->id || !e->revision || e->source>=LW_V6_SOURCE_LOCAL)
            return false;
    }
    w->book_count=count;
    return true;
}

int lw_life_fetch_sync(void *lib,unsigned actor,const lw_v6_library_entry_t *book,
                       uint32_t page,lw_v6_library_page_t *out)
{
    (void)actor;
    lw_v6_library_status_t r=lw_v6_library_read(lib,book,page,out);
    return r==LW_V6_LIB_OK?1:r==LW_V6_LIB_OUT_OF_RANGE?-2:-1;
}

void lw_life_resume(lw_life_t *w,const lw_cel_bank_t *bank,lw_life_caps_t caps,
                    lw_life_fetch_t fetch,void *context)
{
    w->bank=bank; w->caps=caps; w->fetch=fetch; w->fetch_context=context;
    w->next_lease=w->state.sequence+1u;
    w->paused=false;
    memset(w->plan,0,sizeof(w->plan));
    for (unsigned a=0;a<2;++a) {
        lw_life_plan_t *t=&w->plan[a];
        lw_life_person_t *p=&w->state.people[a];
        t->actor=(uint8_t)a; t->heading=LW_CEL_IDLE;
        t->last_completion_s=w->state.world_s;
        t->lease=1;
        /* A checkpoint can land in a projected chair lane. Rejoin the
         * nearest ordinary floor through that actor's own approach. */
        if (p->room==LW_V6_SPACE_KITCHEN && !p->seat &&
            !lw_v6_rooms_walkable(LW_V6_SPACE_KITCHEN,feet(p))) {
            lw_v6_rooms_chair_path(a,false,&t->route);
            t->segment_start=feet(p);
            t->canceled=true;
            lw_life_phase(w,a,LW_PHASE_CHAIR_OUT,0);
        } else {
            lw_life_phase(w,a,LW_PHASE_DECIDE,1000u+(p->rng%3800u));
        }
        lw_life_options(w,a);
    }
}

static bool floor_ok(unsigned room,point_t q)
{
    if (room>=2) return lw_v6_rooms_walkable((lw_v6_space_t)room,q);
    if (room==1) return q.x>=145 && q.x<=870 && q.y>=405 && q.y<=541;
    if (q.y<389 || q.y>535 || q.x<120 || q.x>853) return false;
    if (q.x<=283 && q.y<426) return false;
    if (q.x>=786 && q.y<404) return false;
    return true;
}
static bool segment_ok(unsigned room,point_t from,point_t to)
{
    if (room>=2) return lw_v6_rooms_segment((lw_v6_space_t)room,from,to);
    if (!floor_ok(room,from) || !floor_ok(room,to)) return false;
    for (int i=1;i<16;++i)
        if (!floor_ok(room,POINT(from.x+(to.x-from.x)*i/16,from.y+(to.y-from.y)*i/16))) return false;
    return true;
}

static void add_point(route_t *route,point_t q)
{
    if (route->length<LW_V6_ROOM_ROUTE_MAX &&
        (!route->length || !same(route->point[route->length-1],q)))
        route->point[route->length++]=q;
}

static bool plan_route(const lw_life_person_t *p,point_t q,route_t *route)
{
    point_t start=feet(p);
    route->length=0;
    if (same(start,q)) return true;
    if (p->room>=LW_V6_SPACE_KITCHEN)
        return lw_v6_rooms_route((lw_v6_space_t)p->room,start,q,route);
    if (!floor_ok(p->room,start) || !floor_ok(p->room,q)) return false;
    if (abs(start.x-q.x)>50) {
        int lane=p->room==LW_V6_SPACE_LIVING?(p->actor?489:443):(p->actor?498:445);
        point_t bend=POINT(start.x,lane), end=POINT(q.x,lane);
        if (!same(start,bend)) add_point(route,bend);
        add_point(route,end);
    }
    add_point(route,q);
    for (unsigned i=0;i<route->length;++i)
        if (!segment_ok(p->room,i?route->point[i-1]:start,route->point[i])) return false;
    return true;
}

static bool target_for(const lw_life_t *w,unsigned a,lw_life_option_t option,point_t *q)
{
    const lw_life_person_t *p=&w->state.people[a];
    lw_v6_room_target_t kind=LW_V6_ROOM_WAIT;
    switch (option.action) {
    case LW_V6_ADVICE_MOVE: *q=threshold(p->room,option.target,a); return true;
    case LW_V6_ADVICE_READ: *q=POINT(836,418); return true;
    case LW_V6_ADVICE_PET_CAT: *q=POINT(791,442); return true;
    case LW_V6_ADVICE_REST:
        if (p->room==0) { *q=sofa(a); q->y=397; return true; }
        if (p->room==1) { *q=bench(a); q->y=426; return true; }
        kind=p->room==2?LW_V6_ROOM_WAIT:LW_V6_ROOM_BED_SIDE;break;
    case LW_V6_ADVICE_STROLL:
        *q=POINT(p->x>515 ? (a?315:222) : (a?809:683),a?498:445);return true;
    case LW_V6_ADVICE_OBSERVE_GARDEN: *q=POINT(a?807:294,a?459:434);return true;
    case LW_V6_ADVICE_LOOK_WINDOW:
        if (p->room==0) {*q=POINT(a?258:156,a?474:435);return true;}
        kind=LW_V6_ROOM_WINDOW;break;
    case LW_V6_ADVICE_CHECK_WARDROBE: kind=LW_V6_ROOM_WARDROBE;break;
    case LW_V6_ADVICE_COOK:
        kind=option.target==LW_V6_KITCHEN_PREPARE?LW_V6_ROOM_FRIDGE:
             option.target==LW_V6_KITCHEN_HEAT?LW_V6_ROOM_STOVE:LW_V6_ROOM_TABLE;break;
    case LW_V6_ADVICE_TIDY: kind=LW_V6_ROOM_SINK;break;
    case LW_V6_ADVICE_INSPECT_FRIDGE: kind=LW_V6_ROOM_FRIDGE;break;
    case LW_V6_ADVICE_EAT: kind=LW_V6_ROOM_CHAIR_ENTRY;break;
    case LW_V6_ADVICE_WATCH_STOVE: kind=LW_V6_ROOM_STOVE;break;
    case LW_V6_ADVICE_WAIT_AT_TABLE: kind=LW_V6_ROOM_WAIT;break;
    default: *q=feet(p);return true;
    }
    return lw_v6_rooms_target((lw_v6_space_t)p->room,kind,a,q);
}

static void wait_again(lw_life_t *w,unsigned a,unsigned delay)
{
    lw_life_plan_t *t=&w->plan[a];
    t->book_reserved=false; t->read_stage=0; t->offered=false; t->route.length=0;
    t->role_partner=LW_LIFE_NO_ACTOR;
    t->intent=(lw_life_option_t){.action=LW_V6_ADVICE_IDLE};
    t->heading=LW_CEL_IDLE; t->speech[0]=0; t->canceled=false;
    t->page.length=0; t->page.text[0]=0;
    ++t->lease;
    lw_life_phase(w,a,LW_PHASE_DECIDE,delay);
}

static void cancel(lw_life_t *w,unsigned a,const char *why)
{
    lw_life_plan_t *t=&w->plan[a];
    if (t->phase==LW_PHASE_SPEAK || t->phase==LW_PHASE_LISTEN)
        wait_again(w,a^1u,2900);
    ++w->interrupts; ++t->dropped;
    snprintf(t->status,sizeof(t->status),"%s",why);
    wait_again(w,a,2450+lw_life_random(&w->state.people[a])%3150u);
}

void lw_life_interrupt(lw_life_t *w,unsigned a,const char *why)
{
    if (!w || a>1) return;
    lw_life_plan_t *t=&w->plan[a];
    if (!why) why="计划取消";
    if (t->phase==LW_PHASE_TAKE || t->phase==LW_PHASE_PUT || t->phase==LW_PHASE_READ) {
        /* If already holding a book, return it but issue no read receipt. */
        t->canceled=true;
        if (t->phase==LW_PHASE_READ) lw_life_phase(w,a,LW_PHASE_PUT,clip_ms(w,a,LW_CEL_PUT));
        return;
    }
    if (t->phase==LW_PHASE_CHAIR_IN || t->phase==LW_PHASE_CHAIR_OUT ||
        t->phase==LW_PHASE_RISE || t->phase==LW_PHASE_SIT || t->phase==LW_PHASE_ENTER) {
        t->canceled=true;
        return;
    }
    cancel(w,a,why);
}

void lw_life_observe(lw_life_t *w,uint32_t day,unsigned minute,unsigned sky,
                     uint8_t daylight,uint8_t dusk)
{
    if (!w || sky>LW_LIFE_OVERCAST || minute>=1440) return;
    const bool invalid=!lw_life_valid_day(day) || day<w->state.day;
    if (!w->day_invalid && invalid) ++w->day_faults;
    w->day_invalid=invalid;
    if (invalid) w->state.shared_flags|=LW_LIFE_UNTRUSTED_DAY;
    else w->state.shared_flags&=(uint8_t)~LW_LIFE_UNTRUSTED_DAY;
    if (!invalid && day>w->state.day) lw_life_new_day(&w->state,day);
    bool changed=w->state.sky!=sky;
    w->state.minute=(uint16_t)minute;
    w->state.sky=(uint8_t)sky;
    w->state.daylight=daylight;
    w->state.dusk=dusk;
    if (changed) for (unsigned a=0;a<2;++a) {
        lw_life_plan_t *t=&w->plan[a];
        if (t->phase==LW_PHASE_OFFER) {
            ++t->invalidated; wait_again(w,a,500);
        } else if (t->phase>LW_PHASE_OFFER &&
            ((t->intent.action==LW_V6_ADVICE_MOVE && t->intent.target==1 &&
              w->state.people[a].room==0 && !lw_life_passable(w,0,1)) ||
             (w->state.people[a].room==1 && t->intent.action!=LW_V6_ADVICE_MOVE &&
              !lw_life_passable(w,0,1)))) {
            lw_life_interrupt(w,a,"降水改变了出门的计划");
        }
    }
}

static bool walking(unsigned phase)
{
    return phase==LW_PHASE_WALK || phase==LW_PHASE_CHAIR_IN || phase==LW_PHASE_CHAIR_OUT;
}

static unsigned direction(unsigned a,int dx,int dy)
{
    if (a && abs(dx)*2>abs(dy) && abs(dy)*2>abs(dx))
        return dy<0?(dx<0?LW_CEL_UP_LEFT:LW_CEL_UP_RIGHT):
                    (dx<0?LW_CEL_DOWN_LEFT:LW_CEL_DOWN_RIGHT);
    if (abs(dx)>abs(dy)) return dx<0?LW_CEL_LEFT:LW_CEL_RIGHT;
    return dy<0?LW_CEL_UP:LW_CEL_DOWN;
}

static void begin_walk(lw_life_t *w,unsigned a,unsigned phase)
{
    lw_life_plan_t *t=&w->plan[a];
    point_t start=feet(&w->state.people[a]);
    t->segment_start=start;
    t->route_index=0;
    t->segment_q8=0;
    t->walk_ms=0;
    t->heading=LW_CEL_IDLE;
    if (t->route.length) {
        point_t q=t->route.point[0];
        t->heading=(uint8_t)direction(a,q.x-start.x,q.y-start.y);
    }
    lw_life_phase(w,a,phase,0);
}

static void arrive(lw_life_t *w,unsigned a)
{
    lw_life_person_t *p=&w->state.people[a];
    lw_life_plan_t *t=&w->plan[a];
    t->heading=LW_CEL_IDLE;
    if (t->canceled) { cancel(w,a,"在安全落脚点停下"); return; }
    unsigned linger=30000+lw_life_random(p)%88000u;
    switch (t->intent.action) {
    case LW_V6_ADVICE_MOVE:
        if (!lw_life_passable(w,p->room,t->intent.target)) {
            cancel(w,a,"目的地暂时不可达"); return;
        }
        lw_life_phase(w,a,LW_PHASE_EXIT,480);return;
    case LW_V6_ADVICE_REST:
        if (!p->seat && p->room<=1) {
            lw_life_phase(w,a,LW_PHASE_SIT,clip_ms(w,a,LW_CEL_RISE));return;
        }
        linger=180000+lw_life_random(p)%300000u;
        break;
    case LW_V6_ADVICE_READ:
        lw_life_phase(w,a,LW_PHASE_WAIT_PAGE,8000);return;
    case LW_V6_ADVICE_PET_CAT:
        if (!w->caps.cat) {cancel(w,a,"小猫已经离开");return;}
        linger=clip_ms(w,a,LW_CEL_CAT);
        break;
    case LW_V6_ADVICE_EAT:
        if (!lw_life_available(w,a,LW_V6_ADVICE_EAT,2)) {
            cancel(w,a,"餐桌已经收起");return;
        }
        if (p->seat==LW_LIFE_CHAIR) {
            lw_life_phase(w,a,LW_PHASE_BITE,5300); return;
        }
        if (!lw_v6_rooms_chair_path(a,true,&t->route)) {cancel(w,a,"找不到餐椅");return;}
        begin_walk(w,a,LW_PHASE_CHAIR_IN);return;
    case LW_V6_ADVICE_COOK:
        linger=t->intent.target==LW_V6_KITCHEN_PREPARE?12400:6100;break;
    case LW_V6_ADVICE_TIDY: linger=8600;break;
    case LW_V6_ADVICE_WATCH_STOVE: {
        uint32_t until=w->state.kitchen.heat_until;
        if (w->state.kitchen.phase!=LW_V6_KITCHEN_HEATING || until<=w->state.world_s) {
            cancel(w,a,"已经煮好了");return;
        }
        linger=(until-w->state.world_s)*1000u;
        break;
    }
    case LW_V6_ADVICE_WAIT_AT_TABLE: linger=34400;break;
    case LW_V6_ADVICE_STROLL: linger=13500;break;
    case LW_V6_ADVICE_CHECK_WARDROBE:
    case LW_V6_ADVICE_INSPECT_FRIDGE: linger=10500;break;
    case LW_V6_ADVICE_OBSERVE_GARDEN: linger+=64000;break;
    default: break;
    }
    lw_life_phase(w,a,LW_PHASE_ACT,linger);
}

static void depart(lw_life_t *w,unsigned a)
{
    lw_life_plan_t *t=&w->plan[a];
    lw_life_person_t *p=&w->state.people[a];
    if (t->canceled) {cancel(w,a,"原计划已经改变"); return;}
    if (!target_for(w,a,t->intent,&t->goal) || !plan_route(p,t->goal,&t->route)) {
        cancel(w,a,"没有安全的落脚路线");return;
    }
    if (t->route.length) begin_walk(w,a,LW_PHASE_WALK);
    else arrive(w,a);
}

static bool conversation(lw_life_t *w,unsigned a,lw_life_option_t choice)
{
    lw_life_plan_t *t=&w->plan[a], *listener=&w->plan[a^1u];
    lw_life_person_t *p=&w->state.people[a];
    const lw_life_knowledge_t *k=lw_life_recall(p,0);
    if (choice.action==LW_V6_ADVICE_SHARE_READING) {
        if (!k || k->id!=choice.cause) return false;
        char excerpt[52]={0};
        lw_life_utf8(excerpt,sizeof(excerpt),k->excerpt,49);
        snprintf(t->speech,sizeof(t->speech),a?"书里这句，我想读给你听。\n「%s」":"读到这一句，想起了你。\n「%s」",excerpt);
        snprintf(listener->speech,sizeof(listener->speech),a?"嗯，我在听。":"还想听你往下读。");
    } else {
        bool dark=w->state.daylight<55;
        const char *line=p->hunger>5050?"我有点饿了，一起去厨房吗？":
            p->energy<3050?"有点困，想歇一会儿。":
            w->state.sky==LW_LIFE_RAIN?"下雨了，听得到吗？":
            dark?"夜里这样待着，真好。":a?"陪我待一会儿好吗？":"你在想什么呢？";
        snprintf(t->speech,sizeof(t->speech),"%s",line);
        snprintf(listener->speech,sizeof(listener->speech),"%s",p->hunger>5050?"嗯，我想想吃什么。":
            p->energy<3050?"好呀，慢慢来。":a?"我就在这里。":"在想刚刚的事。");
    }
    t->role_partner=(uint8_t)(a^1u);
    listener->role_partner=(uint8_t)a; listener->intent=choice;
    listener->started_s=w->state.world_s; listener->source=t->source;
    ++listener->lease;
    lw_life_phase(w,a,LW_PHASE_SPEAK,8500);
    lw_life_phase(w,a^1u,LW_PHASE_LISTEN,8500);
    return true;
}

bool lw_life_start_option(lw_life_t *w,unsigned a,lw_life_option_t option,unsigned source)
{
    if (!w || !w->bank || !lw_life_available(w,a,option.action,option.target)) return false;
    lw_life_plan_t *t=&w->plan[a];
    if (t->phase>LW_PHASE_OFFER) return false;
    lw_life_person_t *p=&w->state.people[a];
    t->intent=option; t->source=(uint8_t)source;
    t->started_s=w->state.world_s;
    t->destination=option.action==LW_V6_ADVICE_MOVE?option.target:p->room;
    t->read_stage=0; t->canceled=false; t->rerouted=false;
    t->role_partner=LW_LIFE_NO_ACTOR;
    t->detail=0; t->offered=false; t->speech[0]=0;
    t->last_reason=option.reason;
    t->recipe=(uint8_t)(p->actor?LW_V6_KITCHEN_SOUP:LW_V6_KITCHEN_MILLET);
    t->book_reserved=option.action==LW_V6_ADVICE_READ;
    if (option.action==LW_V6_ADVICE_TALK || option.action==LW_V6_ADVICE_SHARE_READING)
        return conversation(w,a,option);
    if (p->seat && option.action!=LW_V6_ADVICE_IDLE && option.action!=LW_V6_ADVICE_THINK &&
        !(option.action==LW_V6_ADVICE_REST && p->seat!=LW_LIFE_CHAIR) &&
        !(option.action==LW_V6_ADVICE_EAT && p->seat==LW_LIFE_CHAIR)) {
        lw_life_phase(w,a,LW_PHASE_RISE,clip_ms(w,a,LW_CEL_RISE));
    } else if (p->seat) arrive(w,a);
    else depart(w,a);
    return true;
}

static void completed(lw_life_t *w,unsigned a,bool shared)
{
    lw_life_plan_t *t=&w->plan[a];
    lw_life_person_t *p=&w->state.people[a];
    bool reading=t->intent.action==LW_V6_ADVICE_READ;
    unsigned flags=t->ack_flags;
    if (shared) flags|=LW_RECEIPT_TOGETHER | w->plan[a^1u].ack_flags;
    if (t->source==LW_V6_PROVIDER_MODEL_LOCAL || t->source==LW_V6_PROVIDER_MODEL_DEEPSEEK)
        flags|=LW_RECEIPT_WITH_MODEL;
    if (t->intent.cause) flags|=LW_RECEIPT_RECALL;
    lw_life_event_t e={.actor=(uint8_t)a,.action=t->intent.action,.began_s=t->started_s,
        .cause=t->intent.cause,.reason=t->intent.reason,.target=t->intent.target,
        .provider=t->source,.detail=t->detail,.flags=(uint8_t)flags};
    if (t->canceled || (reading && (t->read_stage!=3 || !t->book_reserved || e.target>=w->book_count)) ||
        !lw_life_record(&w->state,&e,reading?&w->catalog[e.target]:NULL,reading?&t->page:NULL)) {
        if (reading && !t->canceled) t->retry_read_s=w->state.world_s+180;
        cancel(w,a,t->canceled?"动作已中断":"动作缺少有效回执");return;
    }
    unsigned delay=15000u+lw_life_random(p)%47000u;
    if (e.action==LW_V6_ADVICE_MOVE || e.action==LW_V6_ADVICE_COOK || e.action==LW_V6_ADVICE_EAT ||
        e.action==LW_V6_ADVICE_WATCH_STOVE || p->hunger>7200 || p->energy<1700)
        delay=1500u+lw_life_random(p)%4100u;
    for (unsigned i=0;i<2;++i) if (e.witnesses&(1u<<i)) {
        lw_life_plan_t *done=&w->plan[i];
        unsigned interval=w->state.world_s-done->last_completion_s;
        if (interval>done->longest_wait) done->longest_wait=interval;
        done->last_completion_s=w->state.world_s;
        ++done->success;
        if (e.cause) ++done->recalled;
        snprintf(done->status,sizeof(done->status),"#%lu %s · %s",(unsigned long)e.id,
                 lw_life_action_name(e.action),lw_life_motive_name(e.reason));
        wait_again(w,i,i==a?delay:delay+2600);
    }
}

static void get_page(lw_life_t *w,unsigned a)
{
    lw_life_plan_t *t=&w->plan[a];
    const unsigned row=t->intent.target;
    if (!w->fetch || row>=w->book_count) {cancel(w,a,"书目已变化");return;}
    const lw_v6_library_entry_t *b=&w->catalog[row];
    const lw_life_bookmark_t *mark=&w->state.people[a].progress[row];
    unsigned page=mark->book==b->id && mark->revision==b->revision?mark->next_page:0;
    int rc=w->fetch(w->fetch_context,a,b,page,&t->page);
    if (!rc && t->phase_ms<t->duration_ms) return;
    if (rc!=1 || t->page.book_id!=b->id || t->page.revision!=b->revision ||
        t->page.page!=page || !t->page.length || t->page.length>=sizeof(t->page.text) ||
        t->page.text[t->page.length] || lw_v6_crc(t->page.text,t->page.length)!=t->page.page_crc32) {
        if (rc==-2) t->retry_read_s=w->state.world_s+2;
        else t->retry_read_s=w->state.world_s+120;
        if (rc==-2) w->blocked[a]=b->id;
        cancel(w,a,rc==-2?"这本书已到末页":"正文读取失败，未记入阅读");return;
    }
    if (!lw_life_passage(&t->page)) {
        /* Advance the source cursor over dividers, without learning from
         * them or issuing a reading receipt. At most one page per tick. */
        w->state.people[a].progress[row]=(lw_life_bookmark_t){b->id,b->revision,page+1u};
        if (t->phase_ms>=t->duration_ms) {
            t->retry_read_s=w->state.world_s+60;
            cancel(w,a,"这一段没有可读的正文");
        }
        return;
    }
    t->read_stage=1;
    lw_life_phase(w,a,LW_PHASE_TAKE,clip_ms(w,a,LW_CEL_TAKE));
}

bool lw_life_fixture(lw_life_t *w,unsigned command,unsigned recipe)
{
    if (!w || w->paused || w->caps.camera!=LW_V6_SPACE_KITCHEN || !w->caps.kitchen ||
        command>LW_V6_KITCHEN_CLEAR || recipe>LW_V6_KITCHEN_SOUP) return false;
    if (!lw_v6_kitchen_do(&w->state.kitchen,w->state.world_s,LW_V6_KITCHEN_PLAYER,
            (lw_v6_kitchen_command_t)command,(lw_v6_kitchen_recipe_t)recipe)) return false;
    ++w->state.change_serial;
    return true;
}

static bool clear_line(unsigned room,point_t p,point_t q,point_t other)
{
    if (!segment_ok(room,p,q)) return false;
    int n=1+(abs(q.x-p.x)+abs(q.y-p.y))/5;
    for (int i=1;i<=n;++i)
        if (blocked(POINT(p.x+(q.x-p.x)*i/n,p.y+(q.y-p.y)*i/n),other)) return false;
    return true;
}

/* Try the four corners of the other resident's footprint. This is bounded,
 * never moves the other resident and never crosses furniture to unstick. */
static bool bypass(lw_life_t *w,unsigned a,point_t other)
{
    lw_life_plan_t *t=&w->plan[a];
    lw_life_person_t *p=&w->state.people[a];
    if (t->rerouted || t->phase!=LW_PHASE_WALK) return false;
    const point_t start=feet(p);
    point_t corner[4];
    for (unsigned i=0;i<4;++i)
        corner[i]=POINT(other.x+(i&1?96:-96),other.y+(i&2?49:-49));
    for (unsigned step=t->route_index;step<t->route.length;++step) {
        point_t end=t->route.point[step];
        if (blocked(end,other)) continue;
        for (unsigned i=0;i<4;++i) {
            if (!clear_line(p->room,start,corner[i],other)) continue;
            for (unsigned j=0;j<4;++j) {
                if (!(clear_line(p->room,corner[i],corner[j],other) &&
                      clear_line(p->room,corner[j],end,other))) continue;
                route_t r={0};
                add_point(&r,corner[i]); add_point(&r,corner[j]);
                if (r.length+t->route.length-step>LW_V6_ROOM_ROUTE_MAX) continue;
                for (unsigned k=step;k<t->route.length;++k) add_point(&r,t->route.point[k]);
                t->route=r; t->rerouted=true;
                begin_walk(w,a,LW_PHASE_WALK);
                return true;
            }
        }
    }
    return false;
}

static void reached(lw_life_t *w,unsigned a)
{
    lw_life_plan_t *t=&w->plan[a];
    if (t->phase==LW_PHASE_CHAIR_IN) {
        if (t->canceled || !lw_life_available(w,a,LW_V6_ADVICE_EAT,2)) {
            t->canceled=true;
            lw_v6_rooms_chair_path(a,false,&t->route);
            begin_walk(w,a,LW_PHASE_CHAIR_OUT);return;
        }
        lw_life_phase(w,a,LW_PHASE_SIT,clip_ms(w,a,LW_CEL_RISE));
    } else if (t->phase==LW_PHASE_CHAIR_OUT) depart(w,a);
    else arrive(w,a);
}

static void walk(lw_life_t *w,unsigned a,unsigned dt)
{
    lw_life_plan_t *t=&w->plan[a];
    lw_life_person_t *p=&w->state.people[a], *other=&w->state.people[a^1u];
    if (t->route_index>=t->route.length) {reached(w,a);return;}
    point_t start=t->segment_start,end=t->route.point[t->route_index];
    int dx=end.x-start.x,dy=end.y-start.y;
    unsigned mx=(unsigned)abs(dx), my=(unsigned)abs(dy);
    unsigned pixels=mx+my-((mx<my?mx:my)*59u/100u);
    unsigned total=pixels*256u;
    /* Keep wall-clock cadence independent of frame count. */
    unsigned speed=(a?76:82)+(p->y>500?8:0);
    unsigned next=t->segment_q8+dt*speed*256u/1000u;
    point_t q=end;
    if (next<total) {
        int n=(int)total, m=(int)next;
        q=POINT(start.x+(dx*m+(dx<0?-1:1)*n/2)/n,start.y+(dy*m+(dy<0?-1:1)*n/2)/n);
    }
    if (t->phase==LW_PHASE_WALK && !floor_ok(p->room,q)) {
        ++t->rejected;cancel(w,a,"前方落脚点不可走");return;
    }
    point_t near=feet(other);
    /* Reserve the feet of an actor who may stand up before this step
     * finishes. Also allow a strictly separating step after restoration. */
    if (other->seat==LW_LIFE_SOFA) near.y=397;
    if (other->seat==LW_LIFE_BENCH) near.y=426;
    int before=abs(p->x-near.x)+2*abs(p->y-near.y);
    int after=abs(q.x-near.x)+2*abs(q.y-near.y);
    if (p->room==other->room && blocked(q,near) &&
        !(blocked(feet(p),near) && after>before)) {
        if (!t->blocked_ms) ++w->collisions;
        t->blocked_ms+=dt;
        t->heading=LW_CEL_IDLE;
        if (t->blocked_ms>=550 && bypass(w,a,near)) return;
        if (t->blocked_ms>1850+a*650 && t->phase==LW_PHASE_WALK) {
            t->blocked_action=t->intent.action; t->blocked_target=t->intent.target;
            t->avoid_until=w->state.world_s+28u;
            cancel(w,a,"有人在前面，先让路");
        }
        return;
    }
    t->blocked_ms=0;
    if (dx || dy) t->heading=(uint8_t)direction(a,dx,dy);
    t->walk_ms+=dt;
    t->distance+=(unsigned)abs(p->x-q.x)+(unsigned)abs(p->y-q.y);
    p->x=q.x; p->y=q.y;
    if (next>=total) {
        t->segment_q8=0;
        ++t->route_index;
        t->segment_start=q;
    } else t->segment_q8=next;
    invalidate(w,t);
}

static void cross(lw_life_t *w,unsigned a)
{
    lw_life_person_t *p=&w->state.people[a], *b=&w->state.people[a^1u];
    lw_life_plan_t *t=&w->plan[a];
    unsigned next=t->destination;
    if (!lw_life_passable(w,p->room,next)) {cancel(w,a,"通道已经关闭");return;}
    point_t q=threshold(next,p->room,a);
    if (next==b->room && blocked(q,feet(b))) {
        static const int8_t delta[][2]={{0,48},{0,-48},{-94,0},{94,0},{0,72},{0,-72}};
        unsigned i;
        for (i=0;i<sizeof(delta)/sizeof(delta[0]);++i) {
            point_t r=POINT(q.x+delta[i][0],q.y+delta[i][1]);
            if (segment_ok(next,q,r) && !blocked(r,feet(b))) {q=r;break;}
        }
        if (i==sizeof(delta)/sizeof(delta[0])) {
            t->canceled=true;
            lw_life_phase(w,a,LW_PHASE_ENTER,420);
            return;
        }
    }
    p->room=(uint8_t)next; p->x=q.x; p->y=q.y;
    lw_life_phase(w,a,LW_PHASE_ENTER,450);
}

static void fixture_done(lw_life_t *w,unsigned a)
{
    lw_life_plan_t *t=&w->plan[a];
    lw_v6_kitchen_t *k=&w->state.kitchen;
    switch (t->intent.action) {
    case LW_V6_ADVICE_COOK:
    case LW_V6_ADVICE_TIDY: {
        unsigned cmd=t->intent.action==LW_V6_ADVICE_TIDY?LW_V6_KITCHEN_CLEAR:t->intent.target;
        if (w->state.people[a].room!=LW_V6_SPACE_KITCHEN ||
            !lw_v6_kitchen_do(k,w->state.world_s,a,(lw_v6_kitchen_command_t)cmd,
                            (lw_v6_kitchen_recipe_t)t->recipe)) {
            cancel(w,a,"灶台或餐桌已变化");return;
        }
        t->detail=k->recipe;
        break;
    }
    case LW_V6_ADVICE_PET_CAT:
        if (!w->caps.cat) {cancel(w,a,"小猫已经离开");return;}
        break;
    default: break;
    }
    completed(w,a,false);
}

static void seat_transition(lw_life_t *w,unsigned a)
{
    lw_life_person_t *p=&w->state.people[a];
    lw_life_plan_t *t=&w->plan[a];
    if (t->phase==LW_PHASE_SIT) {
        if (p->room==2) {
            if (!same(feet(p),chair(a)) ||
                !lw_v6_kitchen_do(&w->state.kitchen,w->state.world_s,a,LW_V6_KITCHEN_SIT,0)) {
                cancel(w,a,"座位不可用");return;
            }
            p->seat=LW_LIFE_CHAIR;
        } else {
            point_t q=p->room?bench(a):sofa(a);
            p->x=q.x; p->y=q.y; p->seat=p->room?LW_LIFE_BENCH:LW_LIFE_SOFA;
        }
        arrive(w,a);
    } else {
        if (p->seat==LW_LIFE_CHAIR) {
            if (!lw_v6_kitchen_do(&w->state.kitchen,w->state.world_s,a,LW_V6_KITCHEN_RISE,0)) {
                cancel(w,a,"餐椅状态不一致");return;
            }
            p->seat=0;
            lw_v6_rooms_chair_path(a,false,&t->route);
            begin_walk(w,a,LW_PHASE_CHAIR_OUT);
        } else {
            p->y=(int16_t)(p->room?426:397);
            p->seat=0;
            depart(w,a);
        }
    }
}

static void advance(lw_life_t *w,unsigned a,unsigned dt,uint32_t now)
{
    lw_life_plan_t *t=&w->plan[a];
    if (t->suspended) return;
    if (t->phase==LW_PHASE_OFFER) {lw_life_decide(w,a,now);return;}
    if (t->ack!=t->token) {++w->missed_frames;return;}
    if (walking(t->phase)) {walk(w,a,dt>90?90:dt);return;}
    if (t->phase==LW_PHASE_WAIT_PAGE) {
        t->phase_ms+=dt;get_page(w,a);return;
    }
    if (t->phase_ms<t->duration_ms) {
        uint32_t remaining=t->duration_ms-t->phase_ms;
        t->phase_ms+=dt<remaining?dt:remaining;
        invalidate(w,t);
        return;
    }
    switch (t->phase) {
    case LW_PHASE_DECIDE: lw_life_decide(w,a,now); return;
    case LW_PHASE_RISE:
    case LW_PHASE_SIT: seat_transition(w,a);return;
    case LW_PHASE_ACT: fixture_done(w,a);return;
    case LW_PHASE_TAKE:
        if (t->canceled) { lw_life_phase(w,a,LW_PHASE_PUT,clip_ms(w,a,LW_CEL_PUT));return; }
        t->read_stage=2;
        lw_life_phase(w,a,LW_PHASE_READ,12500u+75u*t->page.length);
        return;
    case LW_PHASE_READ:
        t->read_stage=3;
        lw_life_phase(w,a,LW_PHASE_PUT,clip_ms(w,a,LW_CEL_PUT));return;
    case LW_PHASE_PUT: completed(w,a,false);return;
    case LW_PHASE_EXIT: cross(w,a);return;
    case LW_PHASE_ENTER: completed(w,a,false);return;
    case LW_PHASE_LISTEN: return;
    case LW_PHASE_SPEAK: {
        const lw_life_plan_t *b=&w->plan[a^1u];
        if (b->phase!=LW_PHASE_LISTEN) {cancel(w,a,"对方离开");return;}
        if (b->phase_ms>=b->duration_ms && b->ack==b->token) completed(w,a,true);
        return;
    }
    case LW_PHASE_BITE: {
        lw_v6_kitchen_t *k=&w->state.kitchen;
        if (!same(feet(&w->state.people[a]),chair(a))) {cancel(w,a,"不在餐椅上");return;}
        lw_v6_kitchen_result_t r=lw_v6_kitchen_do(k,w->state.world_s,a,LW_V6_KITCHEN_BITE,0);
        if (!r) {cancel(w,a,"没有可用的餐点");return;}
        ++w->state.change_serial;
        if (r==LW_V6_KITCHEN_FINISHED_PORTION) {t->detail=k->recipe;completed(w,a,false);}
        else lw_life_phase(w,a,LW_PHASE_BITE,5300);
        return;
    }
    default: return;
    }
}

void lw_life_step(lw_life_t *w,unsigned dt,uint32_t now)
{
    if (!w || !w->bank || w->paused || !dt || dt>5000) return;
    w->uptime_ms+=dt;
    w->subsecond+=dt;
    w->state.world_s+=w->subsecond/1000u;
    w->subsecond%=1000u;
    lw_life_needs(&w->state);
    if (lw_v6_kitchen_tick(&w->state.kitchen,w->state.world_s)) ++w->state.change_serial;
    lw_life_poll(w,now);
    unsigned first=(w->state.sequence+w->state.world_s/17u)&1u;
    advance(w,first,dt,now);
    advance(w,first^1u,dt,now);
}

lw_life_pose_t lw_life_pose(const lw_life_t *w,unsigned a)
{
    lw_life_pose_t v={0};
    if (!w || !w->bank || a>1) return v;
    const lw_life_person_t *p=&w->state.people[a];
    const lw_life_plan_t *t=&w->plan[a];
    v.actor=(uint8_t)a; v.room=p->room; v.token=t->token;
    v.x=p->x; v.y=p->y; v.opacity=255;
    v.behind=p->room==LW_V6_SPACE_KITCHEN && (p->seat==LW_LIFE_CHAIR ||
        t->phase==LW_PHASE_CHAIR_IN || t->phase==LW_PHASE_CHAIR_OUT || t->phase==LW_PHASE_SIT ||
        lw_v6_rooms_behind_furniture(LW_V6_SPACE_KITCHEN,feet(p)));
    unsigned kind=p->seat?LW_CEL_RISE:LW_CEL_IDLE;
    uint32_t clock=p->seat?0:w->uptime_ms+2741u*a;
    bool once=false;
    if (walking(t->phase)) {kind=t->heading;clock=t->walk_ms;}
    else if (t->phase==LW_PHASE_SIT || t->phase==LW_PHASE_RISE) {
        kind=LW_CEL_RISE; once=true;
        clock=t->phase==LW_PHASE_SIT?t->duration_ms-t->phase_ms:t->phase_ms;
        if (p->room<2 && t->duration_ms) {
            int base=p->room?406:367;
            v.y=(int16_t)(base+(p->room?20u:30u)*clock/t->duration_ms);
        }
    } else if (t->phase==LW_PHASE_READ) {
        kind=LW_CEL_READ; clock=t->phase_ms; v.reading=true;
    } else if (t->phase==LW_PHASE_TAKE || t->phase==LW_PHASE_PUT) {
        kind=t->phase==LW_PHASE_TAKE?LW_CEL_TAKE:LW_CEL_PUT; clock=t->phase_ms; once=true;
    } else if (t->phase==LW_PHASE_ACT && t->intent.action==LW_V6_ADVICE_PET_CAT) {
        kind=LW_CEL_CAT; clock=t->phase_ms; once=true;
    } else if (t->phase==LW_PHASE_EXIT || t->phase==LW_PHASE_ENTER) {
        unsigned progress=t->duration_ms?255u*t->phase_ms/t->duration_ms:255;
        /* A tiny non-zero endpoint keeps LVGL's DRAW_POST observable. */
        v.opacity=(uint8_t)(10+245u*(t->phase==LW_PHASE_EXIT?255-progress:progress)/255u);
    }
    const lw_cel_clip_t *c=&w->bank->clips[a][kind];
    if (!c->count || !c->ms) {v.token=0;return v;}
    v.kind=(uint8_t)kind;
    unsigned index=clock/c->ms;
    if (once && index>=c->count) index=c->count-1u;
    v.frame=(uint8_t)(index%c->count);
    return v;
}

bool lw_life_verify(const lw_life_t *w)
{
    if (!w || !w->bank || !lw_v6_kitchen_valid(&w->state.kitchen) || w->book_count>LW_LIFE_BOOKS ||
        (w->plan[0].book_reserved && w->plan[1].book_reserved)) return false;
    for (unsigned a=0;a<2;++a) {
        const lw_life_plan_t *t=&w->plan[a];
        const lw_life_person_t *p=&w->state.people[a];
        if (t->phase>=LW_PHASE_COUNT || p->room>3 || p->seat>LW_LIFE_CHAIR ||
            (p->seat==LW_LIFE_CHAIR)!=!!(w->state.kitchen.seated&(1u<<a)) ||
            t->route.length>LW_V6_ROOM_ROUTE_MAX || !lw_life_pose(w,a).token) return false;
        if (!p->seat && t->phase!=LW_PHASE_CHAIR_IN && t->phase!=LW_PHASE_CHAIR_OUT &&
            !(t->phase==LW_PHASE_SIT && p->room==2) && !floor_ok(p->room,feet(p))) return false;
    }
    return true;
}

/* A headless test may fast-forward an idle wait. It still steps each gait,
 * rise, pickup, return and crossing, and must supply its own test receipts. */
unsigned lw_life_next_quantum(const lw_life_t *w)
{
    unsigned dt=2000;
    for (unsigned a=0;a<2;++a) {
        const lw_life_plan_t *t=&w->plan[a];
        if (walking(t->phase) || t->phase==LW_PHASE_TAKE || t->phase==LW_PHASE_PUT ||
            t->phase==LW_PHASE_RISE || t->phase==LW_PHASE_SIT || t->phase==LW_PHASE_EXIT ||
            t->phase==LW_PHASE_ENTER || t->phase==LW_PHASE_WAIT_PAGE || t->phase==LW_PHASE_OFFER ||
            (t->phase==LW_PHASE_ACT && t->intent.action==LW_V6_ADVICE_PET_CAT)) return 50;
        if (t->phase_ms>=t->duration_ms) return 50;
        unsigned left=t->duration_ms-t->phase_ms;
        if (left<dt) dt=left;
    }
    return dt;
}
