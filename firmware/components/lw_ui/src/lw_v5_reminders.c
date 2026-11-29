/* Desktop reminder schedule and save format. SPDX-License-Identifier: MIT */
#include "lw_v5_reminders.h"

#include <stdlib.h>
#include <string.h>

#include "lw/lw_platform.h"
#include "lw_content.h"

#define MINUTES_PER_DAY 1440u
#define SAVE_VERSION 2u
#define SAVE_HEADER 16u
#define SAVE_ITEM (17u + LW_V5_REMINDER_TITLE_BYTES)
#define SAVE_TRAILER 4u
#define SAVE_CAPACITY (SAVE_HEADER + LW_V5_REMINDER_MAX * SAVE_ITEM + SAVE_TRAILER)
#define FLAG_DAILY UINT32_C(0x80000000)
#define FLAG_UNDATED UINT32_C(0x40000000)
#define AT_MASK UINT32_C(0x3fffffff)

/* Alternate slots so an interrupted host write leaves a complete snapshot.
 * An ESP NVS write is also committed by the existing platform adapter. */
static const char *const save_keys[] = {"lwv5rem_a", "lwv5rem_b"};

uint32_t lw_v5_reminder_minute(lw_date_t date, unsigned hour, unsigned minute)
{
    if (!lw_date_valid(date) || hour >= 24u || minute >= 60u) return LW_V5_REMINDER_NONE;
    return (uint32_t)lw_days_from_civil(date.year, date.month, date.day) * MINUTES_PER_DAY + hour * 60u + minute;
}

static bool minute_valid(uint32_t at)
{
    return at <= lw_v5_reminder_minute((lw_date_t){2200, 12, 31}, 23, 59);
}

bool lw_v5_reminder_split(uint32_t at, lw_date_t *date, unsigned *hour, unsigned *minute)
{
    if (!minute_valid(at)) return false;
    lw_civil_from_days((int)(at / MINUTES_PER_DAY), date);
    *hour = at % MINUTES_PER_DAY / 60u;
    *minute = at % 60u;
    return true;
}

static bool spec_valid(const lw_v5_reminder_spec_t *spec)
{
    const char *end = memchr(spec->title, 0, sizeof(spec->title));
    if (end == NULL || end == spec->title ||
        (spec->undated ? spec->daily || spec->starts_at != 0 : !minute_valid(spec->starts_at))) return false;
    bool visible = false;
    for (const char *p = spec->title; p < end; ++p) {
        const unsigned char character = (unsigned char)*p;
        if (character < ' ' || character == 127u) return false;
        if (character != ' ') visible = true;
    }
    return visible && lw_content_utf8_valid(spec->title, (size_t)(end - spec->title));
}

static void put_u32(uint8_t *dst, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) dst[i] = (uint8_t)(value >> (i * 8u));
}

static uint32_t get_u32(const uint8_t *src)
{
    return (uint32_t)src[0] | ((uint32_t)src[1] << 8u) |
           ((uint32_t)src[2] << 16u) | ((uint32_t)src[3] << 24u);
}

static uint32_t checksum(const uint8_t *bytes, size_t length)
{
    uint32_t hash = UINT32_C(2166136261);
    for (size_t i = 0; i < length; ++i) hash = (hash ^ bytes[i]) * UINT32_C(16777619);
    return hash;
}

static size_t encode(const lw_v5_reminders_t *model, uint32_t generation, uint8_t *bytes)
{
    memcpy(bytes, "LWR5", 4);
    bytes[4] = SAVE_VERSION;
    bytes[5] = (uint8_t)model->count;
    put_u32(bytes + 8, generation);
    put_u32(bytes + 12, model->next_id);
    for (unsigned i = 0; i < model->count; ++i) {
        const lw_v5_reminder_t *item = &model->items[i];
        uint8_t *record = bytes + SAVE_HEADER + i * SAVE_ITEM;
        put_u32(record, item->id);
        put_u32(record + 4, item->spec.starts_at | (item->spec.daily ? FLAG_DAILY : 0) |
                (item->spec.undated ? FLAG_UNDATED : 0));
        put_u32(record + 8, item->handled_at);
        put_u32(record + 12, item->snoozed_until);
        record[16] = (uint8_t)item->snooze_second;
        memcpy(record + 17, item->spec.title, strlen(item->spec.title));
    }
    const size_t length = SAVE_HEADER + model->count * SAVE_ITEM;
    put_u32(bytes + length, checksum(bytes, length));
    return length + SAVE_TRAILER;
}

