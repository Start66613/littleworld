/* Foot-space routes for the V5.1/5.2 living-room art, not hit screens or RGB crops.
 * SPDX-License-Identifier: MIT */
#include "lw_v52_resident_motion.h"

enum { COUCH_EDGE_Y = 389, WALK_Y = 418, WALK_PX_PER_S = 48 };
enum { RISE_MS = 560, SIT_MS = 520, LEGS = 3, DECISION_TIMEOUT_MS = 2400 };
enum { DECISION_UNUSED, DECISION_PENDING, DECISION_ACCEPTED, DECISION_LOCAL, DECISION_TAP };

typedef struct {
    lw_resident_point_t seats;
    lw_resident_point_t destinations[2];
    lw_resident_activity_t activities[2];
} resident_stage_t;

/* Each resident stays in a separate lane even with two excursions active.
 * The upper corridor is in front of the sofa/side table; farther south the
 * feet stay inside the rug/open floor and clear of the to-do panel and pet bed. */
static const resident_stage_t stages[LW_RESIDENT_COUNT] = {
    {{455, 367}, {{207, WALK_Y}, {325, 490}}, {LW_RESIDENT_WINDOW, LW_RESIDENT_RUG}},
    {{575, 367}, {{LW_RESIDENT_SHELF_X, LW_RESIDENT_SHELF_Y}, {692, 480}}, {LW_RESIDENT_BOOKS, LW_RESIDENT_WATCH_PET}},
};

static uint32_t random_next(uint32_t *state)
{
    uint32_t x = *state ? *state : UINT32_C(0x68caef07);
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *state = x;
}

static unsigned destination(const lw_resident_motion_t *actor)
{
    return actor->pose.activity == stages[actor->actor].activities[1];
}

static lw_resident_point_t waypoint(const lw_resident_motion_t *actor, unsigned index)
{
    if (actor->returning) index = LEGS - index;
    const resident_stage_t *stage = &stages[actor->actor];
    const lw_resident_point_t target = stage->destinations[destination(actor)];
    switch (index) {
        case 0: return (lw_resident_point_t){stage->seats.x, COUCH_EDGE_Y};
        case 1: return (lw_resident_point_t){stage->seats.x, WALK_Y};
        case 2: return (lw_resident_point_t){target.x, WALK_Y};
        default: return target;
    }
}

static void change_phase(lw_resident_motion_t *actor, lw_resident_phase_t phase, uint32_t duration)
{
    actor->pose.phase = phase;
    actor->pose.phase_ms = 0;
    actor->duration_ms = duration;
}

static void end_walk(lw_resident_motion_t *actor)
{
    if (actor->returning) {
        actor->pose.facing = LW_RESIDENT_DOWN;
        change_phase(actor, LW_RESIDENT_SIT, SIT_MS);
    } else {
        actor->pose.facing = destination(actor) ? LW_RESIDENT_DOWN : LW_RESIDENT_UP;
        change_phase(actor, LW_RESIDENT_ACTIVITY, 4500u + random_next(&actor->random) % 6501u);
    }
}

static void start_walk(lw_resident_motion_t *actor, bool returning)
{
    actor->returning = returning;
    actor->leg = 0;
    actor->route_ms = 0;
    actor->pose.walk_ms = 0;
    actor->pose.feet = waypoint(actor, 0);
    change_phase(actor, LW_RESIDENT_WALK, 0);
}

static int16_t interpolate(int16_t from, int16_t to, uint32_t step, uint32_t duration)
{
    // Round in position space, so reverse and forward use the same pixel grid.
    const int d = (int)duration;
    return (int16_t)(((d - (int)step) * from + (int)step * to + d / 2) / d);
}

