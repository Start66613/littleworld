/* Evidence-bound resident state. Local, deterministic, no inference required.
 * SPDX-License-Identifier: MIT */
#include "lw_v6_memory.h"
#include "lw_v6_bank.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define NAME(a,i) ((i) < COUNT(a) ? (a)[(i)] : "?")
const char *lw_life_room_name(unsigned room)
{
    static const char *const names[] = {"客厅","庭院","厨房","卧室","浴室门口"};
    return NAME(names,room);
}
const char *lw_life_action_name(unsigned action)
{
    static const char *const names[] = {
        "发会儿呆","换个房间","休息","读书","还书","看宠物","摸猫","摸狗",
        "看窗外","散步","聊一会儿","睡觉","准备饭菜","吃饭","换衣服","收拾餐桌",
        "看冰箱","等开饭","看花草","想想刚才的事","聊聊读过的书","照看炉灶","看看衣柜","起床"
    };
    return NAME(names,action);
}
const char *lw_life_sky_name(unsigned sky)
{
    static const char *const names[] = {"晴","多云","雨","雷雨","雪","天气未知","阴"};
    return NAME(names,sky);
}
const char *lw_life_motive_name(unsigned reason)
{
    static const char *const names[] = {"暂时没有计划","身体需要","天气变了","个人兴趣",
        "想陪伴对方","接着做上次的事","想安静一下","想换个地方"};
    return NAME(names,reason);
}

void lw_life_utf8(char *out, size_t size, const char *text, size_t max_bytes)
{
    if (!size) return;
    size_t i = 0;
    while (i < max_bytes && text[i]) {
        const unsigned c = (uint8_t)text[i];
        const unsigned n = c < 128 ? 1 : c >= 0xc2 && c < 0xe0 ? 2 :
                           c >= 0xe0 && c < 0xf0 ? 3 : c >= 0xf0 && c <= 0xf4 ? 4 : 0;
        if (!n || i + n > max_bytes || i + n >= size) break;
        for (unsigned j = 1; j < n; ++j)
            if (((uint8_t)text[i+j] & 0xc0u) != 0x80u) { out[i] = 0; return; }
        memcpy(out + i, text + i, n);
        i += n;
    }
    out[i] = 0;
}

static uint16_t adjust(uint16_t n, int change)
{
    const int k = n + change;
    return (uint16_t)(k < 0 ? 0 : k > 10000 ? 10000 : k);
}

bool lw_life_valid_day(uint32_t d)
{
    static const uint8_t days[] = {0,31,28,31,30,31,30,31,31,30,31,30,31};
    const unsigned y = d / 10000, m = d / 100 % 100, day = d % 100;
    const bool leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    return y >= 2000 && y < 2200 && m >= 1 && m <= 12 && day > 0 &&
           day <= (unsigned)days[m] + (unsigned)(m == 2 && leap);
}

void lw_life_init_state(lw_life_state_t *s, uint32_t seed)
{
    memset(s, 0, sizeof(*s));
    s->schema = 1;
    s->sky = LW_LIFE_UNKNOWN;
    s->daylight = 255;
    s->lamps = 0x0c;
    /* Deliberately fictional temperaments. No inference from personal data. */
    static const uint8_t starting[2][LW_V6_TOPIC_COUNT] = {
        {43,45,51,47,66,39,35}, {43,62,40,49,46,57,35}
    };
    for (unsigned a = 0; a < 2; ++a) {
        lw_life_person_t *p = &s->people[a];
        p->actor = (uint8_t)a;
        p->rng = (seed ^ (a ? 0xd2fd4375u : 0xa20bc347u)) | 1u;
        p->x = a ? 575 : 455; p->y = 367;
        p->seat = LW_LIFE_SOFA;
        p->energy = a ? 8200 : 9000;
        p->hunger = a ? 3150 : 3650;
        p->comfort = 7600; p->mood = a ? 7350 : 6800;
        p->affinity = 6300; p->cat_affinity = a ? 6200 : 5400; p->dog_affinity = a ? 5400 : 6200;
        p->version = 1;
        p->goal = a ? LW_LIFE_GOAL_READ : LW_LIFE_GOAL_EXPLORE;
        p->last_action = p->previous_action = LW_V6_ADVICE_ACTION_COUNT;
        memcpy(p->interest, starting[a], sizeof(p->interest));
        memcpy(p->initial_interest, starting[a], sizeof(p->interest));
    }
}

