/* Local Meowa loops and bounded weather particles. SPDX-License-Identifier: MIT */
#pragma once
#include "lvgl.h"
#include "lw_environment.h"

/* The one live environment state the loops and particles read. */
lw_env_state_t *lw_v52_environment(void);
void lw_v52_effects_mount(lv_obj_t *parent, bool courtyard);
void lw_v52_effects_update(lw_env_art_t shown_weather, bool night, bool background_ready);
void lw_v52_effects_unmount(void);
unsigned lw_v52_effects_loop_count(void);
bool lw_v52_effects_mounted(void);
