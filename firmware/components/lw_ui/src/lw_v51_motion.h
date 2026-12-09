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

/* Spring a compact UI surface into place, without scaling its pixels. */
void lw_v51_motion_sheet_open(lv_obj_t *panel, lv_point_t from);
void lw_v51_motion_sheet_close(lv_obj_t *overlay, lv_obj_t *panel, lv_point_t toward);

/* Pick a short integer-pixel travel towards the item that opened a sheet. */
lv_point_t lw_v51_motion_origin(lv_obj_t *panel, lv_obj_t *trigger, lv_point_t fallback);

/* Toggle a non-interactive strip such as the room dock. Reopening a
 * closing strip continues from its current position. */
void lw_v51_motion_strip(lv_obj_t *strip, bool open, int32_t offset);

/* Set the strip to the current finger position, taking over any settle. */
void lw_v51_motion_strip_track(lv_obj_t *strip, int32_t offset);
