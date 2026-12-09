/* Little World shared live cat state, independent of mounted scenes. SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    CAT_WALK, CAT_REST, CAT_AWAY, CAT_TO_BED, CAT_NAPPING, CAT_FROM_BED
} lw_cat_phase_t;

/* No asset pointers or objects: an outdoor route can pause while the room
 * is mounted and resume when the courtyard returns. */
typedef struct {
    bool valid, left, settle, ready_to_move, completed_first_tour, reacting, react_after_rise;
    unsigned phase, perch, travel_ms;
    uint32_t rng, phase_age, excursion_age, excursion_wait, pause_ms;
    int x, y;
} lw_pet_yard_life_t;

typedef struct {
    lw_cat_phase_t phase;
    lw_pet_yard_life_t yard[3];
    uint32_t rng, elapsed, duration, excursion_age, excursion_after;
    uint32_t nap_age, nap_after, nap_started;
    int path_from, path_to;
    bool left, authored_bed_entry;
} lw_cat_life_t;

extern lw_cat_life_t lw_v52_cat_life;

static inline bool lw_cat_at_home_bed(void)
{
    return lw_v52_cat_life.phase >= CAT_TO_BED;
}
