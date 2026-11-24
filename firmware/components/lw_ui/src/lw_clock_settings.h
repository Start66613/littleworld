/* SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

bool lw_clock_settings_available(void);
bool lw_clock_settings_active(void);
void lw_clock_settings_open(lv_obj_t *parent);
