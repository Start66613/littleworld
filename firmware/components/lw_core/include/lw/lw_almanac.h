/* SPDX-License-Identifier: MIT */
#pragma once

#include <stdint.h>

#include "lw/lw_time.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    LW_ALMANAC_TRAILS = 3,
    LW_ALMANAC_KEEPSAKES = 12,
    LW_ALMANAC_RECENT = 24,
};

typedef enum {
    LW_ALMANAC_SPRING,
    LW_ALMANAC_SUMMER,
    LW_ALMANAC_AUTUMN,
    LW_ALMANAC_WINTER,
} lw_almanac_season_t;

typedef enum {
    LW_ALMANAC_CLEAR,
    LW_ALMANAC_CLOUD,
    LW_ALMANAC_RAIN,
    LW_ALMANAC_MIST,
    LW_ALMANAC_SNOW,
} lw_almanac_weather_t;

typedef struct {
    lw_almanac_season_t season;
    lw_almanac_weather_t weather;
    uint8_t keepsake[LW_ALMANAC_TRAILS];
    uint8_t event[LW_ALMANAC_TRAILS]; /* Variation 0..3 for each trail. */
} lw_almanac_day_t;

typedef struct {
    uint32_t total;
    uint16_t collection; /* Bit i denotes keepsake i. */

    /* Persistence fields. Access dates through lw_almanac_recent(). */
    uint32_t revision;
    uint32_t archived_through;
    uint32_t recent[LW_ALMANAC_RECENT];
} lw_almanac_t;

typedef enum {
    LW_ALMANAC_SAVED,
    LW_ALMANAC_SAME_DAY,
    LW_ALMANAC_TOO_OLD,
    LW_ALMANAC_INVALID,
    LW_ALMANAC_STORAGE_ERROR,
} lw_almanac_result_t;

/** Describe the local civil day. Returns false for an invalid date. */
bool lw_almanac_describe(lw_date_t date, lw_almanac_day_t *out);

/** Load the latest valid record or start an empty almanac. Never writes. */
void lw_almanac_load(lw_almanac_t *almanac);

/** Returns the keepsake recorded for this date, or -1. */
int lw_almanac_claimed(const lw_almanac_t *almanac, lw_date_t date);

/** Returns whether this date is eligible to be recorded. */
bool lw_almanac_available(const lw_almanac_t *almanac, lw_date_t date);

/** Record one outing for this date. State changes after the save succeeds. */
lw_almanac_result_t lw_almanac_claim(lw_almanac_t *almanac, lw_date_t date, unsigned trail);

/** Read the latest outings by date, newest first, with optional outputs. */
bool lw_almanac_recent(const lw_almanac_t *almanac, unsigned index, lw_date_t *date, unsigned *keepsake);

/** Returns the next total-days milestone, or zero after the final milestone. */
uint32_t lw_almanac_next_milestone(uint32_t total);

/** Persist an empty almanac. Returns false when the primary write fails. */
bool lw_almanac_reset(lw_almanac_t *almanac);

#ifdef __cplusplus
}
#endif
