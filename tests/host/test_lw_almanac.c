/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include "lw/lw_almanac.h"
#include "lw/lw_platform.h"
#include "lw/lw_state.h"

enum { SAVE_BYTES = 120 };

static uint8_t blobs[2][SAVE_BYTES];
static size_t lengths[2];
static unsigned writes;
static int fail_slot;
static int checks;
static int failures;

#define CHECK(condition)                                                           \
    do {                                                                           \
        checks++;                                                                  \
        if (!(condition)) {                                                        \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);         \
            failures++;                                                            \
        }                                                                          \
    } while (0)

static int slot_for(const char *key)
{
    if (strcmp(key, "lwalmanac0") == 0) {
        return 0;
    }
    return strcmp(key, "lwalmanac1") == 0 ? 1 : -1;
}

static bool read_blob(const char *key, void *data, size_t *size)
{
    int slot = slot_for(key);
    if (slot < 0 || lengths[slot] == 0 || lengths[slot] > *size) {
        return false;
    }
    *size = lengths[slot];
    memcpy(data, blobs[slot], *size);
    return true;
}

static bool write_blob(const char *key, const void *data, size_t size)
{
    int slot = slot_for(key);
    writes++;
    if (slot < 0 || size != SAVE_BYTES) {
        return false;
    }
    /* The failing backend can leave behind a torn or truncated record. */
    lengths[slot] = slot == fail_slot ? size / 2 : size;
    memcpy(blobs[slot], data, lengths[slot]);
    return slot != fail_slot;
}

static const lw_platform_t platform = {
    .storage_read = read_blob,
    .storage_write = write_blob,
};

static lw_almanac_t start(void)
{
    lw_platform_set(&platform);
    memset(lengths, 0, sizeof(lengths));
    fail_slot = -1;
    writes = 0;
    lw_almanac_t state;
    lw_almanac_load(&state);
    CHECK(writes == 0);
    CHECK(state.total == 0 && state.collection == 0);
    return state;
}

static void refresh_crc(unsigned slot)
{
    uint32_t crc = lw_crc32(blobs[slot], SAVE_BYTES - 4);
    for (unsigned i = 0; i < 4; i++) {
        blobs[slot][SAVE_BYTES - 4 + i] = (uint8_t)(crc >> (i * 8));
    }
}

static void test_calendar(void)
{
    lw_almanac_day_t day;
    CHECK(!lw_almanac_describe((lw_date_t){2026, 2, 29}, &day));
    CHECK(!lw_almanac_describe((lw_date_t){2028, 2, 29}, NULL));
    CHECK(lw_almanac_describe((lw_date_t){2028, 2, 29}, &day));
    CHECK(day.season == LW_ALMANAC_WINTER);
    CHECK(lw_almanac_describe((lw_date_t){2028, 3, 1}, &day));
    CHECK(day.season == LW_ALMANAC_SPRING);
    CHECK(lw_almanac_describe((lw_date_t){2028, 6, 1}, &day));
    CHECK(day.season == LW_ALMANAC_SUMMER);
    CHECK(lw_almanac_describe((lw_date_t){2028, 9, 1}, &day));
    CHECK(day.season == LW_ALMANAC_AUTUMN);
    CHECK(lw_almanac_describe((lw_date_t){2028, 12, 1}, &day));
    CHECK(day.season == LW_ALMANAC_WINTER);

    unsigned seen_weather = 0;
    unsigned seen_events[LW_ALMANAC_TRAILS] = {0};
    unsigned seen_keepsakes = 0;
    lw_date_t first = {2027, 1, 1};
    for (int offset = 0; offset < 366; offset++) {
        lw_date_t date = lw_date_add_days(first, offset);
        lw_almanac_day_t repeat;
        CHECK(lw_almanac_describe(date, &day));
        CHECK(lw_almanac_describe(date, &repeat));
        CHECK(day.season == repeat.season && day.weather == repeat.weather);
        CHECK(!(day.weather == LW_ALMANAC_RAIN && day.season == LW_ALMANAC_WINTER));
        CHECK(!(day.weather == LW_ALMANAC_SNOW && day.season != LW_ALMANAC_WINTER));
        seen_weather |= 1u << day.weather;
        for (unsigned trail = 0; trail < LW_ALMANAC_TRAILS; trail++) {
            CHECK(day.event[trail] < 4 && day.event[trail] == repeat.event[trail]);
            CHECK(day.keepsake[trail] == (unsigned)day.season * LW_ALMANAC_TRAILS + trail);
            seen_events[trail] |= 1u << day.event[trail];
            seen_keepsakes |= 1u << day.keepsake[trail];
        }
    }
    CHECK(seen_weather == 31);
    CHECK(seen_keepsakes == (1u << LW_ALMANAC_KEEPSAKES) - 1u);
    for (unsigned trail = 0; trail < LW_ALMANAC_TRAILS; trail++) {
        CHECK(seen_events[trail] == 15);
    }
}

