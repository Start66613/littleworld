/* Optional living-room resident motion; no LVGL, storage, or art dependencies.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LW_RESIDENT_SEATED, LW_RESIDENT_RISE, LW_RESIDENT_WALK,
    LW_RESIDENT_ACTIVITY, LW_RESIDENT_SIT
} lw_resident_phase_t;

typedef enum {
    LW_RESIDENT_WINDOW, LW_RESIDENT_RUG, LW_RESIDENT_BOOKS, LW_RESIDENT_WATCH_PET,
    LW_RESIDENT_ACTIVITY_COUNT
} lw_resident_activity_t;

typedef enum {
    LW_RESIDENT_DOWN, LW_RESIDENT_LEFT, LW_RESIDENT_RIGHT, LW_RESIDENT_UP
} lw_resident_facing_t;

typedef struct { int16_t x, y; } lw_resident_point_t; /* bottom center (feet), 1024x600 base art */

typedef struct {
    lw_resident_point_t feet;
    lw_resident_phase_t phase;
    lw_resident_activity_t activity;
    lw_resident_facing_t facing;
    uint32_t phase_ms;
    uint32_t walk_ms; /* continues across corners; drives authored directional walk frames */
} lw_resident_pose_t;

typedef struct {
    lw_resident_pose_t pose;
    uint32_t random, duration_ms, route_ms;
    uint8_t leg, actor;
    bool returning, ready;
} lw_resident_motion_t;

enum { LW_RESIDENT_COUNT = 2, LW_RESIDENT_MAX_TICK_MS = 200 };

typedef struct { lw_resident_motion_t actors[LW_RESIDENT_COUNT]; } lw_resident_room_motion_t;

/* Pass a bit only for actors with reviewed art for ALL of their moves AND a
 * fully separable seated scene in the chosen room phase/outfit. Missing art
 * produces static SEATED poses; never use a seated sprite for a walking pose.
 * Set once when mounting a scene or when its complete art set changes. */
void lw_resident_room_motion_init(lw_resident_room_motion_t *room, uint32_t seed, uint8_t ready_mask);
/* Pass active elapsed time only. Large gaps are bounded, no catch-up after pause.
 * Pass allow_departure=false to finish existing excursions without starting new
 * ones (for example, before presenting an authored paired couch reaction). */
void lw_resident_room_motion_tick(lw_resident_room_motion_t *room, uint32_t elapsed_ms, bool allow_departure);
