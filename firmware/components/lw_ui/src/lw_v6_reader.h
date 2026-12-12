#pragma once

#include "lvgl.h"
#include "lw_v6_library.h"

/* Open the fullscreen LVGL shelf on parent. Library must outlive the overlay. */
bool lw_v6_reader_open(lv_obj_t *parent, const lw_v6_library_t *library);
void lw_v6_reader_close(void);
bool lw_v6_reader_active(void);

/* The reader falls back to the existing compiled UI font while the atlas loads.
 * Overlay and preview children retain a reference for their lifetime. */
const lv_font_t *lw_v6_reader_font(void);
lv_obj_t *lw_v6_reader_preview(lv_obj_t *parent, const lw_v6_library_t *library,
                               const lw_v6_library_entry_t *entry,
                               const lw_v6_library_page_t *page);

/* Optionally pin the same bounded glyph atlas for other native V6 views. */
bool lw_v6_reader_hold(lv_obj_t *owner, const lw_v6_library_t *library);