static void test_claim_and_reload(void)
{
    lw_almanac_t state = start();
    const lw_date_t first = {1970, 1, 1};
    const lw_date_t last = {2200, 12, 31};
    lw_date_t day;
    unsigned keepsake;
    CHECK(lw_almanac_available(&state, first));
    CHECK(!lw_almanac_recent(&state, 0, &day, &keepsake));
    CHECK(lw_almanac_claim(&state, (lw_date_t){2201, 1, 1}, 0) == LW_ALMANAC_INVALID);
    CHECK(lw_almanac_claim(&state, first, LW_ALMANAC_TRAILS) == LW_ALMANAC_INVALID);
    CHECK(writes == 0);
    CHECK(lw_almanac_claim(&state, first, 1) == LW_ALMANAC_SAVED);
    CHECK(state.total == 1 && state.collection == (1u << 10));
    CHECK(writes == 1);
    const uint8_t first_claim_header[] = {
        'L', 'W', 'A', 'L',
        1, 0, 0, 4, /* Version, reserved byte, keepsake 10 in the collection. */
        1, 0, 0, 0, /* Revision. */
        1, 0, 0, 0, /* Total. */
        0, 0, 0, 0, /* No dates have left the archive. */
        26, 0, 0, 0, /* Day 1 in the high bits, keepsake 10 in the low bits. */
    };
    CHECK(memcmp(blobs[1], first_claim_header, sizeof(first_claim_header)) == 0);
    CHECK(lw_almanac_claimed(&state, first) == 10);
    CHECK(!lw_almanac_available(&state, first));
    CHECK(lw_almanac_claim(&state, first, 2) == LW_ALMANAC_SAME_DAY);
    CHECK(writes == 1);

    CHECK(lw_almanac_claim(&state, last, 2) == LW_ALMANAC_SAVED);
    lw_almanac_load(&state);
    CHECK(writes == 2);
    CHECK(state.total == 2 && state.collection == ((1u << 10) | (1u << 11)));
    CHECK(lw_almanac_claimed(&state, first) == 10);
    CHECK(lw_almanac_claimed(&state, last) == 11);
    CHECK(lw_almanac_recent(&state, 0, &day, &keepsake));
    CHECK(lw_days_between(day, last) == 0 && keepsake == 11);
    CHECK(lw_almanac_recent(&state, 1, &day, &keepsake));
    CHECK(lw_days_between(day, first) == 0 && keepsake == 10);
    CHECK(!lw_almanac_recent(&state, 2, NULL, NULL));

    CHECK(lw_almanac_claim(&state, (lw_date_t){2026, 11, 24}, 0) == LW_ALMANAC_SAVED);
    CHECK(lw_almanac_claimed(&state, first) == 10);
    CHECK(lw_almanac_recent(&state, 1, &day, &keepsake));
    CHECK(day.year == 2026 && day.month == 11 && day.day == 24 && keepsake == 6);
}

