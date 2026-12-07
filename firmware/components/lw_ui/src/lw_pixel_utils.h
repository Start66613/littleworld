/* Shared pixel storage and descriptors for the V5/V5.1 UI.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "lvgl.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

/* Keep large pixel allocations in PSRAM on the board. The returned buffer
 * remains owned by the caller and is released with free(), as before. */
static inline void *lw_pixel_alloc(size_t bytes)
{
#ifdef ESP_PLATFORM
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return malloc(bytes);
#endif
}

/* The caller validates dimensions and owns the pixel buffer. RGB565A8
 * contains the tightly packed RGB565 plane followed by the alpha plane.
 * Creating a descriptor does not allocate, copy, or take ownership. */
static inline lv_image_dsc_t lw_pixel_rgb565_image(const uint8_t *data,
                                                   unsigned w, unsigned h,
                                                   bool alpha)
{
    return (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC,
                   .cf = alpha ? LV_COLOR_FORMAT_RGB565A8 : LV_COLOR_FORMAT_RGB565,
                   .w = w, .h = h, .stride = w * 2},
        .data_size = w * h * (alpha ? 3u : 2u), .data = data,
    };
}
