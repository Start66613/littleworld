/* SPDX-License-Identifier: MIT */
#include "lw/lw_almanac.h"

#include <stddef.h>
#include <string.h>

#include "lw/lw_platform.h"
#include "lw/lw_state.h"

enum {
    ALMANAC_VERSION = 1,
    ALMANAC_REVISION = 8,
    ALMANAC_TOTAL = 12,
    ALMANAC_FLOOR = 16,
    ALMANAC_RECENT = 20,
    ALMANAC_CHECKSUM = ALMANAC_RECENT + LW_ALMANAC_RECENT * 4,
    ALMANAC_BYTES = ALMANAC_CHECKSUM + 4,
};

static const char *const slots[] = {"lwalmanac0", "lwalmanac1"};

/* Zero is reserved for an empty date and empty recent entry. */
static uint32_t day_number(lw_date_t date)
{
    return (uint32_t)lw_days_from_civil(date.year, date.month, date.day) + 1u;
}

static lw_almanac_season_t season_for(int month)
{
    return (lw_almanac_season_t)(((month + 9) % 12) / 3);
}

/* MurmurHash3's 32-bit finalizer gives nearby dates independent rolls. */
static uint32_t mix(uint32_t value)
{
    value ^= value >> 16;
    value *= UINT32_C(0x85ebca6b);
    value ^= value >> 13;
    value *= UINT32_C(0xc2b2ae35);
    return value ^ (value >> 16);
}

bool lw_almanac_describe(lw_date_t date, lw_almanac_day_t *out)
{
    if (out == NULL || !lw_date_valid(date)) {
        return false;
    }

    uint32_t day = day_number(date);
    lw_almanac_season_t season = season_for(date.month);
    static const lw_almanac_weather_t weather_rolls[] = {
        LW_ALMANAC_CLEAR, LW_ALMANAC_CLEAR, LW_ALMANAC_CLEAR, LW_ALMANAC_CLEAR, LW_ALMANAC_CLEAR,
        LW_ALMANAC_CLOUD, LW_ALMANAC_CLOUD, LW_ALMANAC_CLOUD,
        LW_ALMANAC_RAIN, LW_ALMANAC_RAIN, LW_ALMANAC_MIST, LW_ALMANAC_MIST,
    };
    lw_almanac_weather_t weather = weather_rolls[mix(day) % 12];
    if (season == LW_ALMANAC_WINTER && weather == LW_ALMANAC_RAIN) {
        weather = LW_ALMANAC_SNOW;
    }

    out->season = season;
    out->weather = weather;
    for (unsigned trail = 0; trail < LW_ALMANAC_TRAILS; trail++) {
        out->keepsake[trail] = (uint8_t)((unsigned)season * LW_ALMANAC_TRAILS + trail);
        out->event[trail] = (uint8_t)(mix(day + (trail + 1) * UINT32_C(0x9e3779b9)) % 4);
    }
    return true;
}

static uint32_t get_u32(const uint8_t *in)
{
    return (uint32_t)in[0] | ((uint32_t)in[1] << 8) | ((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 24);
}

static void put_u32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
    out[2] = (uint8_t)(value >> 16);
    out[3] = (uint8_t)(value >> 24);
}

