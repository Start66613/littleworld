#pragma once

#include "lvgl.h"

typedef struct lw_v6_reader_font_data lw_v6_reader_font_data_t;

/* No LVGL or heap access in the glyph callbacks after loading. */
lw_v6_reader_font_data_t *lw_v6_reader_font_load(const char *resource_root);
void lw_v6_reader_font_free(lw_v6_reader_font_data_t *font);
const lv_font_t *lw_v6_reader_font_view(lw_v6_reader_font_data_t *font);
