/* Offline companion agendas and diary for the 5.2 room/courtyard.
 * Text is authored fiction, not a proxy for either player's private messages.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "lw/lw_platform.h"
#include "lw/lw_state.h"
#include "lw/lw_time.h"

typedef enum { LW_V52_LIFE_ROOM, LW_V52_LIFE_YARD } lw_v52_life_scene_t;
typedef enum { LW_V52_LIFE_CLEAR, LW_V52_LIFE_RAIN, LW_V52_LIFE_SNOW,
               LW_V52_LIFE_OTHER } lw_v52_life_weather_t;
typedef enum { LW_V52_LIFE_REST, LW_V52_LIFE_WINDOW, LW_V52_LIFE_READ,
               LW_V52_LIFE_LOOK_AROUND, LW_V52_LIFE_WATCH_PET,
               LW_V52_LIFE_GOAL_COUNT } lw_v52_life_goal_t;
typedef struct {
    lw_v52_life_scene_t scene;
    lw_v52_life_weather_t weather;
    bool night;
    uint32_t day; /* YYYYMMDD or 0 when the date is untrusted */
} lw_v52_life_context_t;
typedef struct {
    uint32_t day;
    uint8_t speaker, story;
} lw_v52_life_entry_t;
typedef struct {
    lw_v52_life_goal_t goal;
    uint32_t remaining_ms;
    uint32_t random;
} lw_v52_life_actor_t;

enum {
    LW_V52_LIFE_CAPACITY = 16, LW_V52_LIFE_SAVE_SIZE = 12 + 6 * LW_V52_LIFE_CAPACITY + 4,
    LW_V52_LIFE_LINE_MS = 3800u, LW_V52_LIFE_GAP_MS = 450u,
    LW_V52_LIFE_STORIES = 12
};

typedef struct {
    lw_v52_life_actor_t actors[2];
    lw_v52_life_context_t context;
    lw_v52_life_entry_t diary[LW_V52_LIFE_CAPACITY]; /* newest first */
    uint32_t generation, next_talk_ms, line_ms, random;
    uint8_t count, slot, story, step, initiator, last_story;
    bool started, saved, writable, dirty;
} lw_v52_life_t;

typedef struct {
    const char *first, *response, *note[2];
} lw_v52_life_story_t;

static const lw_v52_life_story_t lw_v52_life_stories[LW_V52_LIFE_STORIES] = {
    {"窗边今天好亮。", "那就在这儿多坐一会。", {"客厅窗边很亮，我在那儿多坐了一会。", "今天在客厅窗边和对方坐了一会。"}},
    {"听，外面在下雨。", "屋里听起来比外面安静。", {"坐在客厅听了一阵雨声。", "没出去，在窗边和对方一起听雨。"}},
    {"窗外有雪花。", "坐这里也能看见。", {"在窗边看见了雪花。", "今天隔着窗陪对方看了一会雪。"}},
    {"外面的光变柔和了。", "在屋里待着也好。", {"天色很柔和，在屋里说了一会话。", "今天时间还早，在客厅坐了一会。"}},
    {"你看，墙上的叶子在动。", "坐这里刚好看得见。", {"在庭院看了一阵墙上的叶子。", "今天在庭院听对方说起墙上的叶子。"}},
    {"雨把石板的颜色变深了。", "我们就在这儿看一小会吧。", {"雨天看见庭院石板变深了。", "今天和对方在庭院看了一会雨。"}},
    {"雪落到石板上了。", "再待一小会，就回屋暖暖手。", {"今天在庭院看雪落在石板上。", "在雪里待了一小会，有点想回屋暖手。"}},
    {"今天院子里的光好柔。", "那就坐一会，再回屋。", {"今天在光线柔和的院子里坐了一会。", "在庭院里和对方一起坐了一会。"}},
    {"灯开着，屋里就不显得冷。", "今晚就慢慢过吧。", {"入夜以后，在客厅灯下坐了一会。", "客厅亮着灯，和对方说了一会话。"}},
    {"连窗外也安静下来了。", "我们以后也留一点时间坐坐吧。", {"夜里在窗边坐了一会。", "今晚客厅很安静，我想记住这里。"}},
    {"墙灯下的叶子颜色变了。", "入夜以后，院子像换了个样子。", {"晚上在庭院看了墙灯下的叶子。", "在灯下看院子，感觉和白天很不一样。"}},
    {"夜里这里比白天安静。", "刚好能听清你说话。", {"在安静的庭院和对方说了一会话。", "今晚在庭院听对方说了一会话。"}},
};

