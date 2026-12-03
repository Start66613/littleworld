/* Single decoded photo shared by the frame, album and viewer. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

void lw_v5_photos_reset(const char *root);
void lw_v5_photos_release(void);
unsigned lw_v5_photos_count(void);
unsigned lw_v5_photos_index(void);
const char *lw_v5_photos_title(unsigned index);
const lv_image_dsc_t *lw_v5_photos_image(void);
bool lw_v5_photos_select(unsigned index);
bool lw_v5_photos_step(int direction);
bool lw_v5_photos_load(void);
/* Decode a path under the configured media root into a zero-initialized,
 * caller-owned descriptor. Delete its LVGL image before discarding it. */
bool lw_v5_photo_decode(const char *relative, lv_image_dsc_t *output);
void lw_v5_photo_dispose(lv_image_dsc_t *image);

/* Wall slideshow only. The device reads the large photo off the LVGL thread.
 * take() publishes a ready result through the shared photo descriptor. */
void lw_v5_photos_wall_request(bool advance);
bool lw_v5_photos_wall_take(void);
void lw_v5_photos_wall_cancel(void);
