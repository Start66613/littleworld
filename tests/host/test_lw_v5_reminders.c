/* Reminder scheduling and persistence. SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lw/lw_platform.h"
#include "lw_v5_reminders.h"

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #test); exit(1); } } while (0)

typedef struct { unsigned char data[2048]; size_t size; } slot_t;
static slot_t s_slots[2];
static bool s_fail_writes;
static unsigned s_writes;

static slot_t *slot(const char *key)
{
    if (strcmp(key, "lwv5rem_a") == 0) return &s_slots[0];
    CHECK(strcmp(key, "lwv5rem_b") == 0);
    return &s_slots[1];
}

static bool read_slot(const char *key, void *out, size_t *size)
{
    slot_t *record = slot(key);
    if (record->size == 0 || record->size > *size) return false;
    *size = record->size;
    memcpy(out, record->data, *size);
    return true;
}

static bool write_slot(const char *key, const void *data, size_t size)
{
    slot_t *record = slot(key);
    CHECK(size <= sizeof(record->data));
    ++s_writes;
    if (s_fail_writes) {
        record->size = size / 2u;
        memcpy(record->data, data, record->size);
        return false;
    }
    record->size = size;
    memcpy(record->data, data, size);
    return true;
}

static void reset(lw_v5_reminders_t *model)
{
    static const lw_platform_t platform = {.storage_read = read_slot, .storage_write = write_slot};
    lw_platform_set(&platform);
    memset(s_slots, 0, sizeof(s_slots));
    s_fail_writes = false;
    s_writes = 0;
    lw_v5_reminders_load(model);
}

static uint32_t at(int day, unsigned hour, unsigned minute)
{
    return lw_v5_reminder_minute((lw_date_t){2026, 11, day}, hour, minute);
}

static lw_v5_reminder_spec_t reminder(const char *title, uint32_t starts, bool daily)
{
    lw_v5_reminder_spec_t spec = {.starts_at = starts, .daily = daily};
    snprintf(spec.title, sizeof(spec.title), "%s", title);
    return spec;
}

static bool active(const lw_v5_reminders_t *model, uint32_t id)
{
    const lw_v5_reminder_t *item = lw_v5_reminders_active(model);
    return id == 0 ? item == NULL : item != NULL && item->id == id;
}

static void once_and_snooze(void)
{
    lw_v5_reminders_t model;
    reset(&model);
    lw_v5_reminder_spec_t spec = reminder("喝水", at(28, 23, 59), false);
    CHECK(lw_v5_reminders_save(&model, 0, &spec));
    lw_v5_reminders_poll(&model, at(28, 23, 58), 59);
    CHECK(active(&model, 0));
    uint32_t next;
    CHECK(lw_v5_reminders_next(&model, &next)->id == 1 && next == at(28, 23, 59));
    lw_v5_reminders_poll(&model, at(28, 23, 59), 37);
    CHECK(active(&model, 1));
    CHECK(lw_v5_reminders_resolve(&model, 1, true));
    CHECK(active(&model, 0));
    CHECK(model.items[0].snoozed_until == at(29, 0, 4));
    CHECK(model.items[0].snooze_second == 37);

    lw_v5_reminders_load(&model);
    CHECK(model.count == 1 && strcmp(model.items[0].spec.title, "喝水") == 0);
    lw_v5_reminders_poll(&model, LW_V5_REMINDER_NONE, 0);
    CHECK(active(&model, 0));
    lw_v5_reminders_poll(&model, at(28, 23, 59), 50);
    CHECK(active(&model, 0));
    lw_v5_reminders_poll(&model, at(29, 0, 4), 36);
    CHECK(active(&model, 0));
    lw_v5_reminders_poll(&model, at(29, 0, 4), 37);
    CHECK(active(&model, 1));
    lw_v5_reminders_poll(&model, at(29, 0, 4), 35);
    CHECK(active(&model, 0));
    lw_v5_reminders_poll(&model, at(29, 0, 4), 50);
    CHECK(active(&model, 1));
    CHECK(lw_v5_reminders_resolve(&model, 1, false));
    lw_v5_reminders_load(&model);
    lw_v5_reminders_poll(&model, at(28, 23, 59), 0);
    CHECK(active(&model, 0));
    lw_v5_reminders_poll(&model, at(29, 0, 4), 55);
    CHECK(active(&model, 0) && lw_v5_reminders_next(&model, &next) == NULL);
    CHECK(s_writes == 3); /* creation, snooze and confirmation */
}

