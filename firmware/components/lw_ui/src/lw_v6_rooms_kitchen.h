/* Shared fixture state. The native world owns and persists it. SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LW_V6_KITCHEN_EMPTY = 0,
    LW_V6_KITCHEN_PREPARED,
    LW_V6_KITCHEN_HEATING,
    LW_V6_KITCHEN_READY,
    LW_V6_KITCHEN_SERVED
} lw_v6_kitchen_phase_t;

typedef enum {
    LW_V6_KITCHEN_NO_RECIPE = 0,
    LW_V6_KITCHEN_MILLET,
    LW_V6_KITCHEN_SOUP
} lw_v6_kitchen_recipe_t;

typedef enum {
    LW_V6_KITCHEN_PREPARE,
    LW_V6_KITCHEN_CANCEL_PREP,
    LW_V6_KITCHEN_HEAT,
    LW_V6_KITCHEN_SERVE,
    LW_V6_KITCHEN_SIT,
    LW_V6_KITCHEN_RISE,
    LW_V6_KITCHEN_BITE,
    LW_V6_KITCHEN_CLEAR
} lw_v6_kitchen_command_t;

typedef enum {
    LW_V6_KITCHEN_REJECTED = 0,
    LW_V6_KITCHEN_APPLIED,
    LW_V6_KITCHEN_FINISHED_PORTION
} lw_v6_kitchen_result_t;

enum { LW_V6_KITCHEN_PLAYER = 2, LW_V6_KITCHEN_BITES = 3 };

typedef struct {
    uint32_t heat_until;
    uint32_t served_since;
    uint32_t next_bite[2];
    uint8_t phase;
    uint8_t recipe;
    uint8_t cook;
    uint8_t seated; /* Role 0/1 own chair 0/1. Bit set only after sitting completes. */
    uint8_t bites[2];
} lw_v6_kitchen_t;

/* All-zero is a valid new kitchen. Times are shared monotonic world seconds.
 * The world validates actor location and visual completion before committing.
 * Player actions may use fixtures but cannot occupy a resident seat or eat. */
bool lw_v6_kitchen_valid(const lw_v6_kitchen_t *state);
bool lw_v6_kitchen_can(const lw_v6_kitchen_t *state, uint32_t now, unsigned actor,
                       lw_v6_kitchen_command_t command, lw_v6_kitchen_recipe_t recipe);
lw_v6_kitchen_result_t lw_v6_kitchen_do(lw_v6_kitchen_t *state, uint32_t now, unsigned actor,
                                       lw_v6_kitchen_command_t command, lw_v6_kitchen_recipe_t recipe);
/* Returns true once per cooked batch when heating has actually elapsed. */
bool lw_v6_kitchen_tick(lw_v6_kitchen_t *state, uint32_t now);