static bool decode(lw_v5_reminders_t *model, const uint8_t *bytes, size_t length)
{
    if (length < SAVE_HEADER + SAVE_TRAILER || memcmp(bytes, "LWR5", 4) != 0 ||
        (bytes[4] != 1u && bytes[4] != SAVE_VERSION) || bytes[5] > LW_V5_REMINDER_MAX || bytes[6] || bytes[7]) return false;
    unsigned count = bytes[5];
    if (length != SAVE_HEADER + count * SAVE_ITEM + SAVE_TRAILER ||
        get_u32(bytes + length - SAVE_TRAILER) != checksum(bytes, length - SAVE_TRAILER)) return false;

    uint32_t previous_id = 0;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *record = bytes + SAVE_HEADER + i * SAVE_ITEM;
        lw_v5_reminder_t *item = &model->items[i];
        item->id = get_u32(record);
        const uint32_t starts = get_u32(record + 4);
        item->spec.starts_at = starts & AT_MASK;
        item->spec.daily = (starts & FLAG_DAILY) != 0;
        item->spec.undated = (starts & FLAG_UNDATED) != 0;
        if (item->spec.undated && bytes[4] == 1u) return false;
        memcpy(item->spec.title, record + 17, sizeof(item->spec.title));
        item->handled_at = get_u32(record + 8);
        item->snoozed_until = get_u32(record + 12);
        item->snooze_second = record[16];
        item->alert_at = LW_V5_REMINDER_NONE;
        if (item->id <= previous_id || !spec_valid(&item->spec)) return false;
        if (item->handled_at != LW_V5_REMINDER_NONE &&
            (!minute_valid(item->handled_at) || item->handled_at < item->spec.starts_at ||
             (item->spec.daily ? (item->handled_at - item->spec.starts_at) % MINUTES_PER_DAY != 0
                               : item->handled_at != item->spec.starts_at))) return false;
        if (item->snooze_second >= 60u ||
            (item->snoozed_until != LW_V5_REMINDER_NONE && !minute_valid(item->snoozed_until))) return false;
        if (item->spec.undated && item->snoozed_until != LW_V5_REMINDER_NONE) return false;
        previous_id = item->id;
    }
    const uint32_t next_id = get_u32(bytes + 12);
    if (next_id <= previous_id) return false;
    model->count = count;
    model->generation = get_u32(bytes + 8);
    model->next_id = next_id;
    return true;
}

void lw_v5_reminders_load(lw_v5_reminders_t *model)
{
    memset(model, 0, sizeof(*model));
    model->now = LW_V5_REMINDER_NONE;
    model->next_id = 1;
    const lw_platform_t *platform = lw_platform_get();
    if (platform == NULL || platform->storage_read == NULL || platform->storage_write == NULL) return;

    uint8_t *bytes = malloc(SAVE_CAPACITY + 1u);
    lw_v5_reminders_t *candidate = calloc(1, sizeof(*candidate));
    if (bytes == NULL || candidate == NULL) {
        free(bytes);
        free(candidate);
        return;
    }
    bool existing = false;
    for (unsigned i = 0; i < sizeof(save_keys) / sizeof(save_keys[0]); ++i) {
        size_t length = SAVE_CAPACITY + 1u;
        if (!platform->storage_read(save_keys[i], bytes, &length)) continue;
        existing = true;
        if (length > SAVE_CAPACITY || !decode(candidate, bytes, length)) continue;
        const uint32_t distance = candidate->generation - model->generation;
        if (!model->stored || (distance != 0 && distance < UINT32_C(0x80000000))) {
            *model = *candidate;
            model->slot = i;
            model->stored = true;
        }
    }
    model->now = LW_V5_REMINDER_NONE;
    model->writable = !existing || model->stored;
    free(candidate);
    free(bytes);
}

/* A mutation reaches live state only after writing its full snapshot. Caller
 * repairs its entry/count on failure; no full-table copy stays on the stack. */
static bool persist(lw_v5_reminders_t *model)
{
    const lw_platform_t *platform = lw_platform_get();
    if (!model->writable || platform == NULL || platform->storage_write == NULL) return false;
    uint8_t *bytes = calloc(1, SAVE_CAPACITY);
    if (bytes == NULL) return false;
    const unsigned slot = model->stored ? 1u - model->slot : 0;
    const uint32_t generation = model->generation + 1u;
    const size_t length = encode(model, generation, bytes);
    bool written = platform->storage_write(save_keys[slot], bytes, length);
    free(bytes);
    if (!written) return false;
    model->stored = true;
    model->slot = slot;
    model->generation = generation;
    return true;
}

