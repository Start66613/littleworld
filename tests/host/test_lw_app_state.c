/* SPDX-License-Identifier: MIT */
#include "lw_app_state.h"
#include "lw/lw_platform.h"

#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
static unsigned writes, attempts;
static uint8_t saved[LW_SAVE_BYTES];
static uint32_t elapsed, real_epoch;
static bool clock_available, fail_write;

#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { ++failures; printf("FAIL line %d: %s\n", __LINE__, #expr); } \
} while (0)

static uint32_t uptime(void) { return elapsed; }

static bool time_read(struct tm *out)
{
    if (!clock_available) return false;
    lw_date_t date;
    lw_civil_from_days((int)(real_epoch / 86400u), &date);
    *out = (struct tm){
        .tm_year = date.year - 1900,
        .tm_mon = date.month - 1,
        .tm_mday = date.day,
        .tm_hour = (int)(real_epoch % 86400u / 3600u),
        .tm_min = (int)(real_epoch % 3600u / 60u),
        .tm_sec = (int)(real_epoch % 60u),
    };
    return true;
}

static bool read_save(const char *key, void *out, size_t *length)
{
    if (strcmp(key, "littleworld") || *length < sizeof(saved)) return false;
    memcpy(out, saved, sizeof(saved));
    *length = sizeof(saved);
    return true;
}

static bool write_save(const char *key, const void *data, size_t length)
{
    ++attempts;
    if (fail_write || strcmp(key, "littleworld") || length != sizeof(saved)) return false;
    memcpy(saved, data, length);
    ++writes;
    return true;
}

int main(void)
{
    lw_state_t prior;
    /* The previous demo session ended a day after the demo boot anchor. */
    lw_state_defaults(&prior, (uint32_t)lw_days_from_civil(2026, 10, 27) * 86400u);
    CHECK(lw_save_encode(&prior, saved, sizeof(saved)) == (int)sizeof(saved));
    const lw_platform_t platform = {
        .get_time = time_read,
        .storage_read = read_save,
        .storage_write = write_save,
        .uptime_seconds = uptime,
    };
    lw_platform_set(&platform);
    lw_app_state_init();
    CHECK(lw_time_is_demo());
    CHECK(lw_app_state()->pet.last_update == lw_now());

    for (elapsed = 1; elapsed <= 21600; ++elapsed) lw_app_state_tick_pet();
    CHECK(lw_app_state()->pet.fullness == 36);
    CHECK(lw_app_state()->pet.energy == 38);
    CHECK(lw_app_state()->pet.affection == 59);
    CHECK(writes == 60u);
    CHECK(attempts == writes);

    fail_write = true;
    elapsed = 22200;
    lw_app_state_tick_pet();
    CHECK(lw_app_state()->pet.fullness == 35);
    CHECK(writes == 60u && attempts == 61u);
    fail_write = false;
    elapsed += 59;
    lw_app_state_tick_pet();
    CHECK(attempts == 61u);
    ++elapsed;
    lw_app_state_tick_pet();
    CHECK(writes == 61u && attempts == 62u);
    CHECK(lw_save_decode(&prior, saved, sizeof(saved)) == 0 && prior.pet.fullness == 35);

    clock_available = true;
    real_epoch = (uint32_t)lw_days_from_civil(2040, 2, 29) * 86400u;
    CHECK(!lw_time_is_demo());
    CHECK(lw_now() == real_epoch && lw_today().day == 29);
    CHECK(lw_app_state_pet_time() == real_epoch);
    lw_app_state_tick_pet();
    CHECK(lw_app_state()->pet.fullness == 35);
    CHECK(lw_app_state()->settings.demo_clock == 0);
    real_epoch += 600;
    elapsed += 600;
    lw_app_state_tick_pet();
    CHECK(lw_app_state()->pet.fullness == 34);
    CHECK(writes == 62u);

    /* Set the date back by a day, then immediately resume pet time. */
    real_epoch -= 86400u;
    lw_app_state_tick_pet();
    CHECK(lw_app_state()->pet.fullness == 34);
    real_epoch += 600;
    elapsed += 600;
    lw_app_state_tick_pet();
    CHECK(lw_app_state()->pet.fullness == 33);

    lw_set_demo_clock(true);
    CHECK(lw_time_is_demo());
    lw_app_state_tick_pet();
    CHECK(lw_app_state()->pet.fullness == 33);
    CHECK(lw_app_state()->settings.demo_clock == 1);

    printf("app state: %u checks, %u failures\n", checks, failures);
    return failures != 0;
}