static inline uint32_t lw_v52_life_rand(uint32_t *seed)
{
    uint32_t x = *seed ? *seed : UINT32_C(0x68caef07);
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *seed = x;
}

static inline uint32_t lw_v52_life_le32(const uint8_t *bytes)
{
    return bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static inline void lw_v52_life_put32(uint8_t *bytes, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) bytes[i] = (uint8_t)(value >> (i * 8));
}

static inline bool lw_v52_life_valid_day(uint32_t day)
{
    return lw_date_valid((lw_date_t){(int)(day / 10000u), (int)(day / 100u % 100u),
                                    (int)(day % 100u)});
}

static inline const char *lw_v52_life_key(unsigned slot)
{
    return slot ? "lwlife_b" : "lwlife_a";
}

static inline bool lw_v52_life_decode(lw_v52_life_t *life, const uint8_t *b, unsigned slot)
{
    enum { END = LW_V52_LIFE_SAVE_SIZE - 4 };
    if (memcmp(b, "LWLD", 4) || b[4] != 1 || b[5] > LW_V52_LIFE_CAPACITY || b[6] || b[7] ||
        lw_crc32(b, END) != lw_v52_life_le32(b + END)) return false;
    for (unsigned i = 0; i < b[5]; ++i) {
        const uint8_t *e = b + 12 + 6 * i;
        if (!lw_v52_life_valid_day(lw_v52_life_le32(e)) || e[4] > 1 ||
            e[5] >= LW_V52_LIFE_STORIES) return false;
    }
    const uint32_t generation = lw_v52_life_le32(b + 8);
    const uint32_t distance = generation - life->generation;
    if (life->saved && (distance == 0 || distance >= UINT32_C(0x80000000))) return true;
    life->count = b[5];
    life->generation = generation;
    life->slot = (uint8_t)slot;
    life->saved = true;
    for (unsigned i = 0; i < life->count; ++i) {
        const uint8_t *e = b + 12 + 6 * i;
        life->diary[i] = (lw_v52_life_entry_t){lw_v52_life_le32(e), e[4], e[5]};
    }
    return true;
}

static inline void lw_v52_life_init(lw_v52_life_t *life, uint32_t seed)
{
    memset(life, 0, sizeof(*life));
    life->random = seed;
    life->actors[0].random = lw_v52_life_rand(&life->random);
    life->actors[1].random = lw_v52_life_rand(&life->random);
    life->last_story = UINT8_MAX;
    const lw_platform_t *platform = lw_platform_get();
    if (!platform || !platform->storage_read || !platform->storage_write) return;
    bool existing = false;
    for (unsigned i = 0; i < 2; ++i) {
        uint8_t b[LW_V52_LIFE_SAVE_SIZE + 1];
        size_t n = sizeof(b);
        if (!platform->storage_read(lw_v52_life_key(i), b, &n)) continue;
        existing = true;
        /* Never replace a diary created by a newer firmware version. */
        if (n >= 5 && !memcmp(b, "LWLD", 4) && b[4] > 1) return;
        if (n == LW_V52_LIFE_SAVE_SIZE) (void)lw_v52_life_decode(life, b, i);
    }
    life->writable = !existing || life->saved;
}

