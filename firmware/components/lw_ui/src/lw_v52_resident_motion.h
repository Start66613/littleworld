/* Optional living-room resident motion; no LVGL, storage, or art dependencies.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LW_RESIDENT_SEATED, LW_RESIDENT_RISE, LW_RESIDENT_WALK,
    LW_RESIDENT_ACTIVITY, LW_RESIDENT_SIT
} lw_resident_phase_t;

#include "lw_v52_resident_decision.h"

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
    uint32_t decision_id, decision_time;
    lw_resident_activity_t decision_choice;
    uint8_t leg, actor, decision_state;
    bool returning, ready;
} lw_resident_motion_t;

enum {
    LW_RESIDENT_COUNT = 2, LW_RESIDENT_MAX_TICK_MS = 200,
    /* Clear foot space left of the pet bed in the actual 1024x600 backdrop. */
    LW_RESIDENT_SHELF_X = 836, LW_RESIDENT_SHELF_Y = 418
};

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
/* Holds apply only to an actor at an activity anchor; other actors remain live. */
void lw_resident_room_motion_tick_holding(lw_resident_room_motion_t *room, uint32_t elapsed_ms,
                                         bool allow_departure, unsigned hold_mask);

bool lw_resident_decision_begin(lw_resident_room_motion_t *room, unsigned role,
    uint32_t id, uint32_t now, lw_resident_decision_query_t *out);
bool lw_resident_decision_accept(lw_resident_room_motion_t *room, unsigned role,
    uint32_t id, uint32_t now, lw_resident_activity_t choice);
void lw_resident_decision_cancel(lw_resident_room_motion_t *room, unsigned role);
/* User tap at a validated object. Only schedule from a real seated pose. */
bool lw_resident_motion_choose_now(lw_resident_room_motion_t *room, unsigned role, lw_resident_activity_t action);