static bool event_valid(const lw_life_event_t *e, uint32_t sequence)
{
    if (!e->id || e->id > sequence || e->actor > 1 || e->room > LW_V6_SPACE_BEDROOM ||
        e->minute >= 1440 || (e->day && !lw_life_valid_day(e->day)) ||
        e->action >= LW_V6_ADVICE_ACTION_COUNT || e->weather > LW_LIFE_OVERCAST ||
        (e->witnesses != (1u << e->actor) && e->witnesses != 3) ||
        e->began_s > e->world_s || e->cause >= e->id ||
        !memchr(e->title,0,sizeof(e->title)) || !memchr(e->excerpt,0,sizeof(e->excerpt))) return false;
    if (e->action == LW_V6_ADVICE_READ)
        return (e->flags & LW_RECEIPT_BODY) && e->end > e->begin && e->book &&
               e->edition && e->topic < LW_V6_TOPIC_COUNT && e->target < LW_LIFE_BOOKS &&
               e->source <= LW_V6_SOURCE_NEWS && e->witnesses != 3;
    return !(e->flags & LW_RECEIPT_BODY);
}

bool lw_life_valid_state(const lw_life_state_t *s)
{
    if (!s || s->schema != 1 || (s->day && !lw_life_valid_day(s->day)) ||
        s->minute >= 1440 || s->sky > LW_LIFE_OVERCAST || s->sequence == UINT32_MAX ||
        s->generation == UINT32_MAX || s->last_needs_s > s->world_s ||
        !lw_v6_kitchen_valid(&s->kitchen)) return false;
    for (unsigned a = 0; a < 2; ++a) {
        const lw_life_person_t *p = &s->people[a];
        if (p->actor != a || p->room > LW_V6_SPACE_BEDROOM || p->seat > LW_LIFE_CHAIR ||
            (p->seat == LW_LIFE_CHAIR) != !!(s->kitchen.seated & (1u << a)) ||
            (p->seat == LW_LIFE_SOFA && p->room != LW_V6_SPACE_LIVING) ||
            (p->seat == LW_LIFE_BENCH && p->room != LW_V6_SPACE_YARD) ||
            (p->seat == LW_LIFE_CHAIR && p->room != LW_V6_SPACE_KITCHEN) ||
            p->x < 32 || p->x > 990 || p->y < 300 || p->y > 590 ||
            !p->rng || !p->version || p->daily_count > LW_LIFE_DAILY ||
            p->energy > 10000 || p->comfort > 10000 || p->hunger > 10000 ||
            p->mood > 10000 || p->affinity > 10000 || p->cat_affinity > 10000 ||
            p->dog_affinity > 10000 || p->goal > LW_LIFE_GOAL_RECOVER ||
            p->last_event > s->sequence || p->history_count > LW_LIFE_HISTORY ||
            p->knowledge_count > LW_LIFE_KNOWLEDGE || p->knowledge_head >= LW_LIFE_KNOWLEDGE ||
            p->last_action > LW_V6_ADVICE_ACTION_COUNT || p->previous_action > LW_V6_ADVICE_ACTION_COUNT)
            return false;
        if (p->diary.day && (!lw_life_valid_day(p->diary.day) || p->diary.actor != a ||
            p->diary.day >= s->day || p->diary.count > LW_LIFE_DAILY ||
            p->diary.bytes >= sizeof(p->diary.text) || p->diary.text[p->diary.bytes])) return false;
        for (unsigned i = 0; i < LW_V6_TOPIC_COUNT; ++i) {
            int drift = (int)p->interest[i] - (int)p->initial_interest[i];
            if (p->interest[i] > 100 || drift > 18 || drift < -18) return false;
        }
        for (unsigned i = 0; i < p->daily_count; ++i) {
            const lw_life_event_t *e = &p->daily[i];
            if (!event_valid(e, s->sequence) || !(e->witnesses & (1u << a)) || e->day != s->day) return false;
        }
        for (unsigned i = 0; i < p->knowledge_count; ++i) {
            const lw_life_knowledge_t *k = &p->known[i];
            if (!k->id || k->id > s->sequence || k->source >= LW_V6_SOURCE_LOCAL ||
                k->topic >= LW_V6_TOPIC_COUNT || !memchr(k->title,0,sizeof(k->title)) ||
                !memchr(k->slug,0,sizeof(k->slug)) || !memchr(k->excerpt,0,sizeof(k->excerpt)))
                return false;
        }
        for (unsigned i = 0; i < p->history_count; ++i) {
            const lw_life_change_t *c = &p->history[i];
            int diff = (int)c->to - c->from;
            if (!c->version || c->version > p->version || c->at > s->sequence ||
                c->topic >= LW_V6_TOPIC_COUNT || diff < -2 || diff > 2) return false;
        }
    }
    for (unsigned i = 0; i < LW_LIFE_HOT; ++i) {
        const lw_life_event_t *e = &s->recent[i];
        if (e->id && (!event_valid(e, s->sequence) || (e->id-1u)%LW_LIFE_HOT != i)) return false;
    }
    return true;
}