static uint32_t walk(lw_resident_motion_t *actor, uint32_t elapsed)
{
    const lw_resident_point_t from = waypoint(actor, actor->leg), to = waypoint(actor, actor->leg + 1u);
    const int dx = to.x - from.x, dy = to.y - from.y;
    const unsigned distance = (unsigned)((dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy));
    const uint32_t duration = (1000u * distance + WALK_PX_PER_S - 1u) / WALK_PX_PER_S;
    if (duration == 0) {
        if (++actor->leg == LEGS) end_walk(actor);
        return elapsed;
    }
    const uint32_t left = duration - actor->route_ms;
    const uint32_t step = elapsed < left ? elapsed : left;
    actor->route_ms += step;
    actor->pose.walk_ms += step;
    actor->pose.phase_ms += step;
    actor->pose.facing = dx ? (dx < 0 ? LW_RESIDENT_LEFT : LW_RESIDENT_RIGHT)
                           : (dy < 0 ? LW_RESIDENT_UP : LW_RESIDENT_DOWN);
    actor->pose.feet.x = interpolate(from.x, to.x, actor->route_ms, duration);
    actor->pose.feet.y = interpolate(from.y, to.y, actor->route_ms, duration);
    if (actor->route_ms == duration) {
        actor->route_ms = 0;
        if (++actor->leg == LEGS) end_walk(actor);
    }
    return elapsed - step;
}

static void tick_actor(lw_resident_motion_t *actor, uint32_t elapsed, bool allow_departure)
{
    while (elapsed && actor->ready) {
        if (actor->pose.phase == LW_RESIDENT_WALK) {
            elapsed = walk(actor, elapsed);
            continue;
        }
        if (actor->pose.phase == LW_RESIDENT_SEATED && !allow_departure) break;
        const uint32_t left = actor->duration_ms - actor->pose.phase_ms;
        const uint32_t step = elapsed < left ? elapsed : left;
        actor->pose.phase_ms += step;
        elapsed -= step;
        /* Transition clips share a continuous bottom-center with adjacent
         * walk/seated poses. No anchor teleport at clip boundaries. */
        if (actor->pose.phase == LW_RESIDENT_RISE || actor->pose.phase == LW_RESIDENT_SIT) {
            const int16_t seat_y = stages[actor->actor].seats.y;
            const uint32_t progress = actor->pose.phase == LW_RESIDENT_RISE
                ? actor->pose.phase_ms : actor->duration_ms - actor->pose.phase_ms;
            actor->pose.feet.y = interpolate(seat_y, COUCH_EDGE_Y, progress, actor->duration_ms);
        }
        if (step != left) continue;
        switch (actor->pose.phase) {
            case LW_RESIDENT_SEATED:
                actor->pose.activity = stages[actor->actor].activities[random_next(&actor->random) % 2u];
                if (actor->decision_state == DECISION_ACCEPTED || actor->decision_state == DECISION_TAP)
                    actor->pose.activity = actor->decision_choice;
                actor->decision_state = DECISION_LOCAL;
                change_phase(actor, LW_RESIDENT_RISE, RISE_MS);
                break;
            case LW_RESIDENT_RISE:
                start_walk(actor, false);
                break;
            case LW_RESIDENT_ACTIVITY:
                start_walk(actor, true);
                break;
            case LW_RESIDENT_SIT:
                actor->pose.feet = stages[actor->actor].seats;
                actor->decision_state = DECISION_UNUSED;
                change_phase(actor, LW_RESIDENT_SEATED, 10000u + random_next(&actor->random) % 18001u);
                break;
            case LW_RESIDENT_WALK: /* serviced before normal phase timers */ break;
        }
    }
}

void lw_resident_room_motion_init(lw_resident_room_motion_t *room, uint32_t seed, uint8_t ready_mask)
{
    *room = (lw_resident_room_motion_t){0};
    for (unsigned i = 0; i < LW_RESIDENT_COUNT; ++i) {
        lw_resident_motion_t *actor = &room->actors[i];
        actor->actor = (uint8_t)i;
        actor->random = random_next(&seed);
        actor->ready = (ready_mask & (1u << i)) != 0;
        actor->pose.feet = stages[i].seats;
        actor->pose.activity = stages[i].activities[0];
        change_phase(actor, LW_RESIDENT_SEATED, 4500u + 3600u * i + random_next(&actor->random) % 3001u);
    }
}

