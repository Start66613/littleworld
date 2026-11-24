/* Original Little World artwork. SPDX-License-Identifier: MIT */
#include "lw_almanac_art.h"

#include "lw_almanac_art_data.inc"

enum {
    ART_STRIDE = LW_ALMANAC_ART_WIDTH * sizeof(uint16_t),
    ART_SIZE = ART_STRIDE * LW_ALMANAC_ART_HEIGHT,
};

_Static_assert(sizeof(s_day_pixels) == ART_SIZE, "incorrect day landscape dimensions");
_Static_assert(sizeof(s_night_pixels) == ART_SIZE, "incorrect night landscape dimensions");

#define LANDSCAPE(pixels) { \
    .header = { \
        .magic = LV_IMAGE_HEADER_MAGIC, \
        .cf = LV_COLOR_FORMAT_RGB565, \
        .w = LW_ALMANAC_ART_WIDTH, \
        .h = LW_ALMANAC_ART_HEIGHT, \
        .stride = ART_STRIDE, \
    }, \
    .data_size = sizeof(pixels), \
    .data = (const uint8_t *)(pixels), \
}

static const lv_image_dsc_t s_day = LANDSCAPE(s_day_pixels);
static const lv_image_dsc_t s_night = LANDSCAPE(s_night_pixels);

const lv_image_dsc_t *lw_almanac_art_get(unsigned phase)
{
    return phase == LW_ALMANAC_ART_DUSK || phase == LW_ALMANAC_ART_NIGHT ? &s_night : &s_day;
}