const lw_life_event_t *lw_life_event(const lw_life_state_t *s, uint32_t id)
{
    if (!id || id > s->sequence) return NULL;
    const lw_life_event_t *e = &s->recent[(id-1u) % LW_LIFE_HOT];
    return e->id == id ? e : NULL;
}

const lw_life_knowledge_t *lw_life_recall(const lw_life_person_t *p, unsigned cues)
{
    for (unsigned i = 0; i < p->knowledge_count; ++i) {
        const unsigned at = (p->knowledge_head + LW_LIFE_KNOWLEDGE - i - 1) % LW_LIFE_KNOWLEDGE;
        if (!cues || (p->known[at].cues & cues)) return &p->known[at];
    }
    return NULL;
}

const lw_life_change_t *lw_life_last_change(const lw_life_person_t *p)
{
    return p->history_count ? &p->history[p->history_count - 1] : NULL;
}

static void apply_change(lw_life_person_t *p, lw_life_change_t c)
{
    if (p->history_count == LW_LIFE_HISTORY) {
        memmove(p->history, p->history + 1, (LW_LIFE_HISTORY - 1u) * sizeof(c));
        --p->history_count;
    }
    c.previous = p->version;
    c.version = ++p->version;
    p->interest[c.topic] = c.to;
    p->history[p->history_count++] = c;
    p->last_growth_day = c.day;
}

bool lw_life_rollback(lw_life_state_t *s, unsigned a, uint16_t expected)
{
    if (!s || a > 1 || !s->day) return false;
    lw_life_person_t *p = &s->people[a];
    const lw_life_change_t *last = lw_life_last_change(p);
    if (!last || last->undo || p->version != expected || p->version == UINT16_MAX ||
        last->version != expected || p->interest[last->topic] != last->to) return false;
    lw_life_change_t c = *last;
    c.from = last->to; c.to = last->from; c.day = s->day; c.undo = 1; c.at = s->sequence;
    apply_change(p, c);
    memset(&p->support[c.topic], 0, sizeof(p->support[c.topic]));
    ++s->change_serial;
    return true;
}

