/* Little World courtyard scene. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

/* Check fixed asset names at startup. open() reads pixel data on an ESP worker.
 * The root directory string is copied, and children are owned by parent. */
bool lw_v51_courtyard_available(const char *root);
bool lw_v51_courtyard_open(lv_obj_t *parent, const char *root, bool night,
                          void (*return_room)(void));
void lw_v51_courtyard_close(void);

bool lw_v51_courtyard_ready(void);
bool lw_v51_courtyard_is_night(void);
bool lw_v51_courtyard_dragon_visible(void);
