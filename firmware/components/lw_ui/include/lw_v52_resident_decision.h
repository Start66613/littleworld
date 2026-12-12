/* Model-neutral room action contract. SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>

typedef enum {
    /* BOOKS observes the bookshelf; it does not pick up a book. */
    LW_RESIDENT_WINDOW, LW_RESIDENT_RUG, LW_RESIDENT_BOOKS, LW_RESIDENT_WATCH_PET,
    LW_RESIDENT_ACTIVITY_COUNT
} lw_resident_activity_t;
#define LW_RESIDENT_ACTION_BIT(a) (1u << (unsigned)(a))
typedef struct {
    uint32_t id;
    unsigned role, allowed;
    lw_resident_activity_t suggested;
} lw_resident_decision_query_t;