static void evidence(lw_life_person_t *p, const lw_life_event_t *e, unsigned topic)
{
    if (topic >= LW_V6_TOPIC_COUNT || topic == LW_V6_TOPIC_NEWS || !e->day) return;
    lw_life_support_t *u = &p->support[topic];
    if (u->last_day > e->day) return;
    if (!u->first_day) u->first_day = e->day;
    if (e->day != u->last_day) {
        if (u->days < 3) u->evidence[u->days] = e->id;
        if (u->days < UINT16_MAX) ++u->days;
        u->last_day = e->day;
    }
    if (u->count < UINT16_MAX) ++u->count;
    if (e->book) {
        if (!u->first_book) { u->first_book = e->book; u->first_source = e->id; }
        else if (e->book != u->first_book) { u->other_book = e->book; u->other_source = e->id; }
    } else if (e->action == LW_V6_ADVICE_OBSERVE_GARDEN || e->action == LW_V6_ADVICE_SHARE_READING) {
        u->other_source = e->id;
    }
    /* Require repeated exposure on three dates plus either a second title
     * or a corresponding action. At most one small revision per role/day. */
    if (p->muted || u->days < 3 || !u->first_source || !u->other_source || u->count < 4 ||
        p->last_growth_day == e->day || p->version == UINT16_MAX ||
        p->interest[topic] >= p->initial_interest[topic]+18 || p->interest[topic] >= 99) return;
    lw_life_change_t c = {.day = e->day, .at = e->id, .topic = (uint8_t)topic,
        .from = p->interest[topic], .to = (uint8_t)(p->interest[topic]+2)};
    c.evidence[0] = u->first_source; c.evidence[1] = u->other_source;
    c.evidence[2] = u->evidence[1];
    for (unsigned i = 0; i < 3; ++i)
        if (u->evidence[i] != c.evidence[0] && u->evidence[i] != c.evidence[1])
            c.evidence[2] = u->evidence[i];
    apply_change(p, c);
    memset(u, 0, sizeof(*u));
}

/* These are retrieval hints, not an inference about the truth of a book. */
static unsigned text_cues(const char *body)
{
    static const char *const words[][10] = {
        {"花","竹","葉","柳","樹","草","果","松","梅","木"},
        {"雨","雪","霜","風","雲","晴","雷","霞","月","露"},
        {"貓","犬","狗","狸","猫","鳥","鵲","雁","燕","鶴"},
        {"食","飯","粥","米","茶","菜","湯","魚","羹","鹽"}
    };
    unsigned result = 0;
    for (unsigned i = 0; i < COUNT(words); ++i)
        for (unsigned j = 0; j < COUNT(words[i]); ++j)
            if (strstr(body,words[i][j])) { result |= 1u << i; break; }
    return result;
}

/* Separators, production credits and isolated headings are not reading
 * evidence. Keep the publisher's bytes and page numbers unchanged. */
const char *lw_life_passage(const lw_v6_library_page_t *t)
{
    if (!t || t->length>=sizeof(t->text) || t->text[t->length] ||
        memchr(t->text,0,t->length)) return NULL;
    const char *best=NULL;
    unsigned best_len=0;
    for (const char *s=t->text;*s;) {
        s+=strspn(s," \t\n\r");
        while (!strncmp(s,"　",3)) s+=3;
        size_t span=strcspn(s,"\n\r\t");
        unsigned letters=0;
        for (size_t i=0;i<span;++i) {
            unsigned c=(uint8_t)s[i];
            if (c>=0xe3 || (c>='a' && c<='z') || (c>='A' && c<='Z')) ++letters;
        }
        if (letters>=8 && letters>best_len && strncmp(s,"Produced by",11) &&
            strncmp(s,"Project Gutenberg",17) && strncmp(s,"http",4)) {
            best=s; best_len=letters;
        }
        if (!s[span]) break;
        s+=span+1;
    }
    return best;
}