static lw_v5_reminder_t new_item(uint32_t id, const lw_v5_reminder_spec_t *spec)
{
    return (lw_v5_reminder_t){
        .spec = *spec, .id = id, .handled_at = LW_V5_REMINDER_NONE,
        .snoozed_until = LW_V5_REMINDER_NONE, .alert_at = LW_V5_REMINDER_NONE,
    };
}

bool lw_v5_reminders_seed(lw_v5_reminders_t *model, const lw_v5_reminder_spec_t *specs, unsigned count)
{
    if (model->stored || model->count || count == 0 || count > LW_V5_REMINDER_MAX) return false;
    for (unsigned i = 0; i < count; ++i) {
        if (!spec_valid(&specs[i])) return false;
        model->items[i] = new_item(i + 1u, &specs[i]);
    }
    model->count = count;
    model->next_id = count + 1u;
    if (persist(model)) return true;
    model->next_id = 1;
    model->count = 0;
    return false;
}

static unsigned lookup(const lw_v5_reminders_t *model, uint32_t id)
{
    for (unsigned i = 0; i < model->count; ++i) if (model->items[i].id == id) return i;
    return model->count;
}

/* Edits and dismissals can expose due items in the current minute. */
static void refresh(lw_v5_reminders_t *model)
{
    const uint32_t now = model->now;
    model->now = LW_V5_REMINDER_NONE;
    lw_v5_reminders_poll(model, now, model->now_second);
}

bool lw_v5_reminders_save(lw_v5_reminders_t *model, uint32_t id, const lw_v5_reminder_spec_t *spec)
{
    if (spec == NULL || !spec_valid(spec)) return false;
    if (id == 0) {
        if (model->count == LW_V5_REMINDER_MAX || model->next_id == UINT32_MAX) return false;
        model->items[model->count++] = new_item(model->next_id++, spec);
        if (persist(model)) {
            refresh(model);
            return true;
        }
        --model->next_id;
        --model->count;
        return false;
    }
    const unsigned index = lookup(model, id);
    if (index == model->count) return false;
    lw_v5_reminder_t *item = &model->items[index];
    const lw_v5_reminder_t before = *item;
    if (before.spec.starts_at != spec->starts_at || before.spec.daily != spec->daily ||
        before.spec.undated != spec->undated) {
        *item = new_item(id, spec);
    } else {
        item->spec = *spec;
    }
    if (persist(model)) {
        refresh(model);
        return true;
    }
    *item = before;
    return false;
}

bool lw_v5_reminders_remove(lw_v5_reminders_t *model, uint32_t id)
{
    const unsigned index = lookup(model, id);
    if (index == model->count) return false;
    lw_v5_reminder_t *item = &model->items[index];
    const lw_v5_reminder_t before = *item;
    const size_t tail = (--model->count - index) * sizeof(*item);
    memmove(item, item + 1, tail);
    if (persist(model)) return true;
    memmove(item + 1, item, tail);
    *item = before;
    ++model->count;
    return false;
}

static bool overdue(uint32_t at, uint32_t now)
{
    return at < now && now - at > LW_V5_REMINDER_GRACE_MINUTES;
}

/* For daily alarms only the most recent occurrence is eligible after an
 * outage or forward correction. A consumed occurrence never repeats if wall
 * time moves backwards, including when a previous snapshot is loaded. */
static uint32_t nominal_at(const lw_v5_reminder_t *item, uint32_t now)
{
    if (item->spec.undated) return LW_V5_REMINDER_NONE;
    uint32_t at = item->spec.starts_at;
    if (!item->spec.daily) {
        return item->handled_at == LW_V5_REMINDER_NONE && !overdue(at, now) ? at : LW_V5_REMINDER_NONE;
    }
    if (at <= now) at = now - (now - at) % MINUTES_PER_DAY;
    if (overdue(at, now)) at += MINUTES_PER_DAY;
    if (item->handled_at != LW_V5_REMINDER_NONE && at <= item->handled_at) at = item->handled_at + MINUTES_PER_DAY;
    return minute_valid(at) ? at : LW_V5_REMINDER_NONE;
}

static uint32_t snoozed_at(const lw_v5_reminder_t *item, uint32_t now)
{
    uint32_t at = item->snoozed_until;
    return overdue(at, now) ? LW_V5_REMINDER_NONE : at;
}

static bool arrived(uint32_t at, unsigned second, const lw_v5_reminders_t *model)
{
    return at < model->now || (at == model->now && second <= model->now_second);
}

