/* One writer per mounted world. Paths are fixed under life/save. SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v6_memory.h"
typedef enum {
    LW_STORE_FRESH, LW_STORE_OK, LW_STORE_RECOVERED, LW_STORE_IO,
    LW_STORE_CORRUPT, LW_STORE_FUTURE, LW_STORE_CONFLICT
} lw_store_result_t;
typedef struct {
    char path[320];
    uint32_t sequence, archived, generation, bytes_written, commits, errors;
    uint32_t diary_day[2];
    uint8_t slot;
    bool writable;
    lw_store_result_t status;
} lw_life_store_t;

lw_store_result_t lw_life_store_open(lw_life_store_t *store, const char *root,
                                     lw_life_state_t *state, uint32_t seed);
bool lw_life_store_save(lw_life_store_t *store, const lw_life_state_t *state);
bool lw_life_store_event(const lw_life_store_t *store, uint32_t id, lw_life_event_t *event);
bool lw_life_store_diary(const lw_life_store_t *store, unsigned actor, uint32_t day,
                         lw_life_diary_t *diary);
const char *lw_life_store_status(lw_store_result_t result);