static bool attach_page(lw_life_person_t *p, lw_life_event_t *e,
                        const lw_v6_library_entry_t *b, const lw_v6_library_page_t *t)
{
    if (!b || !t || !b->id || !b->revision || b->shelf != LW_V6_SHELF_PUBLIC ||
        b->source >= LW_V6_SOURCE_LOCAL || b->topic >= LW_V6_TOPIC_COUNT ||
        t->book_id != b->id || t->revision != b->revision || t->page >= t->page_count ||
        t->begin >= t->end || t->end - t->begin != t->length ||
        !t->length || t->length >= sizeof(t->text) || t->text[t->length] ||
        memchr(t->text,0,t->length) || lw_v6_crc(t->text,t->length) != t->page_crc32 ||
        !b->title[0] || !memchr(b->title,0,sizeof(b->title)) || !memchr(b->slug,0,sizeof(b->slug)) ||
        e->target >= LW_LIFE_BOOKS || e->witnesses == LW_LIFE_SHARED) return false;
    lw_life_bookmark_t *mark = &p->progress[e->target];
    const bool same = mark->book == b->id && mark->revision == b->revision;
    if (t->page != (same ? mark->next_page : 0u)) return false;
    const char *start=lw_life_passage(t);
    if (!start) return false;
    e->flags |= LW_RECEIPT_BODY;
    e->book = b->id; e->edition = b->revision; e->page = t->page; e->page_crc = t->page_crc32;
    e->begin = t->begin; e->end = t->end; e->topic = (uint8_t)b->topic; e->source = (uint8_t)b->source;
    e->detail = (uint8_t)text_cues(t->text);
    lw_life_utf8(e->title, sizeof(e->title), b->title, sizeof(b->title));
    /* Exact, contiguous, short excerpt. No headline-to-knowledge shortcut. */
    size_t span = strcspn(start, "\r\n\t");
    lw_life_utf8(e->excerpt,sizeof(e->excerpt),start,span);
    if (!e->excerpt[0]) return false;
    *mark = (lw_life_bookmark_t){b->id, b->revision, t->page+1u};
    lw_life_knowledge_t *k = &p->known[p->knowledge_head];
    *k = (lw_life_knowledge_t){.id=e->id, .day=e->day, .book=b->id, .edition=b->revision,
        .page=t->page, .page_crc=t->page_crc32, .topic=e->topic, .source=e->source,
        .cues=e->detail, .shelf_row=e->target};
    memcpy(k->title,e->title,sizeof(k->title));
    memcpy(k->excerpt,e->excerpt,sizeof(k->excerpt));
    if (b->model_public) lw_life_utf8(k->slug,sizeof(k->slug),b->slug,sizeof(b->slug));
    p->knowledge_head = (p->knowledge_head+1u)%LW_LIFE_KNOWLEDGE;
    if (p->knowledge_count < LW_LIFE_KNOWLEDGE) ++p->knowledge_count;
    ++p->pages;
    evidence(p,e,e->topic);
    if ((e->detail & LW_LIFE_CUE_PLANT) && e->topic != LW_V6_TOPIC_NATURE_TECH)
        evidence(p,e,LW_V6_TOPIC_NATURE_TECH);
    return true;
}

static void remember_today(lw_life_person_t *p, const lw_life_event_t *e)
{
    if (!e->day || e->action == LW_V6_ADVICE_MOVE || e->action == LW_V6_ADVICE_IDLE) return;
    const uint32_t bit = 1u << e->action;
    if (p->daily_mask & bit) {
        /* The daily summary is diverse. The immutable event archive still
         * contains every completion, including all successive pages. */
        if (e->action == LW_V6_ADVICE_READ) {
            for (unsigned i=0; i<p->daily_count; ++i)
                if (p->daily[i].action == e->action) { p->daily[i] = *e; break; }
        }
        return;
    }
    if (p->daily_count == LW_LIFE_DAILY) {
        if (e->action != LW_V6_ADVICE_READ && e->action != LW_V6_ADVICE_SHARE_READING) return;
        for (unsigned i=0; i<p->daily_count; ++i)
            if (p->daily[i].action != LW_V6_ADVICE_READ && p->daily[i].action != LW_V6_ADVICE_SHARE_READING) {
                p->daily_mask &= ~(1u << p->daily[i].action);
                p->daily[i] = *e;
                p->daily_mask |= bit;
                return;
            }
        return;
    }
    p->daily[p->daily_count++] = *e;
    p->daily_mask |= bit;
}