static inline bool lw_v52_life_flush(lw_v52_life_t *life)
{
    if (!life->dirty) return true;
    const lw_platform_t *platform = lw_platform_get();
    if (!life->writable || !platform || !platform->storage_write) return false;
    uint8_t b[LW_V52_LIFE_SAVE_SIZE] = {'L','W','L','D',1,life->count};
    const unsigned slot = life->saved ? 1u - life->slot : 0u;
    const uint32_t generation = life->generation + 1u;
    lw_v52_life_put32(b + 8, generation);
    for (unsigned i = 0; i < life->count; ++i) {
        const lw_v52_life_entry_t *e = &life->diary[i];
        uint8_t *dst = b + 12 + 6 * i;
        lw_v52_life_put32(dst, e->day);
        dst[4] = e->speaker;
        dst[5] = e->story;
    }
    lw_v52_life_put32(b + sizeof(b) - 4, lw_crc32(b, sizeof(b) - 4));
    if (!platform->storage_write(lw_v52_life_key(slot), b, sizeof(b))) return false;
    life->saved = true;
    life->slot = (uint8_t)slot;
    life->generation = generation;
    life->dirty = false;
    return true;
}

static inline const lw_v52_life_entry_t *lw_v52_life_diary_at(const lw_v52_life_t *life, unsigned index)
{
    return index < life->count ? &life->diary[index] : NULL;
}

static inline const char *lw_v52_life_diary_text(const lw_v52_life_entry_t *entry)
{
    return entry && entry->story < LW_V52_LIFE_STORIES && entry->speaker < 2 ?
        lw_v52_life_stories[entry->story].note[entry->speaker] : NULL;
}

static inline void lw_v52_life_record(lw_v52_life_t *life)
{
    /* At most one completed conversation (two independent notes) per day.
     * No RTC date = no durable event. Only conversations in the current
     * visible scene are considered; no unattended overnight catch-up. */
    const uint32_t day = life->context.day;
    if (!lw_v52_life_valid_day(day)) return;
    for (unsigned i = 0; i < life->count; ++i)
        if (life->diary[i].day == day) return;
    unsigned keep = life->count;
    if (keep > LW_V52_LIFE_CAPACITY - 2) keep = LW_V52_LIFE_CAPACITY - 2;
    memmove(life->diary + 2, life->diary, keep * sizeof(*life->diary));
    life->diary[0] = (lw_v52_life_entry_t){day, life->initiator, life->story};
    life->diary[1] = (lw_v52_life_entry_t){day, (uint8_t)(life->initiator ^ 1u), life->story};
    life->count = (uint8_t)(keep + 2);
    life->dirty = true;
    (void)lw_v52_life_flush(life);
}

static inline void lw_v52_life_select_goal(lw_v52_life_t *life, unsigned index)
{
    /* Actor 0 spends more time observing the surroundings; actor 1 spends
     * more time resting, and chooses reading when indoors. Goals suggest
     * poses/intent only; they do not imply that walk sprites exist. */
    static const lw_v52_life_goal_t agenda[2][2][5] = {
        {{LW_V52_LIFE_WINDOW,LW_V52_LIFE_REST,LW_V52_LIFE_WINDOW,LW_V52_LIFE_READ,LW_V52_LIFE_WINDOW},
         {LW_V52_LIFE_LOOK_AROUND,LW_V52_LIFE_WATCH_PET,LW_V52_LIFE_LOOK_AROUND,LW_V52_LIFE_REST,LW_V52_LIFE_LOOK_AROUND}},
        {{LW_V52_LIFE_READ,LW_V52_LIFE_REST,LW_V52_LIFE_READ,LW_V52_LIFE_WINDOW,LW_V52_LIFE_READ},
         {LW_V52_LIFE_REST,LW_V52_LIFE_WATCH_PET,LW_V52_LIFE_REST,LW_V52_LIFE_LOOK_AROUND,LW_V52_LIFE_REST}}
    };
    lw_v52_life_actor_t *actor = &life->actors[index];
    unsigned r = lw_v52_life_rand(&actor->random) % 5u;
    const unsigned scene = life->context.scene == LW_V52_LIFE_YARD;
    lw_v52_life_goal_t goal = agenda[index][scene][r];
    while (goal == actor->goal) {
        r = (r + 1u) % 5u;
        goal = agenda[index][scene][r];
    }
    actor->goal = goal;
    actor->remaining_ms = (index ? 19000u : 12000u) + lw_v52_life_rand(&actor->random) % 17000u;
}

