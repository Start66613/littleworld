/* Little World wardrobe decisions, independent of animation loading.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lw_environment.h"

typedef enum {
    LW_OUTFIT_BASE,
    LW_OUTFIT_KNITS,
    LW_OUTFIT_WINTER,
    LW_OUTFIT_LOUNGE,
    LW_OUTFIT_COUNT
} lw_outfit_t;

#define LW_OUTFIT_BIT(id) (1u << (unsigned)(id))

typedef enum { LW_WARDROBE_HOT, LW_WARDROBE_MILD, LW_WARDROBE_COOL, LW_WARDROBE_COLD }
    lw_wardrobe_thermal_t;

typedef struct {
    lw_wardrobe_thermal_t thermal;
    lw_env_sky_t sky;
    bool yard;
} lw_wardrobe_context_t;

/* No asset names, location, history, free text, or model credentials cross
 * this boundary. Each request belongs to one actor, scene, and weather. */
typedef struct {
    uint32_t id;
    unsigned choices;
    uint8_t actor;
    lw_outfit_t suggested;
    lw_wardrobe_context_t context;
} lw_wardrobe_query_t;

lw_wardrobe_context_t lw_wardrobe_context(const lw_env_state_t *env, bool yard,
                                           bool temperature_valid, float temperature_c);
lw_outfit_t lw_wardrobe_local(lw_wardrobe_context_t ctx, unsigned available);

/* Feed from the existing weather sync, not from the rendering loop. */
void lw_v52_wardrobe_observe_temperature(bool valid, float temperature_c);

/* Renderers supply only art validated/ready for this actor and scene;
 * the base outfit is the built-in fallback. Switch at a safe pose boundary. */
lw_outfit_t lw_v52_wardrobe_pick(unsigned actor, bool yard, unsigned available, uint32_t now_ms);
/* Recent validated art from the current renderer, not a static list of outfits. */
unsigned lw_v52_wardrobe_recent_available(unsigned actor, bool yard, uint32_t now_ms);

/* Optional adapter on the UI thread. Disabled by default; enabling one actor
 * never enables the other. Adapter owns schedule, endpoint and authentication.
 * Call begin on scene/weather/asset change or scheduled retry, not each frame.
 * Exactly one response per request; use the currently ready art mask on accept. */
void lw_v52_wardrobe_ai_enable(unsigned actor, bool enabled);
bool lw_v52_wardrobe_ai_begin(unsigned actor, bool yard, unsigned available, uint32_t now_ms,
                             lw_wardrobe_query_t *out);
bool lw_v52_wardrobe_ai_accept(unsigned actor, bool yard, unsigned available, uint32_t now_ms,
                               uint32_t id, lw_outfit_t outfit);
