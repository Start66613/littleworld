/* SPDX-License-Identifier: MIT */
#pragma once

/* Optional fixed-size eye patches: a 24-byte header, then each actor's
 * half/closed RGB565 + A8 frames, relative to the wardrobe origin. */
enum { WINTER_EYE_W = 60, WINTER_EYE_H = 28, WINTER_EYE_PIXELS = 1680,
       WINTER_EYE_RECORD = 8, WINTER_EYE_HEADER = 24,
       WINTER_EYE_FRAME_BYTES = 3 * WINTER_EYE_PIXELS,
       WINTER_EYE_FILE_BYTES = WINTER_EYE_HEADER + 4 * WINTER_EYE_FRAME_BYTES };

typedef struct {
    lv_obj_t *object[2];
    lv_image_dsc_t image[2][2];
    const uint8_t *pin;
    uint32_t asked;
    unsigned attempts, x[2], y[2], shown[2];
    unsigned body_frame;
    bool unavailable;
} room_winter_blink_t;

static unsigned winter_blink_phase(uint32_t t, unsigned role)
{
    static const uint16_t times[2][5] = {{620, 4070, 9740, 15580, 20120},
                                          {1850, 6820, 11830, 16990, 22380}};
    t %= 25000u;
    for (unsigned i = 0; i < 5; ++i) {
        const uint32_t age = t - times[role][i];
        if (age < 55u) return 1u;
        if (age < 125u) return 2u;
        if (age < 185u) return 1u;
    }
    return 0u;
}
