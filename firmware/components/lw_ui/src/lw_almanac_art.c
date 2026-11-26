/* Original Little World artwork. SPDX-License-Identifier: MIT */
#include "lw_almanac_art.h"

#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#include "lw_almanac_art_data.inc"

/* The landscapes ship run-length encoded: 792,000 B of raw RGB565 left the
 * application partition with 196,240 B free, and the Wi-Fi stack needs about
 * 280,000 B. Packed, the same pixels cost ~112,000 B of flash.
 *
 * The generator paints at 300x165 and the old asset expanded that to 600x330 by
 * duplicating each pixel horizontally and each scanline vertically. The decoder
 * still does that expansion, so the bytes handed to LVGL are identical to the
 * arrays this file used to declare - that is why the release screenshots stay
 * pixel-for-pixel the same.
 *
 * Decoding happens once per phase, on first use, into PSRAM: internal RAM on
 * this board has no room for a 396 KiB image (see BOOT_OPTIMIZATION.md), and
 * PSRAM is not the scarce resource. Until then the page draws the procedural
 * fallback, so an allocation failure is a slower first frame, not a crash. */

enum {
    SRC_WIDTH = LW_ALMANAC_ART_WIDTH / 2,
    SRC_HEIGHT = LW_ALMANAC_ART_HEIGHT / 2,
    ART_STRIDE = LW_ALMANAC_ART_WIDTH * sizeof(uint16_t),
    ART_SIZE = ART_STRIDE * LW_ALMANAC_ART_HEIGHT,
};

static lv_image_dsc_t s_day;
static lv_image_dsc_t s_night;
static uint16_t *s_day_pixels;
static uint16_t *s_night_pixels;

static uint16_t *art_buffer(void)
{
#ifdef ESP_PLATFORM
    return heap_caps_malloc(ART_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return malloc(ART_SIZE);
#endif
}

/* Decode one phase into a 600x330 RGB565 buffer, doubling both axes. */
static bool art_decode(const uint8_t *packed, size_t packed_len, uint16_t *out)
{
    uint16_t row[SRC_WIDTH];
    size_t at = 0;
    for (int sy = 0; sy < SRC_HEIGHT; sy++) {
        int x = 0;
        while (x < SRC_WIDTH) {
            if (at >= packed_len) return false;
            const uint8_t op = packed[at++];
            if (op == 0) {
                if (at + 2 > packed_len) return false;
                row[x++] = (uint16_t)(packed[at] | (packed[at + 1] << 8));
                at += 2;
            } else {
                if (at + 4 > packed_len) return false;
                const uint16_t color = (uint16_t)(packed[at] | (packed[at + 1] << 8));
                unsigned count = (unsigned)(packed[at + 2] | (packed[at + 3] << 8));
                at += 4;
                if (count > (unsigned)(SRC_WIDTH - x)) return false;
                for (unsigned i = 0; i < count; i++) row[x++] = color;
            }
        }
        uint16_t *first = out + (size_t)(sy * 2) * (ART_STRIDE / 2);
        uint16_t *second = first + ART_STRIDE / 2;
        for (int dx = 0; dx < SRC_WIDTH; dx++) {
            first[dx * 2] = row[dx];
            first[dx * 2 + 1] = row[dx];
            second[dx * 2] = row[dx];
            second[dx * 2 + 1] = row[dx];
        }
    }
    return at == packed_len;
}

static void art_describe(lv_image_dsc_t *dsc, const uint16_t *pixels)
{
    lv_image_dsc_t built = {
        .header = {
            .magic = LV_IMAGE_HEADER_MAGIC,
            .cf = LV_COLOR_FORMAT_RGB565,
            .w = LW_ALMANAC_ART_WIDTH,
            .h = LW_ALMANAC_ART_HEIGHT,
            .stride = ART_STRIDE,
        },
        .data_size = ART_SIZE,
        .data = (const uint8_t *)pixels,
    };
    *dsc = built;
}

const lv_image_dsc_t *lw_almanac_art_get(unsigned phase)
{
    const bool night = phase == LW_ALMANAC_ART_DUSK || phase == LW_ALMANAC_ART_NIGHT;

    if (night && s_night.data == NULL) {
        s_night_pixels = art_buffer();
        if (s_night_pixels == NULL) return NULL;
        if (!art_decode(s_night_rle, LW_ALMANAC_NIGHT_RLE_LEN, s_night_pixels)) {
            return NULL;
        }
        art_describe(&s_night, s_night_pixels);
    }
    if (!night && s_day.data == NULL) {
        s_day_pixels = art_buffer();
        if (s_day_pixels == NULL) return NULL;
        if (!art_decode(s_day_rle, LW_ALMANAC_DAY_RLE_LEN, s_day_pixels)) {
            return NULL;
        }
        art_describe(&s_day, s_day_pixels);
    }
    return night ? &s_night : &s_day;
}