static void test_archive(void)
{
    lw_almanac_t state = start();
    lw_date_t first = {2022, 12, 1};
    for (int i = 0; i < 180; i++) {
        lw_date_t date = lw_date_add_days(first, i * 2);
        CHECK(lw_almanac_claim(&state, date, (unsigned)i % LW_ALMANAC_TRAILS) == LW_ALMANAC_SAVED);
        lw_almanac_load(&state);
        CHECK(state.total == (unsigned)i + 1);
    }
    CHECK(writes == 180);
    CHECK(state.collection == (1u << LW_ALMANAC_KEEPSAKES) - 1u);
    CHECK(!lw_almanac_available(&state, first));
    CHECK(lw_almanac_claim(&state, first, 0) == LW_ALMANAC_TOO_OLD);
    CHECK(lw_almanac_claim(&state, lw_date_add_days(first, 312), 0) == LW_ALMANAC_SAME_DAY);
    CHECK(lw_almanac_claim(&state, lw_date_add_days(first, 311), 0) == LW_ALMANAC_TOO_OLD);
    CHECK(lw_almanac_claim(&state, lw_date_add_days(first, 313), 0) == LW_ALMANAC_SAVED);
    lw_almanac_load(&state);
    CHECK(state.total == 181 && writes == 181);
    for (unsigned i = 0; i < LW_ALMANAC_RECENT; i++) {
        lw_date_t date;
        int expected_offset = i == LW_ALMANAC_RECENT - 1 ? 313 : 358 - (int)i * 2;
        CHECK(lw_almanac_recent(&state, i, &date, NULL));
        CHECK(lw_days_between(first, date) == expected_offset);
    }
    CHECK(!lw_almanac_recent(&state, LW_ALMANAC_RECENT, NULL, NULL));

    CHECK(lw_almanac_next_milestone(0) == 1);
    CHECK(lw_almanac_next_milestone(1) == 3);
    CHECK(lw_almanac_next_milestone(6) == 7);
    CHECK(lw_almanac_next_milestone(7) == 14);
    CHECK(lw_almanac_next_milestone(14) == 30);
    CHECK(lw_almanac_next_milestone(30) == 0);
}

static void test_storage_failures(void)
{
    lw_almanac_t state = start();
    lw_date_t first = {2028, 2, 29};
    lw_date_t next = {2028, 3, 1};
    lw_platform_set(NULL);
    CHECK(lw_almanac_claim(&state, first, 0) == LW_ALMANAC_STORAGE_ERROR);
    CHECK(state.total == 0 && writes == 0);

    lw_platform_set(&platform);
    CHECK(lw_almanac_claim(&state, first, 1) == LW_ALMANAC_SAVED);
    fail_slot = 0;
    CHECK(lw_almanac_claim(&state, next, 1) == LW_ALMANAC_STORAGE_ERROR);
    CHECK(state.total == 1 && state.collection == (1u << 10));
    lw_almanac_load(&state);
    CHECK(state.total == 1 && lw_almanac_available(&state, next));
    fail_slot = -1;
    CHECK(lw_almanac_claim(&state, next, 1) == LW_ALMANAC_SAVED);
    blobs[0][SAVE_BYTES - 1] ^= 1u;
    lw_almanac_load(&state);
    CHECK(state.total == 1);
    CHECK(lw_almanac_claim(&state, next, 1) == LW_ALMANAC_SAVED);

    /* A structurally invalid record fails even with a matching CRC. */
    blobs[0][20] |= 15u;
    refresh_crc(0);
    lw_almanac_load(&state);
    CHECK(state.total == 1);
    blobs[1][4] = 2u;
    refresh_crc(1);
    lw_almanac_load(&state);
    CHECK(state.total == 0 && state.collection == 0);
}

static void test_reset(void)
{
    lw_almanac_t state = start();
    lw_date_t today = {2027, 1, 1};
    CHECK(lw_almanac_reset(&state) && writes == 0);
    CHECK(lw_almanac_claim(&state, today, 1) == LW_ALMANAC_SAVED);
    fail_slot = 0;
    CHECK(!lw_almanac_reset(&state));
    CHECK(state.total == 1);
    lw_almanac_load(&state);
    CHECK(state.total == 1);
    fail_slot = 1;
    CHECK(lw_almanac_reset(&state));
    lw_almanac_load(&state);
    CHECK(state.total == 0 && state.revision == 2 && state.collection == 0);
    CHECK(lw_almanac_available(&state, today));

    fail_slot = -1;
    CHECK(lw_almanac_claim(&state, today, 2) == LW_ALMANAC_SAVED);
    CHECK(lw_almanac_reset(&state));
    blobs[0][0] ^= 1u;
    lw_almanac_load(&state);
    CHECK(state.total == 0 && state.revision == 4 && state.collection == 0);
}

int main(void)
{
    test_calendar();
    test_claim_and_reload();
    test_archive();
    test_storage_failures();
    test_reset();
    lw_platform_set(NULL);
    printf("Almanac: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