static bool read_slot(const lw_platform_t *platform, const char *key, lw_almanac_t *out)
{
    uint8_t blob[ALMANAC_BYTES];
    size_t size = sizeof(blob);
    if (!platform->storage_read(key, blob, &size) || size != sizeof(blob) ||
        memcmp(blob, "LWAL", 4) != 0 || blob[4] != ALMANAC_VERSION || blob[5] != 0 ||
        get_u32(blob + ALMANAC_CHECKSUM) != lw_crc32(blob, ALMANAC_CHECKSUM)) {
        return false;
    }

    uint32_t latest_allowed = day_number((lw_date_t){2200, 12, 31});
    out->revision = get_u32(blob + ALMANAC_REVISION);
    out->total = get_u32(blob + ALMANAC_TOTAL);
    out->archived_through = get_u32(blob + ALMANAC_FLOOR);
    out->collection = (uint16_t)(blob[6] | ((uint16_t)blob[7] << 8));
    if (out->revision == 0 || out->total > latest_allowed ||
        out->archived_through > latest_allowed || out->collection >= (1u << LW_ALMANAC_KEEPSAKES)) {
        return false;
    }

    unsigned recent_count = out->total < LW_ALMANAC_RECENT ? out->total : LW_ALMANAC_RECENT;
    unsigned archived_count = out->total - recent_count;
    if (archived_count > out->archived_through || (archived_count == 0 && out->archived_through != 0)) {
        return false;
    }

    uint32_t previous = latest_allowed + 1;
    uint16_t recent_collection = 0;
    for (unsigned i = 0; i < LW_ALMANAC_RECENT; i++) {
        uint32_t entry = get_u32(blob + ALMANAC_RECENT + i * 4);
        out->recent[i] = entry;
        if (i >= recent_count) {
            if (entry != 0) {
                return false;
            }
            continue;
        }

        uint32_t day = entry >> 4;
        unsigned keepsake = entry & 15u;
        if (day <= out->archived_through || day >= previous || keepsake >= LW_ALMANAC_KEEPSAKES) {
            return false;
        }
        lw_date_t date;
        lw_civil_from_days((int)day - 1, &date);
        if (keepsake / LW_ALMANAC_TRAILS != (unsigned)season_for(date.month)) {
            return false;
        }
        recent_collection |= (uint16_t)(1u << keepsake);
        previous = day;
    }

    uint16_t archived_collection = out->collection & (uint16_t)~recent_collection;
    unsigned archived_kinds = 0;
    while (archived_collection != 0) {
        archived_collection &= (uint16_t)(archived_collection - 1u);
        archived_kinds++;
    }
    return (recent_collection & out->collection) == recent_collection && archived_kinds <= archived_count;
}

void lw_almanac_load(lw_almanac_t *almanac)
{
    memset(almanac, 0, sizeof(*almanac));
    const lw_platform_t *platform = lw_platform_get();
    if (platform == NULL || platform->storage_read == NULL) {
        return;
    }
    lw_almanac_t candidate = {0};
    for (unsigned i = 0; i < 2; i++) {
        if (read_slot(platform, slots[i], &candidate) && candidate.revision > almanac->revision) {
            *almanac = candidate;
        }
    }
}

static bool write_slot(const lw_platform_t *platform, const char *key, const lw_almanac_t *almanac)
{
    uint8_t blob[ALMANAC_BYTES] = {0};
    memcpy(blob, "LWAL", 4);
    blob[4] = ALMANAC_VERSION;
    blob[6] = (uint8_t)almanac->collection;
    blob[7] = (uint8_t)(almanac->collection >> 8);
    put_u32(blob + ALMANAC_REVISION, almanac->revision);
    put_u32(blob + ALMANAC_TOTAL, almanac->total);
    put_u32(blob + ALMANAC_FLOOR, almanac->archived_through);
    for (unsigned i = 0; i < LW_ALMANAC_RECENT; i++) {
        put_u32(blob + ALMANAC_RECENT + i * 4, almanac->recent[i]);
    }
    put_u32(blob + ALMANAC_CHECKSUM, lw_crc32(blob, ALMANAC_CHECKSUM));
    return platform->storage_write(key, blob, sizeof(blob));
}

static unsigned find_day(const lw_almanac_t *almanac, uint32_t day)
{
    unsigned index = 0;
    while (index < LW_ALMANAC_RECENT && (almanac->recent[index] >> 4) > day) {
        index++;
    }
    return index;
}

