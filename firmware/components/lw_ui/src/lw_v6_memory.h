/* Verified experiences, not model transcripts. Wire-sized fields in the
 * persistent part are shared by the little-endian host and ESP32-P4.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v6_library.h"
#include "lw_v6_provider.h"
#include "lw_v6_rooms_geometry.h"
#include "lw_v6_rooms_kitchen.h"

enum {
    LW_LIFE_ROLES = 2, LW_LIFE_HOT = 32, LW_LIFE_DAILY = 12,
    LW_LIFE_HISTORY = 8, LW_LIFE_KNOWLEDGE = 6, LW_LIFE_BOOKS = 128,
    LW_LIFE_DIARY_BYTES = 912, LW_LIFE_SNIPPET = 80,
    LW_LIFE_NEEDS_SCALE = 100,
    LW_LIFE_NO_ACTOR = 255,
    LW_LIFE_SHARED = 3,
    LW_LIFE_UNTRUSTED_DAY = 1
};
enum {
    LW_RECEIPT_DRAWN = 1,       /* final frame on native display */
    LW_RECEIPT_BACKGROUND = 2,  /* room not on camera */
    LW_RECEIPT_EXPERIMENT = 4,  /* deliberately accelerated, isolated root */
    LW_RECEIPT_BODY = 8,
    LW_RECEIPT_TOGETHER = 16,
    LW_RECEIPT_WITH_MODEL = 32,
    LW_RECEIPT_RECALL = 64,
    LW_RECEIPT_LOCAL_SKY = 128
};
enum {
    LW_LIFE_CLEAR, LW_LIFE_CLOUDY, LW_LIFE_RAIN, LW_LIFE_STORM,
    LW_LIFE_SNOW, LW_LIFE_UNKNOWN, LW_LIFE_OVERCAST
};
typedef enum {
    LW_LIFE_SEAT_NONE, LW_LIFE_SOFA, LW_LIFE_BENCH, LW_LIFE_CHAIR
} lw_life_seat_t;
typedef enum {
    LW_LIFE_GOAL_EXPLORE, LW_LIFE_GOAL_READ, LW_LIFE_GOAL_TOGETHER,
    LW_LIFE_GOAL_EAT, LW_LIFE_GOAL_RECOVER
} lw_life_goal_t;

typedef struct {
    uint32_t id, day, world_s, began_s;
    uint32_t cause, book, edition, page, page_crc, begin, end;
    uint16_t minute, interest_version;
    int16_t x, y;
    uint8_t actor, witnesses, action, target, room, weather, flags, source;
    uint8_t topic, reason, provider, detail;
    char title[72], excerpt[LW_LIFE_SNIPPET];
} lw_life_event_t;

typedef struct {
    uint32_t day;
    uint32_t evidence[LW_LIFE_DAILY];
    uint8_t actor, count;
    uint16_t bytes;
    char text[LW_LIFE_DIARY_BYTES];
} lw_life_diary_t;

typedef struct {
    uint32_t book, revision, next_page;
} lw_life_bookmark_t;

typedef struct {
    uint32_t first_day, last_day, first_book, other_book;
    uint32_t evidence[3], first_source, other_source;
    uint16_t days, count;
} lw_life_support_t;

typedef struct {
    uint32_t day, at, evidence[3];
    uint16_t version;
    uint8_t topic, from, to, undo;
    uint16_t previous;
} lw_life_change_t;

typedef struct {
    uint32_t id, day, book, edition, page, page_crc;
    uint8_t topic, source, cues, shelf_row;
    char title[72], excerpt[LW_LIFE_SNIPPET], slug[48];
} lw_life_knowledge_t;

typedef struct {
    uint32_t rng, last_action_s[LW_V6_ADVICE_ACTION_COUNT];
    uint32_t last_event, last_shared, last_meal, last_rest, last_growth_day;
    uint32_t daily_mask, total, meals, walks, pages, observations;
    uint16_t energy, hunger, comfort, mood;
    uint16_t affinity, cat_affinity, dog_affinity, version;
    uint16_t practice[LW_V6_ADVICE_ACTION_COUNT];
    int16_t x, y;
    uint8_t actor, room, seat, outfit, last_action, previous_action, goal, daily_count;
    uint8_t interest[LW_V6_TOPIC_COUNT], knowledge_count;
    uint8_t history_count, knowledge_head, muted, initial_interest[LW_V6_TOPIC_COUNT];
    uint32_t interpretation_event;
    char interpretation[LW_V6_PROVIDER_REFLECTION_BYTES + 1];
    lw_life_support_t support[LW_V6_TOPIC_COUNT];
    lw_life_change_t history[LW_LIFE_HISTORY];
    lw_life_knowledge_t known[LW_LIFE_KNOWLEDGE];
    lw_life_bookmark_t progress[LW_LIFE_BOOKS];
    lw_life_event_t daily[LW_LIFE_DAILY];
    lw_life_diary_t diary;
} lw_life_person_t;

/* No pointers, compiler-sized enums, network settings, or raw conversation.
 * The kitchen, not either resident, owns servings and cooking deadlines. */
typedef struct {
    uint32_t generation, sequence, day, world_s, last_needs_s, last_save_s;
    uint32_t journals, next_due_s, change_serial;
    uint16_t minute;
    uint8_t sky, daylight, dusk, lamps, shared_flags, schema;
    lw_v6_kitchen_t kitchen;
    lw_life_person_t people[LW_LIFE_ROLES];
    lw_life_event_t recent[LW_LIFE_HOT];
} lw_life_state_t;

enum { LW_LIFE_CUE_PLANT = 1, LW_LIFE_CUE_SKY = 2, LW_LIFE_CUE_PET = 4, LW_LIFE_CUE_FOOD = 8 };

void lw_life_init_state(lw_life_state_t *s, uint32_t seed);
bool lw_life_valid_state(const lw_life_state_t *s);
bool lw_life_valid_day(uint32_t day);
bool lw_life_new_day(lw_life_state_t *s, uint32_t day);
void lw_life_needs(lw_life_state_t *s);
const lw_life_event_t *lw_life_event(const lw_life_state_t *s, uint32_t id);
const lw_life_knowledge_t *lw_life_recall(const lw_life_person_t *person, unsigned cues);
const lw_life_change_t *lw_life_last_change(const lw_life_person_t *person);
bool lw_life_rollback(lw_life_state_t *s, unsigned actor, uint16_t expected_version);
/* Never call on intent selection. Accepted only from the executor with a
 * bound actor, an unchanged completed page (when applicable), and receipt. */
bool lw_life_record(lw_life_state_t *s, lw_life_event_t *event,
                    const lw_v6_library_entry_t *book, const lw_v6_library_page_t *body);
void lw_life_diary(const lw_life_state_t *s, unsigned actor, lw_life_diary_t *out);
const char *lw_life_passage(const lw_v6_library_page_t *page);
void lw_life_utf8(char *out, size_t size, const char *text, size_t max_bytes);
const char *lw_life_room_name(unsigned room);
const char *lw_life_action_name(unsigned action);
const char *lw_life_sky_name(unsigned sky);
const char *lw_life_motive_name(unsigned reason);
