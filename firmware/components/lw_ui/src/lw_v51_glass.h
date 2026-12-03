/* Localized RGB565A8 clock rendering. SPDX-License-Identifier: MIT */
#pragma once

#include "lw_v51_room.h"

enum { LW_V51_CLOCK_X = 257, LW_V51_CLOCK_Y = 21, LW_V51_CLOCK_W = 510, LW_V51_CLOCK_H = 133 };

bool lw_v51_glass_bind(lv_obj_t *container);
void lw_v51_glass_paint(const char time[6], const uint16_t *scene, bool dark,
                       lw_v51_glass_style_t style);
void lw_v51_glass_clear(void);
