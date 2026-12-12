/* Two servings and explicit fixture transitions for the Little World kitchen. SPDX-License-Identifier: MIT */
#include "lw_v6_rooms_kitchen.h"

enum { BITE_SECONDS = 3, SAFE_TO_DISCARD_SECONDS = 20 * 60 };

bool lw_v6_kitchen_valid(const lw_v6_kitchen_t *state)
{
    if (state == 0 || state->phase > LW_V6_KITCHEN_SERVED || state->recipe > LW_V6_KITCHEN_SOUP ||
        state->cook > LW_V6_KITCHEN_PLAYER || state->seated > 3) return false;
    if ((state->phase == LW_V6_KITCHEN_EMPTY) != (state->recipe == LW_V6_KITCHEN_NO_RECIPE))
        return false;
    if (state->phase != LW_V6_KITCHEN_HEATING && state->heat_until != 0) return false;
    if (state->phase != LW_V6_KITCHEN_SERVED)
        return state->served_since == 0 && state->bites[0] == 0 && state->bites[1] == 0 &&
               state->next_bite[0] == 0 && state->next_bite[1] == 0;
    return state->bites[0] <= LW_V6_KITCHEN_BITES && state->bites[1] <= LW_V6_KITCHEN_BITES;
}

static bool reached(uint32_t now, uint32_t until) { return now - until <= UINT32_MAX / 2u; }

bool lw_v6_kitchen_can(const lw_v6_kitchen_t *state, uint32_t now, unsigned actor,
                       lw_v6_kitchen_command_t command, lw_v6_kitchen_recipe_t recipe)
{
    if (!lw_v6_kitchen_valid(state) || actor > LW_V6_KITCHEN_PLAYER ||
        (unsigned)recipe > LW_V6_KITCHEN_SOUP) return false;
    const bool resident = actor < LW_V6_KITCHEN_PLAYER;
    const unsigned seat = 1u << actor;
    switch (command) {
    case LW_V6_KITCHEN_PREPARE:
        return state->phase == LW_V6_KITCHEN_EMPTY && recipe != LW_V6_KITCHEN_NO_RECIPE;
    case LW_V6_KITCHEN_CANCEL_PREP:
        return state->phase == LW_V6_KITCHEN_PREPARED && (actor == state->cook || !resident);
    case LW_V6_KITCHEN_HEAT:
        return state->phase == LW_V6_KITCHEN_PREPARED;
    case LW_V6_KITCHEN_SERVE:
        return state->phase == LW_V6_KITCHEN_READY;
    case LW_V6_KITCHEN_SIT:
        return resident && (state->seated & seat) == 0;
    case LW_V6_KITCHEN_RISE:
        return resident && (state->seated & seat) != 0;
    case LW_V6_KITCHEN_BITE:
        return resident && state->phase == LW_V6_KITCHEN_SERVED && (state->seated & seat) != 0 &&
               state->bites[actor] > 0 && reached(now, state->next_bite[actor]);
    case LW_V6_KITCHEN_CLEAR:
        if (state->phase != LW_V6_KITCHEN_SERVED) return false;
        if (state->bites[0] == 0 && state->bites[1] == 0) return true;
        return state->seated == 0 &&
               (!resident || reached(now, state->served_since + SAFE_TO_DISCARD_SECONDS));
    default:
        return false;
    }
}

static void clear_counter(lw_v6_kitchen_t *state)
{
    const uint8_t seated = state->seated;
    *state = (lw_v6_kitchen_t){.seated = seated};
}

lw_v6_kitchen_result_t lw_v6_kitchen_do(lw_v6_kitchen_t *state, uint32_t now, unsigned actor,
                                       lw_v6_kitchen_command_t command, lw_v6_kitchen_recipe_t recipe)
{
    if (!lw_v6_kitchen_can(state, now, actor, command, recipe)) return LW_V6_KITCHEN_REJECTED;
    switch (command) {
    case LW_V6_KITCHEN_PREPARE:
        state->phase = LW_V6_KITCHEN_PREPARED;
        state->recipe = (uint8_t)recipe;
        state->cook = (uint8_t)actor;
        break;
    case LW_V6_KITCHEN_CANCEL_PREP:
    case LW_V6_KITCHEN_CLEAR:
        clear_counter(state);
        break;
    case LW_V6_KITCHEN_HEAT:
        state->phase = LW_V6_KITCHEN_HEATING;
        state->cook = (uint8_t)actor;
        state->heat_until = now + (state->recipe == LW_V6_KITCHEN_MILLET ? 90u : 120u);
        break;
    case LW_V6_KITCHEN_SERVE:
        state->phase = LW_V6_KITCHEN_SERVED;
        state->served_since = now;
        state->next_bite[0] = state->next_bite[1] = now;
        state->bites[0] = state->bites[1] = LW_V6_KITCHEN_BITES;
        break;
    case LW_V6_KITCHEN_SIT:
        state->seated |= (uint8_t)(1u << actor);
        break;
    case LW_V6_KITCHEN_RISE:
        state->seated &= (uint8_t)~(1u << actor);
        break;
    case LW_V6_KITCHEN_BITE:
        --state->bites[actor];
        state->next_bite[actor] = now + BITE_SECONDS;
        if (state->bites[actor] == 0) return LW_V6_KITCHEN_FINISHED_PORTION;
        break;
    default:
        return LW_V6_KITCHEN_REJECTED;
    }
    return LW_V6_KITCHEN_APPLIED;
}

bool lw_v6_kitchen_tick(lw_v6_kitchen_t *state, uint32_t now)
{
    if (!lw_v6_kitchen_valid(state) || state->phase != LW_V6_KITCHEN_HEATING ||
        !reached(now, state->heat_until)) return false;
    state->phase = LW_V6_KITCHEN_READY;
    state->heat_until = 0;
    return true;
}
