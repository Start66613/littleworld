/* SPDX-License-Identifier: MIT */
#include "lw_v52_wardrobe.h"

enum { REQUEST_TIMEOUT_MS = 2400, CHOICE_TTL_MS = 6 * 60 * 60 * 1000 };

typedef struct {
    lw_wardrobe_context_t context;
    uint32_t id, requested_ms, chosen_ms;
    unsigned choices;
    lw_outfit_t outfit;
    bool pending, chosen;
} wardrobe_slot_t;

/* One resident may be in both scenes on successive user visits. Keep those
 * choices distinct; there is no durable storage or background worker. */
static struct {
    wardrobe_slot_t slot[2][2];
    uint32_t recent_at[2][2];
    unsigned recent_available[2][2];
    bool enabled[2], temp_valid;
    float temperature;
    uint32_t sequence;
} wardrobe;

static bool wet(lw_env_sky_t sky)
{
    return (sky >= LW_ENV_SKY_DRIZZLE && sky <= LW_ENV_SKY_FREEZING) ||
           sky == LW_ENV_SKY_THUNDERSTORM;
}

lw_wardrobe_context_t lw_wardrobe_context(const lw_env_state_t *env, bool yard,
                                          bool temperature_valid, float temperature_c)
{
    const lw_env_sky_t sky = env && (unsigned)env->sky <= LW_ENV_SKY_UNKNOWN ?
                            env->sky : LW_ENV_SKY_UNKNOWN;
    lw_wardrobe_thermal_t thermal = LW_WARDROBE_MILD;
    if (sky == LW_ENV_SKY_SNOW || sky == LW_ENV_SKY_FREEZING) {
        thermal = LW_WARDROBE_COLD;
    } else if (temperature_valid && temperature_c >= -80.0f && temperature_c <= 60.0f) {
        thermal = temperature_c >= 25.0f ? LW_WARDROBE_HOT :
                  temperature_c >= 17.0f ? LW_WARDROBE_MILD :
                  temperature_c >= 9.0f ? LW_WARDROBE_COOL : LW_WARDROBE_COLD;
    } else if (wet(sky)) {
        thermal = LW_WARDROBE_COOL;
    }
    return (lw_wardrobe_context_t){thermal, sky, yard};
}

static unsigned eligible(lw_wardrobe_context_t ctx, unsigned available)
{
    unsigned candidate = LW_OUTFIT_BIT(LW_OUTFIT_BASE);
    if (ctx.thermal == LW_WARDROBE_COLD || ctx.thermal == LW_WARDROBE_COOL)
        candidate |= LW_OUTFIT_BIT(LW_OUTFIT_KNITS);
    if (ctx.yard && ctx.thermal == LW_WARDROBE_COLD)
        candidate |= LW_OUTFIT_BIT(LW_OUTFIT_WINTER);
    if (ctx.thermal == LW_WARDROBE_COOL ?
        (!ctx.yard || (!wet(ctx.sky) && ctx.sky != LW_ENV_SKY_UNKNOWN)) :
        (ctx.thermal == LW_WARDROBE_COLD && !ctx.yard))
        candidate |= LW_OUTFIT_BIT(LW_OUTFIT_LOUNGE);
    return (candidate & available) | LW_OUTFIT_BIT(LW_OUTFIT_BASE);
}

lw_outfit_t lw_wardrobe_local(lw_wardrobe_context_t ctx, unsigned available)
{
    const unsigned choices = eligible(ctx, available);
    if (choices & LW_OUTFIT_BIT(LW_OUTFIT_WINTER)) return LW_OUTFIT_WINTER;
    if (!ctx.yard && ctx.thermal == LW_WARDROBE_COOL &&
        (choices & LW_OUTFIT_BIT(LW_OUTFIT_LOUNGE))) return LW_OUTFIT_LOUNGE;
    if (choices & LW_OUTFIT_BIT(LW_OUTFIT_KNITS)) return LW_OUTFIT_KNITS;
    if (choices & LW_OUTFIT_BIT(LW_OUTFIT_LOUNGE)) return LW_OUTFIT_LOUNGE;
    return LW_OUTFIT_BASE;
}

void lw_v52_wardrobe_observe_temperature(bool valid, float temperature_c)
{
    wardrobe.temp_valid = valid;
    wardrobe.temperature = temperature_c;
}