static void repeat_and_time_corrections(void)
{
    lw_v5_reminders_t model;
    reset(&model);
    lw_v5_reminder_spec_t spec = reminder("睡觉", at(25, 22, 30), true);
    CHECK(lw_v5_reminders_save(&model, 0, &spec));
    lw_v5_reminders_poll(&model, at(25, 22, 30), 0);
    CHECK(active(&model, 1));
    CHECK(lw_v5_reminders_resolve(&model, 1, false));
    lw_v5_reminders_poll(&model, at(25, 22, 29), 0);
    lw_v5_reminders_poll(&model, at(25, 22, 30), 0);
    CHECK(active(&model, 0));
    lw_v5_reminders_poll(&model, at(26, 22, 30), 0);
    CHECK(active(&model, 1));
    CHECK(lw_v5_reminders_resolve(&model, 1, false));

    lw_v5_reminders_load(&model);
    lw_v5_reminders_poll(&model, at(25, 22, 30), 0);
    CHECK(active(&model, 0));
    uint32_t next;
    CHECK(lw_v5_reminders_next(&model, &next)->id == 1 && next == at(27, 22, 30));
    lw_v5_reminders_poll(&model, at(28, 22, 38), 0);
    CHECK(active(&model, 1) && model.items[0].alert_at == at(28, 22, 30));
    CHECK(lw_v5_reminders_resolve(&model, 1, false));
    lw_v5_reminders_poll(&model, at(29, 22, 46), 0);
    CHECK(active(&model, 0));
    CHECK(lw_v5_reminders_next(&model, &next)->id == 1 && next == at(30, 22, 30));
}

static void catch_up_and_queue(void)
{
    lw_v5_reminders_t model;
    reset(&model);
    /* A cardless first boot leaves no durable default-import marker. */
    CHECK(!lw_v5_reminders_seed(&model, NULL, 0) && s_writes == 0);
    lw_v5_reminders_load(&model);
    CHECK(model.writable && !model.stored);
    const lw_v5_reminder_spec_t defaults[] = {
        reminder("甲", at(28, 20, 2), false), reminder("乙", at(28, 20, 0), false),
        reminder("丙", at(28, 20, 2), true), reminder("丁", at(28, 19, 0), false),
    };
    CHECK(lw_v5_reminders_seed(&model, defaults, 4));
    CHECK(!lw_v5_reminders_seed(&model, defaults, 4));
    lw_v5_reminders_load(&model);
    CHECK(model.count == 4);
    lw_v5_reminders_poll(&model, LW_V5_REMINDER_NONE, 0);
    CHECK(active(&model, 0));
    lw_v5_reminders_poll(&model, at(28, 20, 3), 0);
    CHECK(active(&model, 2));
    lw_v5_reminders_poll(&model, LW_V5_REMINDER_NONE, 0);
    CHECK(active(&model, 0));
    CHECK(!lw_v5_reminders_resolve(&model, 2, false));
    lw_v5_reminders_poll(&model, at(28, 20, 3), 0);
    CHECK(active(&model, 2));
    CHECK(lw_v5_reminders_resolve(&model, 2, false));
    CHECK(active(&model, 1));
    CHECK(lw_v5_reminders_resolve(&model, 1, false));
    CHECK(active(&model, 3));
    CHECK(lw_v5_reminders_resolve(&model, 3, false));
    CHECK(active(&model, 0));
    lw_v5_reminders_load(&model);
    lw_v5_reminders_poll(&model, at(28, 20, 20), 0);
    CHECK(active(&model, 0));
}