static void learn(lw_life_person_t *p, const lw_life_event_t *e)
{
    ++p->total;
    p->last_event = e->id;
    p->previous_action = p->last_action;
    p->last_action = e->action;
    p->last_action_s[e->action] = e->world_s;
    if (p->practice[e->action] < UINT16_MAX) ++p->practice[e->action];
    if (e->witnesses == LW_LIFE_SHARED) {
        p->affinity = adjust(p->affinity, 42);
        p->last_shared = e->id;
        p->mood = adjust(p->mood, 145);
    }
    switch (e->action) {
    case LW_V6_ADVICE_MOVE:
        ++p->walks;
        p->energy = adjust(p->energy, -55);
        break;
    case LW_V6_ADVICE_OBSERVE_GARDEN:
        ++p->observations;
        evidence(p,e,LW_V6_TOPIC_NATURE_TECH);
        p->mood = adjust(p->mood, 110);
        break;
    case LW_V6_ADVICE_STROLL:
        p->energy = adjust(p->energy, -125);
        p->comfort = adjust(p->comfort, 200);
        break;
    case LW_V6_ADVICE_REST:
        p->last_rest = e->world_s;
        p->energy = adjust(p->energy, 1250 + (int)((e->world_s-e->began_s) / 2u));
        p->comfort = adjust(p->comfort, 870);
        break;
    case LW_V6_ADVICE_EAT:
        p->last_meal = e->world_s;
        p->hunger = adjust(p->hunger, -5900);
        p->mood = adjust(p->mood, 300);
        ++p->meals;
        break;
    case LW_V6_ADVICE_READ:
        p->mood = adjust(p->mood, 170);
        p->energy = adjust(p->energy, -95);
        break;
    case LW_V6_ADVICE_PET_CAT:
        p->cat_affinity = adjust(p->cat_affinity, 90);
        p->mood = adjust(p->mood, 220);
        break;
    case LW_V6_ADVICE_SHARE_READING:
        if (e->actor == p->actor) {
            const lw_life_knowledge_t *k = lw_life_recall(p,0);
            if (k && k->id == e->cause) evidence(p,e,k->topic);
        }
        break;
    default: break;
    }
    remember_today(p,e);
}

bool lw_life_record(lw_life_state_t *s, lw_life_event_t *e,
                    const lw_v6_library_entry_t *book, const lw_v6_library_page_t *body)
{
    if (!s || !e || e->actor > 1 || e->id || e->began_s > s->world_s ||
        s->sequence >= UINT32_MAX-1 || e->action >= LW_V6_ADVICE_ACTION_COUNT ||
        !(e->flags & (LW_RECEIPT_DRAWN | LW_RECEIPT_BACKGROUND | LW_RECEIPT_EXPERIMENT)) ||
        e->cause > s->sequence) return false;
    lw_life_person_t *p = &s->people[e->actor];
    const bool shared = e->action == LW_V6_ADVICE_TALK || e->action == LW_V6_ADVICE_SHARE_READING;
    if (shared && (p->room != s->people[e->actor^1u].room || !(e->flags & LW_RECEIPT_TOGETHER)))
        return false;
    if (e->action == LW_V6_ADVICE_SHARE_READING) {
        const lw_life_knowledge_t *k = lw_life_recall(p,0);
        if (!k || k->id != e->cause) return false;
    }
    lw_life_event_t fact = *e;
    fact.id = s->sequence + 1u;
    fact.flags|=s->shared_flags & LW_RECEIPT_LOCAL_SKY;
    fact.minute = s->minute;
    fact.day = (s->shared_flags & LW_LIFE_UNTRUSTED_DAY) ? 0 : s->day;
    fact.world_s = s->world_s;
    fact.room = p->room; fact.weather = s->sky;
    fact.x = p->x; fact.y = p->y;
    fact.witnesses = (uint8_t)(shared ? LW_LIFE_SHARED : (1u << e->actor));
    if (e->action == LW_V6_ADVICE_READ) {
        if (p->room != LW_V6_SPACE_LIVING || !attach_page(p,&fact,book,body)) return false;
    } else if (book || body || fact.book || (fact.flags & LW_RECEIPT_BODY)) return false;
    for (unsigned a=0; a<2; ++a) if (fact.witnesses & (1u << a)) learn(&s->people[a],&fact);
    fact.interest_version = p->version;
    s->sequence = fact.id;
    s->recent[(fact.id-1u) % LW_LIFE_HOT] = fact;
    ++s->change_serial;
    *e = fact;
    return true;
}