static lw_wardrobe_context_t current(bool yard)
{
    return lw_wardrobe_context(lw_environment_shared(), yard, wardrobe.temp_valid, wardrobe.temperature);
}

static bool context_equal(lw_wardrobe_context_t a, lw_wardrobe_context_t b)
{
    return a.sky == b.sky && a.thermal == b.thermal && a.yard == b.yard;
}

static bool choice_valid(const wardrobe_slot_t *slot, lw_wardrobe_context_t ctx,
                         unsigned choices, uint32_t now)
{
    return slot->chosen && context_equal(slot->context, ctx) &&
        now - slot->chosen_ms < CHOICE_TTL_MS && (choices & LW_OUTFIT_BIT(slot->outfit));
}

lw_outfit_t lw_v52_wardrobe_pick(unsigned actor, bool yard, unsigned available, uint32_t now_ms)
{
    const lw_wardrobe_context_t ctx = current(yard);
    if (actor > 1u) return LW_OUTFIT_BASE;
    wardrobe.recent_at[actor][yard] = now_ms;
    wardrobe.recent_available[actor][yard] = available;
    wardrobe_slot_t *slot = &wardrobe.slot[actor][yard];
    if (wardrobe.enabled[actor] && choice_valid(slot, ctx, eligible(ctx, available), now_ms))
        return slot->outfit;
    slot->chosen = false;
    return lw_wardrobe_local(ctx, available);
}

unsigned lw_v52_wardrobe_recent_available(unsigned actor, bool yard, uint32_t now_ms)
{
    if (actor > 1u || now_ms - wardrobe.recent_at[actor][yard] > 1800u)
        return LW_OUTFIT_BIT(LW_OUTFIT_BASE);
    return wardrobe.recent_available[actor][yard] | LW_OUTFIT_BIT(LW_OUTFIT_BASE);
}

void lw_v52_wardrobe_ai_enable(unsigned actor, bool enabled)
{
    if (actor > 1u) return;
    wardrobe.enabled[actor] = enabled;
    if (!enabled) {
        wardrobe.slot[actor][false] = (wardrobe_slot_t){0};
        wardrobe.slot[actor][true] = (wardrobe_slot_t){0};
    }
}

bool lw_v52_wardrobe_ai_begin(unsigned actor, bool yard, unsigned available, uint32_t now_ms,
                             lw_wardrobe_query_t *out)
{
    if (!out || actor > 1u || !wardrobe.enabled[actor] || wardrobe.sequence == UINT32_MAX) return false;
    const lw_wardrobe_context_t ctx = current(yard);
    const unsigned choices = eligible(ctx, available);
    wardrobe_slot_t *slot = &wardrobe.slot[actor][yard];
    if (choices == LW_OUTFIT_BIT(LW_OUTFIT_BASE) ||
        choice_valid(slot, ctx, choices, now_ms) ||
        (slot->pending && context_equal(slot->context, ctx) && slot->choices == choices &&
         now_ms - slot->requested_ms < REQUEST_TIMEOUT_MS)) return false;
    *slot = (wardrobe_slot_t){.context=ctx, .id=++wardrobe.sequence,
        .requested_ms=now_ms, .choices=choices, .pending=true};
    *out = (lw_wardrobe_query_t){.id=slot->id, .choices=choices, .actor=(uint8_t)actor,
        .suggested=lw_wardrobe_local(ctx, available), .context=ctx};
    return true;
}

bool lw_v52_wardrobe_ai_accept(unsigned actor, bool yard, unsigned available, uint32_t now_ms,
                               uint32_t id, lw_outfit_t outfit)
{
    if (actor > 1u || !wardrobe.enabled[actor]) return false;
    wardrobe_slot_t *slot = &wardrobe.slot[actor][yard];
    if (!slot->pending || slot->id != id) return false;
    slot->pending = false; /* Matched replies are single-use, including invalid ones. */
    const lw_wardrobe_context_t ctx = current(yard);
    if (!context_equal(slot->context, ctx) || now_ms - slot->requested_ms >= REQUEST_TIMEOUT_MS ||
        (unsigned)outfit >= LW_OUTFIT_COUNT ||
        !(slot->choices & eligible(ctx, available) & LW_OUTFIT_BIT(outfit))) return false;
    slot->chosen = true;
    slot->chosen_ms = now_ms;
    slot->outfit = outfit;
    return true;
}