static void editing_and_storage_failures(void)
{
    lw_v5_reminders_t model;
    reset(&model);
    lw_v5_reminders_poll(&model, at(28, 8, 0), 10);
    lw_v5_reminder_spec_t spec = reminder("阅读", at(28, 8, 0), false);
    CHECK(lw_v5_reminders_save(&model, 0, &spec));
    CHECK(active(&model, 1));
    s_fail_writes = true;
    CHECK(!lw_v5_reminders_resolve(&model, 1, false) && active(&model, 1));
    CHECK(!lw_v5_reminders_remove(&model, 1) && model.count == 1);
    spec = reminder("运动", at(28, 9, 0), true);
    CHECK(!lw_v5_reminders_save(&model, 1, &spec));
    CHECK(strcmp(model.items[0].spec.title, "阅读") == 0);
    lw_v5_reminders_load(&model);
    CHECK(model.writable && model.count == 1 && model.generation == 1);
    s_fail_writes = false;
    lw_v5_reminders_poll(&model, at(28, 8, 0), 10);
    CHECK(lw_v5_reminders_resolve(&model, 1, false));
    lw_v5_reminder_spec_t renamed = reminder("书", at(28, 8, 0), false);
    CHECK(lw_v5_reminders_save(&model, 1, &renamed));
    CHECK(active(&model, 0) && strcmp(model.items[0].spec.title, "书") == 0);
    CHECK(lw_v5_reminders_save(&model, 1, &spec));
    lw_v5_reminders_poll(&model, at(28, 9, 0), 0);
    CHECK(active(&model, 1));
    CHECK(lw_v5_reminders_remove(&model, 1) && model.count == 0);
    lw_v5_reminders_load(&model);
    CHECK(model.stored && model.count == 0 && !lw_v5_reminders_seed(&model, &spec, 1));
}

static void untimed_todos_and_desktop_completion(void)
{
    lw_v5_reminders_t model;
    reset(&model);
    const lw_v5_reminder_spec_t defaults[] = {
        {.title = "读一页书", .undated = true},
        reminder("出门", at(28, 8, 0), false),
        reminder("喝水", at(28, 9, 0), true),
    };
    CHECK(lw_v5_reminders_seed(&model, defaults, 3));
    uint32_t due;
    CHECK(lw_v5_reminder_pending(&model, &model.items[0], &due) && due == LW_V5_REMINDER_NONE);
    CHECK(!lw_v5_reminder_pending(&model, &model.items[1], &due));
    CHECK(!lw_v5_reminders_complete(&model, 2));
    CHECK(active(&model, 0) && lw_v5_reminders_next(&model, &due) == NULL);

    s_fail_writes = true;
    CHECK(!lw_v5_reminders_complete(&model, 1));
    CHECK(lw_v5_reminder_pending(&model, &model.items[0], &due));
    s_fail_writes = false;
    CHECK(lw_v5_reminders_complete(&model, 1));
    CHECK(!lw_v5_reminders_complete(&model, 1));
    lw_v5_reminders_load(&model);
    CHECK(model.count == 3 && model.items[0].spec.undated);
    CHECK(!lw_v5_reminder_pending(&model, &model.items[0], &due));
    CHECK(model.items[0].handled_at == 0 && active(&model, 0));

    lw_v5_reminders_poll(&model, at(28, 7, 58), 0);
    CHECK(lw_v5_reminders_complete(&model, 2));
    CHECK(lw_v5_reminders_complete(&model, 3));
    CHECK(lw_v5_reminder_pending(&model, &model.items[2], &due) && due == at(29, 9, 0));
    lw_v5_reminders_poll(&model, at(28, 9, 0), 0);
    CHECK(active(&model, 0) && !lw_v5_reminder_pending(&model, &model.items[1], &due));
    CHECK(lw_v5_reminders_save(&model, 2, &defaults[0]));
    CHECK(lw_v5_reminder_pending(&model, &model.items[1], &due) && due == LW_V5_REMINDER_NONE);
    const lw_v5_reminder_spec_t retimed = reminder("出门", at(29, 7, 0), false);
    CHECK(lw_v5_reminders_save(&model, 2, &retimed));
    CHECK(lw_v5_reminder_pending(&model, &model.items[1], &due) && due == at(29, 7, 0));
}

