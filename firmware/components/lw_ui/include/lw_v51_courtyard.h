/* Little World courtyard scene. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

/* Check fixed asset names at startup. open() reads pixel data on a worker.
 * The root directory string is copied, and children are owned by parent. */
bool lw_v51_courtyard_available(const char *root);
bool lw_v51_courtyard_open(lv_obj_t *parent, const char *root, bool night,
                          void (*return_room)(void));
void lw_v51_courtyard_close(void);

/* The background is displayable even while the optional motion pack loads. */
bool lw_v51_courtyard_backdrop_ready(void);
/* Optional asset loading is finished; a missing pack leaves a static yard. */
bool lw_v51_courtyard_ready(void);
bool lw_v51_courtyard_is_night(void);
/* True when the umbrella painting is up and every roaming sprite is
 * hidden: the pets are drawn into that backdrop, sheltering under the bench. */
bool lw_v51_courtyard_sheltered(void);

bool lw_v51_courtyard_dragon_visible(void);

/* Native diagnostics: visible sprite's ground anchor and whether this exact
 * rendered frame used an aligned normal map rather than the local fallback. */
bool lw_v51_courtyard_cat_position(int *x, int *y);
bool lw_v51_courtyard_cat_has_normal_map(void);
