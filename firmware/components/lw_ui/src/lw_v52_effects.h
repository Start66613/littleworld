/* Local Meowa loops and bounded weather particles. SPDX-License-Identifier: MIT */
#pragma once
#include "lvgl.h"
#include "lw_environment.h"

/* Live weather intent, owned by the shared environment model. */
lw_env_state_t *lw_v52_environment(void);
void lw_v52_effects_mount(lv_obj_t *parent, bool courtyard);
/* Borrow the currently painted courtyard backdrop (owner refreshes before
 * releasing the previous plate). Used only until unmount. */
void lw_v52_effects_courtyard_plate(const lv_image_dsc_t *plate, lw_env_art_t art,
                                   lv_color_t tint, lv_opa_t opacity);
void lw_v52_effects_courtyard_wet_layout(bool umbrella, bool water_aligned);
unsigned lw_v52_effects_plant_steps(void);
unsigned lw_v52_effects_plant_fallbacks(void);
void lw_v52_effects_snow_plate(bool present);
void lw_v52_effects_room_window(bool open);
void lw_v52_effects_room_wet_plate(const lv_image_dsc_t *plate, bool ready);
unsigned lw_v52_effects_glass_steps(void);
typedef struct { unsigned beads, right, trails, merges, glides; } lw_v52_glass_sample_t;
lw_v52_glass_sample_t lw_v52_effects_glass_sample(void);
/* Build an effect/audio snapshot from the published plate. While art loads
 * (or is absent), keep ambient wind but never announce an unpainted storm.
 * Shelter approach is deliberately separate from this visible state. */
lw_env_state_t lw_v52_effects_present_weather(const lw_env_state_t *intent, lw_env_art_t art, bool night);
/* With stream_frames disabled, keep the current images and effects clock,
 * but do not let decorative card reads displace an enqueued room backdrop. */
void lw_v52_effects_update(const lw_env_state_t *presented, bool background_ready, bool stream_frames);
void lw_v52_effects_rebase(uint32_t suspended_ms);

/* Native display diagnostics: report the state of actual effect objects. */
typedef struct {
    lw_env_art_t art;
    bool active, night, flash;
    unsigned drops, gust_strength, gust_count, wind_streaks, rain_ticks, umbrella_drips, ripples, snow, breaths;
    uint32_t updated;
} lw_v52_effects_sample_t;
lw_v52_effects_sample_t lw_v52_effects_sample(void);
void lw_v52_effects_unmount(void);
unsigned lw_v52_effects_loop_count(void);
bool lw_v52_effects_mounted(void);
