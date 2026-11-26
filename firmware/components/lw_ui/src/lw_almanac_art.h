#ifndef LW_ALMANAC_ART_H
#define LW_ALMANAC_ART_H

#include "lvgl.h"

enum {
    LW_ALMANAC_ART_DAY,
    LW_ALMANAC_ART_DUSK,
    LW_ALMANAC_ART_NIGHT,
};

enum {
    LW_ALMANAC_ART_WIDTH = 600,
    LW_ALMANAC_ART_HEIGHT = 330,
};

/* Dusk and night use the same illuminated overlook. */
const lv_image_dsc_t *lw_almanac_art_get(unsigned phase);

#endif
