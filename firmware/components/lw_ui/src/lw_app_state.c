/* SPDX-License-Identifier: MIT */
#include "lw_app_state.h"

#include <string.h>

#include "lw/lw_platform.h"
#include "lw/lw_time.h"

#define LW_SAVE_KEY "littleworld"
#define LW_PET_SAVE_RETRY_SECONDS 60u
/* 2026-10-25 19:30 local, the demo clock base. */
#define LW_DEMO_BASE (lw_days_from_civil(2026, 10, 25) * 86400 + 19 * 3600 + 30 * 60)

static lw_state_t s_state;
static bool s_loaded;
static bool s_demo_forced;
static bool s_pet_save_pending;
static uint32_t s_pet_save_attempt;

static uint32_t read_clock(bool *demo)
{
    const lw_platform_t *platform = lw_platform_get();
    struct tm tm;
    if (!s_demo_forced && platform != NULL && platform->get_time != NULL &&
            platform->get_time(&tm) && tm.tm_year >= 70 && tm.tm_year <= 300 &&
            tm.tm_mon >= 0 && tm.tm_mon <= 11 && tm.tm_hour >= 0 && tm.tm_hour <= 23 &&
            tm.tm_min >= 0 && tm.tm_min <= 59 && tm.tm_sec >= 0 && tm.tm_sec <= 59) {
        lw_date_t date = {tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday};
        if (lw_date_valid(date)) {
            uint64_t epoch = (uint64_t)lw_days_from_civil(date.year, date.month, date.day) * 86400u +
                             tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec;
            if (epoch <= UINT32_MAX) {
                *demo = false;
                return (uint32_t)epoch;
            }
        }
    }

    uint32_t uptime = 0;
    if (platform != NULL && platform->uptime_seconds != NULL) {
        uptime = platform->uptime_seconds();
    }
    *demo = true;
    return (uint32_t)LW_DEMO_BASE + uptime;
}

void lw_app_state_init(void)
{
    if (s_loaded) {
        return;
    }
    s_loaded = true;

    bool demo;
    uint32_t now = read_clock(&demo);
    const lw_platform_t *platform = lw_platform_get();
    lw_state_defaults(&s_state, now);
    s_state.settings.demo_clock = demo;

    uint8_t blob[LW_SAVE_BYTES];
    size_t length = sizeof(blob);
    if (platform != NULL && platform->storage_read != NULL &&
            platform->storage_read(LW_SAVE_KEY, blob, &length) && lw_save_decode(&s_state, blob, length) == 0) {
        /* A power cycle restarts demo uptime. A real/manual clock tells us
         * how long the pet was away only when its saved timestamp used it. */
        if (demo || s_state.settings.demo_clock) {
            s_state.pet.last_update = now;
        }
        s_state.settings.demo_clock = demo;
    } else {
        lw_app_state_save();
    }
}

lw_state_t *lw_app_state(void)
{
    return &s_state;
}

void lw_app_state_save(void)
{
    uint8_t blob[LW_SAVE_BYTES];
    if (lw_save_encode(&s_state, blob, sizeof(blob)) != LW_SAVE_BYTES) {
        return;
    }
    const lw_platform_t *platform = lw_platform_get();
    if (platform != NULL && platform->storage_write != NULL &&
            platform->storage_write(LW_SAVE_KEY, blob, sizeof(blob))) {
        s_pet_save_pending = false;
    }
}

uint32_t lw_app_state_pet_time(void)
{
    bool demo;
    uint32_t now = read_clock(&demo);
    if (s_state.settings.demo_clock != (uint8_t)demo) {
        s_state.pet.last_update = now;
        s_state.settings.demo_clock = demo;
    }
    return now;
}

