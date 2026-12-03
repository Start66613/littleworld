/* Short, object-local transitions for Our Little Home. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

typedef enum { LW_V51_MOTION_X, LW_V51_MOTION_Y } lw_v51_motion_axis_t;

/* Translate a small object from offset pixels to its styled position.
 * Zero offset or duration cancels motion on the given axis and resets it.
 * The transition is owned by the object and ends on deletion. */
void lw_v51_motion_enter(lv_obj_t *object, lw_v51_motion_axis_t axis,
                         int32_t offset, uint32_t duration_ms);

/* Ease the button's existing pressed background styles in both directions. */
void lw_v51_motion_press(lv_obj_t *button);

/* Grow a one-pixel rule (or any small box) to to_width. Use it on thin
 * decorations, never on a container: a container's width change relayouts and
 * repaints everything inside it. */
void lw_v51_motion_grow(lv_obj_t *object, int32_t to_width, uint32_t duration_ms);
