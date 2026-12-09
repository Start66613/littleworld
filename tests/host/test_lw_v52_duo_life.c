/* Offline companion behavior, diary, and crash recovery. SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include "lw_v52_duo_life.h"

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "%d: %s\n", __LINE__, #expr); exit(1); } } while (0)

static struct { uint8_t b[LW_V52_LIFE_SAVE_SIZE]; size_t len; } slots[2];
static bool lose_write;
static unsigned writes;

static unsigned slot_index(const char *key)
{
    CHECK(!strcmp(key, "lwlife_a") || !strcmp(key, "lwlife_b"));
    return key[7] == 'b' ? 1u : 0u;
}

static bool read_storage(const char *key, void *dst, size_t *len)
{
    const unsigned slot = slot_index(key);
    if (!slots[slot].len || *len < slots[slot].len) return false;
    *len = slots[slot].len;
    memcpy(dst, slots[slot].b, *len);
    return true;
}

static bool write_storage(const char *key, const void *data, size_t len)
{
    const unsigned slot = slot_index(key);
    CHECK(len == sizeof(slots[slot].b));
    ++writes;
    slots[slot].len = lose_write ? len / 2u : len;
    memcpy(slots[slot].b, data, slots[slot].len);
    return !lose_write;
}

static void play(lw_v52_life_t *life, lw_v52_life_context_t c)
{
    lw_v52_life_tick(life, 0, c);
    CHECK(lw_v52_life_dialogue(life, NULL) == NULL);
    lw_v52_life_nudge(life);
    lw_v52_life_tick(life, 0, c);
    unsigned first = 3, second = 3;
    CHECK(lw_v52_life_dialogue(life, &first) != NULL && first <= 1u);
    lw_v52_life_tick(life, 60000, c);
    CHECK(lw_v52_life_dialogue(life, NULL) && life->line_ms == LW_V52_LIFE_LINE_MS - 1000u);
    for (unsigned i = 0; i < 3; ++i) lw_v52_life_tick(life, 1000, c);
    CHECK(lw_v52_life_dialogue(life, NULL) == NULL);
    lw_v52_life_tick(life, LW_V52_LIFE_GAP_MS, c);
    CHECK(lw_v52_life_dialogue(life, &second) != NULL && first + second == 1u);
    for (unsigned i = 0; i < 4; ++i) lw_v52_life_tick(life, 1000, c);
    CHECK(lw_v52_life_dialogue(life, NULL) == NULL);
}

int main(void)
{
    static const lw_platform_t mock = {.storage_read = read_storage, .storage_write = write_storage};
    lw_platform_set(&mock);
    lw_v52_life_t life, reloaded;
    lw_v52_life_context_t context = {LW_V52_LIFE_ROOM, LW_V52_LIFE_RAIN, false, 0};
    lw_v52_life_init(&life, 123);
    play(&life, context);
    CHECK(life.count == 0 && writes == 0);
    context.day = 20261209;
    play(&life, context);
    CHECK(life.count == 2 && writes == 1);
    const lw_v52_life_entry_t *note = lw_v52_life_diary_at(&life, 0);
    CHECK(note && note->day == context.day && note->story == 1 && lw_v52_life_diary_text(note));
    CHECK(lw_v52_life_diary_at(&life, 2) == NULL);
    play(&life, context);
    CHECK(life.count == 2 && writes == 1);

    context.day++;
    context.scene = LW_V52_LIFE_YARD;
    context.weather = LW_V52_LIFE_SNOW;
    context.night = true;
    lw_v52_life_tick(&life, 0, context);
    lw_v52_life_nudge(&life);
    lw_v52_life_tick(&life, 0, context);
    lw_v52_life_suspend(&life);
    CHECK(lw_v52_life_dialogue(&life, NULL) == NULL && writes == 1);
    lose_write = true;
    play(&life, context);
    CHECK(writes == 2 && life.dirty && life.count == 4 && life.diary[0].story == 6);
    lw_v52_life_init(&reloaded, 70);
    CHECK(reloaded.count == 2 && reloaded.writable && reloaded.diary[0].day == 20261209);
    lose_write = false;
    CHECK(lw_v52_life_flush(&life) && !life.dirty);
    lw_v52_life_init(&reloaded, 70);
    CHECK(reloaded.count == 4 && reloaded.diary[0].day == 20261210);
    slots[1].b[16] ^= 1u; /* full length but corrupt */
    lw_v52_life_init(&reloaded, 70);
    CHECK(reloaded.count == 2 && reloaded.diary[0].day == 20261209);
    slots[1].b[4] = 2;
    lw_v52_life_init(&reloaded, 70);
    CHECK(reloaded.count == 2 && !reloaded.writable);
    CHECK(!lw_v52_life_valid_day(20260229) && lw_v52_life_valid_day(20280229));

    for (unsigned day = 11u; day <= 25u; ++day) {
        context.day = 20261200u + day;
        play(&life, context);
    }
    CHECK(life.count == LW_V52_LIFE_CAPACITY && life.diary[0].day == 20261225);
    CHECK(life.diary[LW_V52_LIFE_CAPACITY - 1u].day == 20261218);

    /* Each agenda has its own clock; changing the first due time cannot move
     * the second actor and both stay inside their contextual goal set. */
    life.actors[0].remaining_ms = 1;
    life.actors[1].remaining_ms = 9999;
    const lw_v52_life_goal_t first_goal = life.actors[0].goal, second_goal = life.actors[1].goal;
    lw_v52_life_tick(&life, 8, context);
    CHECK(life.actors[0].goal != first_goal);
    CHECK(life.actors[1].goal == second_goal && life.actors[1].remaining_ms == 9991u);
    puts("offline life goals, dialogue timing and diary recovery passed");
    return 0;
}
