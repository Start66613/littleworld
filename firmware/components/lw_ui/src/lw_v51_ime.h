/* A real Chinese input sheet: LVGL's pinyin IME over the 26-key keyboard,
 * fed by a dictionary generated from mozillazg/pinyin-data. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

typedef void (*lw_v51_ime_done_cb_t)(void *context, const char *text);

/* Open a full-screen writing sheet over parent. `initial` may be NULL.
 * The sheet deletes itself; the callback runs on accept only. Its text is
 * valid for the duration of the callback. */
void lw_v51_ime_open(lv_obj_t *parent, const char *initial, const char *hint,
                     lw_v51_ime_done_cb_t done, void *context);

/* True while the sheet is up. */
bool lw_v51_ime_active(void);

/* The keyboard the sheet created; NULL when the sheet is closed. */
lv_obj_t *lw_v51_ime_keyboard(void);

/* The text area the sheet writes into; NULL when closed. */
lv_obj_t *lw_v51_ime_field(void);

/* True when the typing font came from the card rather than the built-in subset. */
bool lw_v51_ime_uses_card_font(void);

/* Select a font for a displayed reminder title. */
const lv_font_t *lw_v51_ime_display_font(const char *text);

void lw_v51_ime_close(void);

/* Release card font data after its widgets have been deleted. */
void lw_v51_ime_reset(void);
