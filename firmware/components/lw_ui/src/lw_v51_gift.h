/* First-opening gift and scrapbook. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

/* Start after the normal home is built and the shared content root is ready.
 * Returns true when the gift is being presented or its letter is open. */
bool lw_v51_gift_start(lv_obj_t *root, const char *resource_root,
                       void (*open_letter)(void), void (*enter_home)(void));
/* Register the optional gift music control before start. */
void lw_v51_gift_audio(void (*toggle)(void), bool (*playing)(void));
void lw_v51_gift_audio_refresh(void);
void lw_v51_gift_stop(void);
bool lw_v51_gift_active(void);
bool lw_v51_memoir_active(void);
bool lw_v51_gift_return_from_letter(void);
void lw_v51_memoir_open(void);