void lw_v5_reminders_poll(lw_v5_reminders_t *model, uint32_t now, unsigned second)
{
    if (model->now == now && model->now_second == second) return;
    model->now = second < 60u && minute_valid(now) ? now : LW_V5_REMINDER_NONE;
    model->now_second = second;
    if (model->now == LW_V5_REMINDER_NONE) return;
    for (unsigned i = 0; i < model->count; ++i) {
        lw_v5_reminder_t *item = &model->items[i];
        if (arrived(item->alert_at, item->alert_snoozed ? item->snooze_second : 0, model)) continue;
        const uint32_t nominal = nominal_at(item, now);
        const uint32_t snooze = snoozed_at(item, now);
        const bool snoozed = snooze < nominal;
        const uint32_t at = snoozed ? snooze : nominal;
        item->alert_at = arrived(at, snoozed ? item->snooze_second : 0, model) ? at : LW_V5_REMINDER_NONE;
        item->alert_snoozed = snoozed;
    }
}

const lw_v5_reminder_t *lw_v5_reminders_active(const lw_v5_reminders_t *model)
{
    if (model->now == LW_V5_REMINDER_NONE) return NULL;
    const lw_v5_reminder_t *earliest = NULL;
    for (unsigned i = 0; i < model->count; ++i) {
        const lw_v5_reminder_t *item = &model->items[i];
        if (item->alert_at <= model->now && (earliest == NULL || item->alert_at < earliest->alert_at)) earliest = item;
    }
    return earliest;
}

const lw_v5_reminder_t *lw_v5_reminders_next(const lw_v5_reminders_t *model, uint32_t *at)
{
    *at = LW_V5_REMINDER_NONE;
    if (model->now == LW_V5_REMINDER_NONE) return NULL;
    const lw_v5_reminder_t *earliest = NULL;
    for (unsigned i = 0; i < model->count; ++i) {
        const lw_v5_reminder_t *item = &model->items[i];
        uint32_t next = nominal_at(item, model->now);
        const uint32_t snooze = snoozed_at(item, model->now);
        if (snooze < next) next = snooze;
        if (item->alert_at < next) next = item->alert_at;
        if (next < *at) {
            *at = next;
            earliest = item;
        }
    }
    return earliest;
}

bool lw_v5_reminder_pending(const lw_v5_reminders_t *model, const lw_v5_reminder_t *item, uint32_t *at)
{
    *at = LW_V5_REMINDER_NONE;
    if (item->spec.undated) return item->handled_at == LW_V5_REMINDER_NONE;
    if (model->now == LW_V5_REMINDER_NONE) return false;
    *at = nominal_at(item, model->now);
    const uint32_t snooze = snoozed_at(item, model->now);
    if (snooze < *at) *at = snooze;
    if (item->alert_at < *at) *at = item->alert_at;
    return *at != LW_V5_REMINDER_NONE;
}

bool lw_v5_reminders_resolve(lw_v5_reminders_t *model, uint32_t id, bool snooze)
{
    const unsigned index = lookup(model, id);
    if (index == model->count || model->now == LW_V5_REMINDER_NONE) return false;
    lw_v5_reminder_t *item = &model->items[index];
    if (item->alert_at > model->now) return false;
    const uint32_t later = model->now + LW_V5_REMINDER_SNOOZE_MINUTES;
    if (snooze && !minute_valid(later)) return false;
    const lw_v5_reminder_t before = *item;
    if (!item->alert_snoozed) item->handled_at = item->alert_at;
    if (snooze) {
        item->snoozed_until = later;
        item->snooze_second = model->now_second;
    } else if (item->alert_snoozed || (item->snoozed_until == item->alert_at &&
               arrived(item->snoozed_until, item->snooze_second, model))) {
        item->snoozed_until = LW_V5_REMINDER_NONE;
        item->snooze_second = 0;
    }
    item->alert_at = LW_V5_REMINDER_NONE;
    if (!persist(model)) {
        *item = before;
        return false;
    }
    refresh(model);
    return true;
}

bool lw_v5_reminders_complete(lw_v5_reminders_t *model, uint32_t id)
{
    const unsigned index = lookup(model, id);
    if (index == model->count) return false;
    lw_v5_reminder_t *item = &model->items[index];
    uint32_t due;
    if (!lw_v5_reminder_pending(model, item, &due)) return false;
    if (item->alert_at != LW_V5_REMINDER_NONE) return lw_v5_reminders_resolve(model, id, false);
    const lw_v5_reminder_t before = *item;
    if (item->spec.undated || !item->spec.daily) {
        item->handled_at = item->spec.starts_at;
    } else if (nominal_at(item, model->now) == due) {
        item->handled_at = due;
    }
    if (!item->spec.daily || item->snoozed_until == due) {
        item->snoozed_until = LW_V5_REMINDER_NONE;
        item->snooze_second = 0;
    }
    if (!persist(model)) {
        *item = before;
        return false;
    }
    refresh(model);
    return true;
}
