/* Transient ownership checks for the two kitchen overlays. The LVGL task
 * owns both layers. Read current resources, not last tick's visible poses.
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>

bool lw_v6_meal_dishes_ready(void);
/* LVGL task only. Resolves a pending table/hand mount at most once and
 * returns false while either overlay is unavailable. */
bool lw_v6_meal_pair_sync(void);