void lw_life_needs(lw_life_state_t *s)
{
    unsigned minutes = (s->world_s - s->last_needs_s) / 60u;
    if (!minutes) return;
    s->last_needs_s += minutes*60u;
    /* No simulated activities during power-off. The elapsed amount is
     * bounded and belongs to this world, not to an unreliable wall clock. */
    if (minutes > 1440u) minutes = 1440u;
    for (unsigned a=0; a<2; ++a) {
        lw_life_person_t *p=&s->people[a];
        const bool exposed = p->room == LW_V6_SPACE_YARD &&
            (s->sky==LW_LIFE_RAIN || s->sky==LW_LIFE_STORM || s->sky==LW_LIFE_SNOW);
        p->hunger = adjust(p->hunger,(int)minutes*(a ? 15 : 17));
        p->energy = adjust(p->energy,-(int)minutes*(p->seat ? 5 : 9));
        p->comfort = adjust(p->comfort,-(int)minutes*(exposed ? 32 : 3));
        p->mood = adjust(p->mood,(int)minutes*(p->hunger>7400 || p->energy<1700 ? -13 :
                           p->mood>7400 ? -3 : p->mood<4800 ? 2 : 0));
    }
}

static bool sentence(lw_life_diary_t *d, const char *format, ...)
{
    va_list args;
    va_start(args,format);
    const size_t room = sizeof(d->text) - d->bytes;
    int written = vsnprintf(d->text+d->bytes,room,format,args);
    va_end(args);
    if (written < 0 || (size_t)written >= room) { d->text[d->bytes]=0; return false; }
    d->bytes += (uint16_t)written;
    return true;
}