int lw_almanac_claimed(const lw_almanac_t *almanac, lw_date_t date)
{
    if (almanac == NULL || !lw_date_valid(date)) {
        return -1;
    }
    uint32_t day = day_number(date);
    unsigned index = find_day(almanac, day);
    if (index < LW_ALMANAC_RECENT && (almanac->recent[index] >> 4) == day) {
        return (int)(almanac->recent[index] & 15u);
    }
    return -1;
}

bool lw_almanac_available(const lw_almanac_t *almanac, lw_date_t date)
{
    if (almanac == NULL || !lw_date_valid(date) || almanac->revision == UINT32_MAX) {
        return false;
    }
    uint32_t day = day_number(date);
    unsigned index = find_day(almanac, day);
    return day > almanac->archived_through && index < LW_ALMANAC_RECENT &&
           (almanac->recent[index] >> 4) != day;
}

lw_almanac_result_t lw_almanac_claim(lw_almanac_t *almanac, lw_date_t date, unsigned trail)
{
    lw_almanac_day_t description;
    if (almanac == NULL || trail >= LW_ALMANAC_TRAILS || !lw_almanac_describe(date, &description)) {
        return LW_ALMANAC_INVALID;
    }

    uint32_t day = day_number(date);
    unsigned index = find_day(almanac, day);
    if (day <= almanac->archived_through || index == LW_ALMANAC_RECENT) {
        return LW_ALMANAC_TOO_OLD;
    }
    if ((almanac->recent[index] >> 4) == day) {
        return LW_ALMANAC_SAME_DAY;
    }

    const lw_platform_t *platform = lw_platform_get();
    if (platform == NULL || platform->storage_write == NULL || almanac->revision == UINT32_MAX) {
        return LW_ALMANAC_STORAGE_ERROR;
    }

    lw_almanac_t updated = *almanac;
    uint32_t oldest = updated.recent[LW_ALMANAC_RECENT - 1] >> 4;
    if (oldest != 0) {
        updated.archived_through = oldest;
    }
    memmove(updated.recent + index + 1, updated.recent + index,
            (LW_ALMANAC_RECENT - index - 1) * sizeof(updated.recent[0]));
    unsigned keepsake = description.keepsake[trail];
    updated.recent[index] = (day << 4) | keepsake;
    updated.collection |= (uint16_t)(1u << keepsake);
    updated.total++;
    updated.revision++;
    if (!write_slot(platform, slots[updated.revision % 2], &updated)) {
        return LW_ALMANAC_STORAGE_ERROR;
    }
    *almanac = updated;
    return LW_ALMANAC_SAVED;
}

bool lw_almanac_recent(const lw_almanac_t *almanac, unsigned index, lw_date_t *date, unsigned *keepsake)
{
    if (almanac == NULL || index >= LW_ALMANAC_RECENT || almanac->recent[index] == 0) {
        return false;
    }
    uint32_t entry = almanac->recent[index];
    if (date != NULL) {
        lw_civil_from_days((int)(entry >> 4) - 1, date);
    }
    if (keepsake != NULL) {
        *keepsake = entry & 15u;
    }
    return true;
}

uint32_t lw_almanac_next_milestone(uint32_t total)
{
    static const uint32_t milestones[] = {1, 3, 7, 14, 30};
    for (unsigned i = 0; i < sizeof(milestones) / sizeof(milestones[0]); i++) {
        if (total < milestones[i]) {
            return milestones[i];
        }
    }
    return 0;
}

bool lw_almanac_reset(lw_almanac_t *almanac)
{
    if (almanac->total == 0) {
        return true;
    }
    const lw_platform_t *platform = lw_platform_get();
    if (platform == NULL || platform->storage_write == NULL || almanac->revision == UINT32_MAX) {
        return false;
    }

    lw_almanac_t empty = {.revision = almanac->revision + 1};
    unsigned slot = empty.revision % 2;
    if (!write_slot(platform, slots[slot], &empty)) {
        return false;
    }

    /* If mirroring fails, the newer primary still wins on the next load. */
    write_slot(platform, slots[1 - slot], &empty);
    *almanac = empty;
    return true;
}
