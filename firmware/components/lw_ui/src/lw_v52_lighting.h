/* Little World sprite lighting; portable C, no LVGL or allocations. SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    int16_t x, y;               /* screen coordinates of the projected light */
    uint16_t depth, radius;    /* screen pixels, depth toward the viewer */
    uint16_t intensity;        /* 256 = 1.0, maximum supported value 1024 */
    uint8_t r, g, b;
} lw_light_point_t;

typedef struct {
    uint16_t ambient_r, ambient_g, ambient_b; /* Q8, 256 = unmodified diffuse */
    lw_light_point_t lamp[3];
    unsigned lamp_count;
} lw_light_scene_t;

/* Independent buffers of w*h*3 bytes: little-endian RGB565 plane then A8.
 * Optional w*h*3 RGB888 normal plane in unmirrored source order, X right,
 * Y up, Z toward viewer. Missing/degenerate normals use local sprite relief.
 * Illumination changes color only, never the alpha silhouette or anchor. */
bool lw_lighting_rgb565a8(uint8_t *dst, const uint8_t *src, const uint8_t *normals,
                          unsigned w, unsigned h, int x, int y, bool mirror,
                          const lw_light_scene_t *scene);

/* Optional TF sidecar format: LWNM0001, LE u16 width,height,frames,0, followed
 * by the exact RGB888 planes in animation frame order. Result borrows bytes. */
size_t lw_lighting_normal_pack_size(unsigned w, unsigned h, unsigned frames);
const uint8_t *lw_lighting_normal_pack(const void *bytes, size_t len, unsigned w,
                                        unsigned h, unsigned frames);