static inline void lw_v52_life_nudge(lw_v52_life_t *life)
{
    if (life->started && !life->step) life->next_talk_ms = 0;
}

static inline void lw_v52_life_suspend(lw_v52_life_t *life)
{
    /* Called when page/overlay obscures both characters. No phantom diaries
     * for conversations a player cannot see. Individual agenda clocks pause. */
    life->step = 0;
    life->line_ms = 0;
    if (life->next_talk_ms < 5000u) life->next_talk_ms = 5000u;
}

static inline const char *lw_v52_life_dialogue(const lw_v52_life_t *life, unsigned *speaker)
{
    if (life->step != 1u && life->step != 3u) return NULL;
    if (speaker) *speaker = life->initiator ^ (life->step == 3u);
    const lw_v52_life_story_t *story = &lw_v52_life_stories[life->story];
    return life->step == 1u ? story->first : story->response;
}

static inline unsigned lw_v52_life_choose_story(lw_v52_life_t *life)
{
    const lw_v52_life_context_t *c = &life->context;
    const unsigned base = c->scene == LW_V52_LIFE_YARD ? 4u : 0u;
    /* Preserve rain/snow conversations at night instead of pretending the
     * scene is dry. Variation for clear/overcast nights comes from two topics. */
    if (c->weather == LW_V52_LIFE_RAIN) return base + 1u;
    if (c->weather == LW_V52_LIFE_SNOW) return base + 2u;
    if (c->night) {
        const unsigned first = base ? 10u : 8u;
        if (life->last_story == first || life->last_story == first + 1u)
            return first + (life->last_story == first);
        return first + lw_v52_life_rand(&life->random) % 2u;
    }
    return base + (c->weather == LW_V52_LIFE_OTHER ? 3u : 0u);
}

static inline void lw_v52_life_tick(lw_v52_life_t *life, uint32_t dt_ms, lw_v52_life_context_t context)
{
    if (!life->started || life->context.scene != context.scene) {
        life->context = context;
        life->started = true;
        lw_v52_life_select_goal(life, 0);
        lw_v52_life_select_goal(life, 1);
        life->step = 0;
        life->next_talk_ms = 9000u + lw_v52_life_rand(&life->random) % 5000u;
    } else if (life->context.weather != context.weather || life->context.night != context.night ||
               life->context.day != context.day) {
        lw_v52_life_suspend(life);
        if (life->context.day != context.day) life->last_story = UINT8_MAX;
    }
    life->context = context;
    /* Ignore multi-second stalls; keep each spoken line visible for its full
     * turn rather than playing unseen catch-up and writing a phantom diary. */
    if (dt_ms > 1000u) dt_ms = 1000u;
    for (unsigned i = 0; i < 2; ++i) {
        if (life->actors[i].remaining_ms <= dt_ms) lw_v52_life_select_goal(life, i);
        else life->actors[i].remaining_ms -= dt_ms;
    }
    if (life->step) {
        if (life->line_ms > dt_ms) { life->line_ms -= dt_ms; return; }
        if (life->step == 3u) {
            lw_v52_life_record(life);
            life->step = 0;
            life->next_talk_ms = 50000u + lw_v52_life_rand(&life->random) % 40000u;
        } else {
            ++life->step;
            life->line_ms = life->step == 2u ? LW_V52_LIFE_GAP_MS : LW_V52_LIFE_LINE_MS;
        }
        return;
    }
    if (life->next_talk_ms > dt_ms) { life->next_talk_ms -= dt_ms; return; }
    life->story = (uint8_t)lw_v52_life_choose_story(life);
    if (life->story == life->last_story && life->next_talk_ms != 0) {
        /* Don't have the pair automatically repeat the same exchange on a
         * static scene; a new context or a user nudge can wake the dialogue. */
        life->next_talk_ms = 30000;
        return;
    }
    life->last_story = life->story;
    life->initiator ^= 1u;
    life->step = 1;
    life->line_ms = LW_V52_LIFE_LINE_MS;
}