static bool narrate(lw_life_diary_t *d, const lw_life_event_t *e)
{
    const bool b = d->actor == 1;
    switch (e->action) {
    case LW_V6_ADVICE_READ:
        return sentence(d,b ? "翻到《%s》的第%u页，我想把这一小段留下来：“%s”。合上书，还是把它放回原来的位置。" :
                            "我把《%s》读到了第%u页，记下原文里的“%s”，然后把书放回架子上。",
                        e->title,(unsigned)e->page+1u,e->excerpt);
    case LW_V6_ADVICE_REST:
        return sentence(d,b ? "在%s歇了一阵，慢一点也挺好。" : "我在%s停下来，给自己留了点休息的时间。",lw_life_room_name(e->room));
    case LW_V6_ADVICE_PET_CAT:
        return sentence(d,b?"伸手摸了摸小猫，手掌刚好落在它脑袋上。":"我俯下身，轻轻摸了摸猫。");
    case LW_V6_ADVICE_LOOK_WINDOW:
        return sentence(d,b?"我喜欢在%s望一会儿窗外。":"我在%s的窗边站了一会儿。",lw_life_room_name(e->room));
    case LW_V6_ADVICE_STROLL:
        return sentence(d,b?"沿着庭院里那条石板路走了一段。":"还到院子里散了步。");
    case LW_V6_ADVICE_OBSERVE_GARDEN:
        return sentence(d,b?"院子里的花草让我停下了脚步。":"我在庭院里看了看花草。");
    case LW_V6_ADVICE_TALK:
        return sentence(d,b?"我们在%s聊了一小会儿。我很喜欢两个人这样待着。":"在%s和对方说了几句话，记在这儿。",lw_life_room_name(e->room));
    case LW_V6_ADVICE_SHARE_READING:
        return sentence(d,e->actor == d->actor ? "我把读到的那一段念给对方听了。" : "听对方念了一段书。" );
    case LW_V6_ADVICE_COOK:
        return sentence(d,e->target == LW_V6_KITCHEN_PREPARE ? "我在厨房备好了食材。" :
                         e->target == LW_V6_KITCHEN_HEAT ? "我开了灶火，等锅里的饭热起来。" : "我把做好的饭端到了桌上。");
    case LW_V6_ADVICE_EAT:
        return sentence(d,b?"坐到餐桌前，慢慢吃完了自己那份%s。":"在厨房，把碗里的%s吃完了。",
                        e->detail==LW_V6_KITCHEN_SOUP?"蔬菜汤":"小米粥");
    case LW_V6_ADVICE_TIDY: return sentence(d,"饭后，我收拾了餐桌。");
    case LW_V6_ADVICE_INSPECT_FRIDGE: return sentence(d,"我在冰箱前看了一会儿。");
    case LW_V6_ADVICE_WAIT_AT_TABLE: return sentence(d,"我在餐桌边等了一会儿。");
    case LW_V6_ADVICE_WATCH_STOVE: return sentence(d,"在灶边照看着锅。");
    case LW_V6_ADVICE_CHECK_WARDROBE: return sentence(d,"我到衣柜前看了看。");
    case LW_V6_ADVICE_THINK: return sentence(d,b?"我又想起了先前那件事。":"我花了点时间回想刚才的事。");
    default: return false;
    }
}

void lw_life_diary(const lw_life_state_t *s, unsigned a, lw_life_diary_t *out)
{
    memset(out,0,sizeof(*out));
    if (a > 1 || !s->day) return;
    const lw_life_person_t *p=&s->people[a];
    out->day = s->day; out->actor = (uint8_t)a;
    /* Reading has a longer citation. Reserve space for it, then rotate other
     * topics by actual occurrence order. Never render planned or canceled steps. */
    for (unsigned pass=0; pass<2; ++pass) {
        for (unsigned i=0; i<p->daily_count; ++i) {
            const lw_life_event_t *e=&p->daily[i];
            if (e->day!=s->day || !(e->witnesses & (1u<<a)) ||
                (e->action == LW_V6_ADVICE_READ) != (pass == 0)) continue;
            if (!out->count && e->weather != LW_LIFE_UNKNOWN)
                sentence(out,(e->flags&LW_RECEIPT_LOCAL_SKY)?"%02u:%02u，小家的天气是%s。":
                    a?"%02u:%02u，天气是%s。":"%02u:%02u，窗外的天气是%s。",
                        e->minute/60,e->minute%60,lw_life_sky_name(e->weather));
            if (narrate(out,e)) out->evidence[out->count++] = e->id;
            if (out->count>=8 || out->bytes>=675) return;
        }
    }
}

bool lw_life_new_day(lw_life_state_t *s, uint32_t day)
{
    if (!lw_life_valid_day(day) || day <= s->day) return false;
    for (unsigned a=0; a<2; ++a) {
        lw_life_person_t *p=&s->people[a];
        if (p->daily_count && s->day) {
            lw_life_diary(s,a,&p->diary);
            if (p->diary.count) ++s->journals;
        }
        memset(p->daily,0,sizeof(p->daily));
        p->daily_count = 0; p->daily_mask = 0;
    }
    s->day = day;
    ++s->change_serial;
    return true;
}
