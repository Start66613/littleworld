/* Little World V6. Same executor for the interactive LVGL build and the
 * accelerated, explicitly flagged headless experiment. SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v6_memory.h"
#include "lw_v6_bank.h"

typedef enum {
    LW_PHASE_DECIDE, LW_PHASE_OFFER, LW_PHASE_RISE, LW_PHASE_WALK, LW_PHASE_CHAIR_IN,
    LW_PHASE_CHAIR_OUT, LW_PHASE_SIT, LW_PHASE_ACT, LW_PHASE_WAIT_PAGE,
    LW_PHASE_TAKE, LW_PHASE_READ, LW_PHASE_PUT, LW_PHASE_EXIT, LW_PHASE_ENTER,
    LW_PHASE_SPEAK, LW_PHASE_LISTEN, LW_PHASE_BITE, LW_PHASE_COUNT
} lw_life_phase_t;

typedef struct {
    uint8_t action, target, reason;
    int16_t score;
    uint32_t cause;
} lw_life_option_t;
typedef struct {
    uint8_t actor, room, kind, frame, opacity;
    int16_t x, y;
    bool behind, reading;
    uint32_t token;
} lw_life_pose_t;

typedef struct {
    lw_life_option_t choices[LW_V6_PROVIDER_MAX_OPTIONS], intent;
    lw_v6_provider_request_t request;
    lw_v6_library_page_t page;
    lw_v6_room_route_t route;
    lw_v6_room_point_t goal, segment_start;
    uint32_t started_s, phase_ms, duration_ms, walk_ms, offer_at, lease;
    uint32_t token, ack, invalidated, timeout, next_online_s, retry_read_s;
    uint32_t success, dropped, rejected, distance, segment_q8, blocked_ms;
    uint32_t last_decision_s, last_completion_s, longest_wait, recalled;
    uint8_t phase, count, route_index, heading, destination, source, actor;
    uint8_t ack_flags, detail, role_partner, read_stage, recipe, order_hint, mask;
    uint32_t avoid_until;
    uint8_t last_frame, last_clip, last_reason, blocked_action, blocked_target;
    bool book_reserved, rerouted, choice_ready, suspended, canceled, offered;
    char speech[176], status[112];
} lw_life_plan_t;

typedef struct {
    bool kitchen, bedroom, yard, read[2], cat;
    bool model, experiment;
    int16_t temperature;
    bool temperature_valid;
    uint8_t camera;  /* Informational only. Never a resident location. */
} lw_life_caps_t;

/* Page I/O may remain pending, but a pending request never becomes an event. */
typedef int (*lw_life_fetch_t)(void *ctx, unsigned actor, const lw_v6_library_entry_t *book,
                               uint32_t page, lw_v6_library_page_t *out);
typedef struct {
    lw_life_state_t state;
    lw_life_plan_t plan[2];
    lw_life_caps_t caps;
    const lw_cel_bank_t *bank;
    lw_v6_library_entry_t catalog[LW_LIFE_BOOKS];
    uint32_t book_count, bad_books[4], uptime_ms, subsecond, next_lease, missed_frames;
    uint32_t provider_accepted, provider_late, day_faults, interrupts, collisions;
    uint32_t frame_token, blocked[2];
    bool day_invalid, paused;
    lw_life_fetch_t fetch;
    void *fetch_context;
} lw_life_t;

void lw_life_resume(lw_life_t *world, const lw_cel_bank_t *bank, lw_life_caps_t caps,
                    lw_life_fetch_t fetch, void *context);
bool lw_life_catalog(lw_life_t *world, const lw_v6_library_t *library);
int lw_life_fetch_sync(void *lib, unsigned actor, const lw_v6_library_entry_t *book,
                       uint32_t page, lw_v6_library_page_t *out);
void lw_life_observe(lw_life_t *world, uint32_t day, unsigned minute, unsigned sky,
                     uint8_t daylight, uint8_t dusk);
void lw_life_step(lw_life_t *world, unsigned dt_ms, uint32_t monotonic_ms);
lw_life_pose_t lw_life_pose(const lw_life_t *world, unsigned actor);
bool lw_life_present(lw_life_t *world, unsigned actor, uint32_t token, unsigned flags);
void lw_life_interrupt(lw_life_t *world, unsigned actor, const char *reason);
bool lw_life_suggest(lw_life_t *world, unsigned actor, unsigned action, unsigned target);
bool lw_life_fixture(lw_life_t *world, unsigned command, unsigned recipe);
bool lw_life_verify(const lw_life_t *world);
bool lw_life_adjacent(unsigned from, unsigned to);
const char *lw_life_phase_name(unsigned phase);
unsigned lw_life_next_quantum(const lw_life_t *world);
