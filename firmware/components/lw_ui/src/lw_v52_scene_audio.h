/* Courtyard ambience. SPDX-License-Identifier: MIT */
#pragma once

#include "lw_environment.h"

/* Call only while the courtyard is visible. The clock is unsigned elapsed ms. */
void lw_v52_scene_audio_tick(const lw_env_state_t *env, bool night, uint32_t now_ms);
void lw_v52_scene_audio_stop(void);
void lw_v52_scene_audio_set_enabled(bool enabled);

/* Call on actual contact with a visible puddle, not every animation frame. */
void lw_v52_scene_audio_puddle(bool splash, uint32_t now_ms);