void lw_app_state_tick_pet(void)
{
    uint32_t now = lw_app_state_pet_time();
    lw_pet_t *pet = &s_state.pet;
    lw_pet_t before = *pet;
    lw_pet_tick(pet, now);

    /* Timestamp and mood updates are runtime-only until a care value changes.
     * A flash write failure leaves the latest state pending for a later retry. */
    bool changed = pet->fullness != before.fullness || pet->energy != before.energy ||
                   pet->affection != before.affection || pet->sleeping != before.sleeping;
    if (!changed && !s_pet_save_pending) {
        return;
    }
    const lw_platform_t *platform = lw_platform_get();
    uint32_t uptime = platform != NULL && platform->uptime_seconds != NULL ? platform->uptime_seconds() : now;
    if (!s_pet_save_pending) {
        s_pet_save_pending = true;
        s_pet_save_attempt = uptime - LW_PET_SAVE_RETRY_SECONDS;
    }
    if (uptime - s_pet_save_attempt >= LW_PET_SAVE_RETRY_SECONDS) {
        s_pet_save_attempt = uptime;
        lw_app_state_save();
    }
}

void lw_app_state_reset(void)
{
    bool demo;
    uint32_t now = read_clock(&demo);
    lw_state_defaults(&s_state, now);
    s_state.settings.demo_clock = demo;
    lw_app_state_save();
}

void lw_set_demo_clock(bool on)
{
    s_demo_forced = on;
}

bool lw_time_is_demo(void)
{
    bool demo;
    (void)read_clock(&demo);
    return demo;
}

uint32_t lw_now(void)
{
    bool demo;
    return read_clock(&demo);
}

lw_date_t lw_today(void)
{
    lw_date_t date;
    lw_civil_from_days((int)(lw_now() / 86400), &date);
    return date;
}

bool lw_ui_set_anniversary(lw_date_t date)
{
    /* lw_date_valid() is the same gate the save decoder uses, so a date that
     * gets in here is one the next boot will accept back. */
    if (!lw_date_valid(date)) {
        return false;
    }
    lw_state_t *state = lw_app_state();
    if (state->anniversary.year == date.year && state->anniversary.month == date.month &&
        state->anniversary.day == date.day) {
        return false;
    }
    state->anniversary = date;
    lw_app_state_save();
    return true;
}

lw_date_t lw_ui_anniversary(void)
{
    return lw_app_state()->anniversary;
}

/* ------------------------------------------------------------------ story */
/* Own tiny record, own key, own version: 'LWST' v1, 16 bytes.
 *   [0..3] magic, [4] version, [5] progress 0..7, [6..11] zero,
 *   [12..15] crc32 of [0..11], little-endian (memcpy, so endian-safe).
 * A corrupt or missing record simply means "story not played yet",
 * which is the safe failure direction for a gift. */
#define LW_STORY_KEY "lwstory"
#define LW_STORY_BYTES 16
static uint8_t s_story_progress;
static bool s_story_loaded;

static void story_save(void)
{
    uint8_t blob[LW_STORY_BYTES];
    memset(blob, 0, sizeof(blob));
    memcpy(blob, "LWST", 4);
    blob[4] = 1;
    blob[5] = s_story_progress;
    uint32_t crc = lw_crc32(blob, 12);
    memcpy(blob + 12, &crc, 4);
    const lw_platform_t *platform = lw_platform_get();
    if (platform != NULL && platform->storage_write != NULL) {
        platform->storage_write(LW_STORY_KEY, blob, sizeof(blob));
    }
}

unsigned lw_story_progress(void)
{
    if (!s_story_loaded) {
        s_story_loaded = true;
        uint8_t blob[LW_STORY_BYTES];
        size_t length = sizeof(blob);
        const lw_platform_t *platform = lw_platform_get();
        if (platform != NULL && platform->storage_read != NULL &&
            platform->storage_read(LW_STORY_KEY, blob, &length) && length == LW_STORY_BYTES &&
            memcmp(blob, "LWST", 4) == 0 && blob[4] == 1 && blob[5] <= LW_STORY_DONE) {
            uint32_t crc;
            memcpy(&crc, blob + 12, 4);
            if (crc == lw_crc32(blob, 12)) {
                s_story_progress = blob[5];
            }
        }
    }
    return s_story_progress;
}

void lw_story_progress_set(unsigned progress)
{
    if (progress > LW_STORY_DONE) {
        progress = LW_STORY_DONE;
    }
    if (progress <= lw_story_progress()) {
        return;
    }
    s_story_progress = (uint8_t)progress;
    story_save();
}