void lw_resident_room_motion_tick(lw_resident_room_motion_t *room, uint32_t elapsed_ms, bool allow_departure)
{
    lw_resident_room_motion_tick_holding(room, elapsed_ms, allow_departure, 0);
}

void lw_resident_room_motion_tick_holding(lw_resident_room_motion_t *room, uint32_t elapsed_ms,
                                         bool allow_departure, unsigned hold_mask)
{
    if (elapsed_ms > LW_RESIDENT_MAX_TICK_MS) elapsed_ms = LW_RESIDENT_MAX_TICK_MS;
    for (unsigned i = 0; i < LW_RESIDENT_COUNT; ++i) {
        if ((hold_mask & (1u << i)) && room->actors[i].pose.phase == LW_RESIDENT_ACTIVITY) continue;
        tick_actor(&room->actors[i], elapsed_ms, allow_departure);
    }
}

static unsigned allowed_actions(unsigned role)
{
    return LW_RESIDENT_ACTION_BIT(stages[role].activities[0]) |
           LW_RESIDENT_ACTION_BIT(stages[role].activities[1]);
}

bool lw_resident_decision_begin(lw_resident_room_motion_t *room, unsigned role,
    uint32_t id, uint32_t now, lw_resident_decision_query_t *out)
{
    if (!out || role >= LW_RESIDENT_COUNT || id == 0) return false;
    lw_resident_motion_t *a = &room->actors[role];
    if (!a->ready || a->pose.phase != LW_RESIDENT_SEATED ||
        a->decision_state != DECISION_UNUSED ||
        a->duration_ms - a->pose.phase_ms < DECISION_TIMEOUT_MS) return false;
    uint32_t seed = a->random;
    *out = (lw_resident_decision_query_t){id, role, allowed_actions(role),
        stages[role].activities[random_next(&seed) % 2u]};
    a->decision_id = id;
    a->decision_time = now;
    a->decision_state = DECISION_PENDING;
    return true;
}

bool lw_resident_decision_accept(lw_resident_room_motion_t *room, unsigned role,
    uint32_t id, uint32_t now, lw_resident_activity_t choice)
{
    if (role >= LW_RESIDENT_COUNT) return false;
    lw_resident_motion_t *a = &room->actors[role];
    if (!a->ready || a->pose.phase != LW_RESIDENT_SEATED ||
        a->decision_state != DECISION_PENDING || a->decision_id != id) return false;
    a->decision_state = DECISION_LOCAL;
    if (now - a->decision_time >= DECISION_TIMEOUT_MS || (unsigned)choice >= LW_RESIDENT_ACTIVITY_COUNT ||
        !(allowed_actions(role) & LW_RESIDENT_ACTION_BIT(choice))) return false;
    a->decision_choice = choice;
    a->decision_state = DECISION_ACCEPTED;
    return true;
}

void lw_resident_decision_cancel(lw_resident_room_motion_t *room, unsigned role)
{
    if (role < LW_RESIDENT_COUNT &&
        (room->actors[role].decision_state == DECISION_PENDING ||
         room->actors[role].decision_state == DECISION_ACCEPTED ||
         room->actors[role].decision_state == DECISION_TAP))
        room->actors[role].decision_state = DECISION_LOCAL;
}

bool lw_resident_motion_choose_now(lw_resident_room_motion_t *room, unsigned role, lw_resident_activity_t action)
{
    if (role >= LW_RESIDENT_COUNT || (unsigned)action >= LW_RESIDENT_ACTIVITY_COUNT ||
        !(allowed_actions(role) & LW_RESIDENT_ACTION_BIT(action))) return false;
    lw_resident_motion_t *a = &room->actors[role];
    if (!a->ready || a->pose.phase != LW_RESIDENT_SEATED || a->decision_state == DECISION_TAP) return false;
    a->decision_choice = action;
    a->decision_state = DECISION_TAP;
    return true;
}