static void previous_save_version(void)
{
    lw_v5_reminders_t model;
    reset(&model);
    const lw_v5_reminder_spec_t saved = reminder("看书", at(28, 9, 0), true);
    CHECK(lw_v5_reminders_save(&model, 0, &saved));
    /* Timed records kept the V5.0 layout. Recreate its header and checksum
     * so this test exercises loading an actual version-one record. */
    slot_t *record = &s_slots[model.slot];
    record->data[4] = 1;
    uint32_t checksum = UINT32_C(2166136261);
    for (size_t i = 0; i < record->size - 4u; ++i) {
        checksum = (checksum ^ record->data[i]) * UINT32_C(16777619);
    }
    for (unsigned i = 0; i < 4u; ++i) {
        record->data[record->size - 4u + i] = (unsigned char)(checksum >> (8u * i));
    }
    lw_v5_reminders_load(&model);
    CHECK(model.stored && model.writable && model.count == 1);
    CHECK(model.items[0].spec.daily && !model.items[0].spec.undated);
    lw_v5_reminders_poll(&model, at(28, 9, 0), 0);
    CHECK(active(&model, 1));
    CHECK(lw_v5_reminders_complete(&model, 1));
    CHECK(s_slots[model.slot].data[4] == 2);
}

static void bounds_and_corruption(void)
{
    lw_v5_reminders_t model;
    reset(&model);
    CHECK(lw_v5_reminder_minute((lw_date_t){2026, 2, 29}, 12, 0) == LW_V5_REMINDER_NONE);
    CHECK(lw_v5_reminder_minute((lw_date_t){2024, 2, 29}, 24, 0) == LW_V5_REMINDER_NONE);
    lw_v5_reminder_spec_t spec = reminder("   ", at(28, 5, 0), false);
    CHECK(!lw_v5_reminders_save(&model, 0, &spec));
    spec = reminder("\xc0\x80", at(28, 5, 0), false);
    CHECK(!lw_v5_reminders_save(&model, 0, &spec));
    spec = reminder("A\nB", at(28, 5, 0), false);
    CHECK(!lw_v5_reminders_save(&model, 0, &spec));
    memset(spec.title, 'A', sizeof(spec.title));
    CHECK(!lw_v5_reminders_save(&model, 0, &spec));
    for (unsigned i = 0; i < 31; ++i) memcpy(spec.title + i * 3u, "日", 3);
    memcpy(spec.title + 93, "OK", 3);
    for (unsigned i = 0; i < LW_V5_REMINDER_MAX; ++i) CHECK(lw_v5_reminders_save(&model, 0, &spec));
    CHECK(!lw_v5_reminders_save(&model, 0, &spec));
    lw_v5_reminders_load(&model);
    CHECK(model.count == LW_V5_REMINDER_MAX);
    s_slots[model.slot].data[25] ^= 1u;
    lw_v5_reminders_load(&model);
    CHECK(model.count == LW_V5_REMINDER_MAX - 1u);
    s_slots[model.slot].data[25] ^= 1u;
    lw_v5_reminders_load(&model);
    CHECK(model.count == 0 && !model.writable && !lw_v5_reminders_save(&model, 0, &spec));
}

int main(void)
{
    once_and_snooze();
    repeat_and_time_corrections();
    catch_up_and_queue();
    editing_and_storage_failures();
    untimed_todos_and_desktop_completion();
    previous_save_version();
    bounds_and_corruption();
    puts("Reminders: midnight, exact snooze, daily and one-shot, clock corrections, queue, untimed todos, completion, V5.0 saves and corruption passed");
    return 0;
}
