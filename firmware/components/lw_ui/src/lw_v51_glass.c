/* Local glass-clock compositing, one bounded layer. SPDX-License-Identifier: MIT */
#include "lw_v51_glass.h"

#include <stdlib.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#include "src/misc/cache/instance/lv_image_cache.h"
#include "lw_v51_glass_masks.inc"

enum { SCENE_W = 1024, SCENE_H = 600, GLYPH_W = 110, COLON_W = 58, PAD = 6,
       PIXELS = LW_V51_CLOCK_W * LW_V51_CLOCK_H };

typedef struct { unsigned r, g, b; } rgb_t;
static uint8_t *pixels;
static lv_obj_t *image;
static lv_image_dsc_t glass;

static unsigned bound(int n, unsigned max)
{
    if (n < 0) return 0;
    return (unsigned)n > max ? max : (unsigned)n;
}

static rgb_t rgb565(uint16_t value)
{
    return (rgb_t){(value >> 11) * 255u / 31, ((value >> 5) & 63) * 255u / 63, (value & 31) * 255u / 31};
}

static uint16_t pack(rgb_t value)
{
    return (uint16_t)((value.r * 31u / 255) << 11 | (value.g * 63u / 255) << 5 | value.b * 31u / 255);
}

static rgb_t mix(rgb_t base, rgb_t overlay, unsigned opacity)
{
    const unsigned rest = 255 - opacity;
    return (rgb_t){(base.r * rest + overlay.r * opacity + 127) / 255,
                   (base.g * rest + overlay.g * opacity + 127) / 255,
                   (base.b * rest + overlay.b * opacity + 127) / 255};
}

static rgb_t sample(const uint16_t *scene, int x, int y, bool dark)
{
    if (scene == NULL) return dark ? (rgb_t){72, 47, 61} : (rgb_t){150, 102, 84};
    return rgb565(scene[bound(y + LW_V51_CLOCK_Y, SCENE_H - 1) * SCENE_W +
                        bound(x + LW_V51_CLOCK_X, SCENE_W - 1)]);
}

static unsigned coverage(const char time[6], int x, int y)
{
    x -= PAD;
    if (x < 0 || x >= (GLYPH_W * 4 + COLON_W) || y < 0 || y >= MASK_H) return 0;
    unsigned digit, column;
    if (x < 2 * GLYPH_W) {
        digit = (unsigned)x / GLYPH_W;
        column = (unsigned)x % GLYPH_W;
    } else if (x < 2 * GLYPH_W + COLON_W) {
        digit = 2;
        column = (unsigned)x - 2 * GLYPH_W + (MASK_W - COLON_W) / 2;
    } else {
        x -= 2 * GLYPH_W + COLON_W;
        digit = 3 + (unsigned)x / GLYPH_W;
        column = (unsigned)x % GLYPH_W;
    }
    const char character = time[digit];
    unsigned glyph = character >= '0' && character <= '9' ? (unsigned)(character - '0') :
                     character == ':' ? 10u : 11u;
    const unsigned offset = (unsigned)y * MASK_W + column;
    uint8_t packed = masks[glyph][offset / 2];
    return (offset & 1u ? packed & 15u : packed >> 4) * 17u;
}

static unsigned rim(unsigned center, unsigned shifted)
{
    return center > shifted ? center - shifted : 0;
}

static rgb_t frosting(const uint16_t *scene, int x, int y, bool dark)
{
    rgb_t p = mix(sample(scene, x - 3, y, dark), sample(scene, x + 3, y, dark), 128);
    rgb_t q = mix(sample(scene, x, y - 3, dark), sample(scene, x, y + 3, dark), 128);
    return mix(p, q, 128);
}

void lw_v51_glass_paint(const char time[6], const uint16_t *scene, bool dark, lw_v51_glass_style_t style)
{
    if (image == NULL || pixels == NULL) return;
    uint16_t *colors = (uint16_t *)pixels;
    uint8_t *opacity = pixels + PIXELS * 2u;
    const rgb_t porcelain = dark ? (rgb_t){248, 218, 195} : (rgb_t){255, 250, 237};
    const rgb_t shadow = dark ? (rgb_t){53, 26, 49} : (rgb_t){83, 45, 37};
    const rgb_t dark_rim = dark ? (rgb_t){143, 90, 92} : (rgb_t){138, 88, 74};
    const rgb_t sheen = {255, 255, 251};

    for (int y = 0; y < LW_V51_CLOCK_H; ++y) {
        for (int x = 0; x < LW_V51_CLOCK_W; ++x) {
            const unsigned at = (unsigned)y * LW_V51_CLOCK_W + (unsigned)x;
            const unsigned ink = coverage(time, x, y);
            if (ink == 0) {
                unsigned drop = coverage(time, x - 2, y - 3);
                drop += coverage(time, x - 4, y - 4);
                opacity[at] = (uint8_t)(drop * (dark ? 40u : 60u) / 510u);
                colors[at] = pack(shadow);
                continue;
            }

            const unsigned upper = rim(ink, coverage(time, x - 2, y - 2));
            const unsigned lower = rim(ink, coverage(time, x + 2, y + 2));
            rgb_t color = porcelain;
            unsigned alpha = dark ? 208u : 183u;
            if (style == LW_V51_GLASS_FROSTED) {
                color = mix(frosting(scene, x, y, dark), porcelain, dark ? 159u : 199u);
                alpha = 229;
            } else if (style == LW_V51_GLASS_REFRACTED) {
                const int bend = ((int)upper - (int)lower) / 66;
                color = sample(scene, x - bend, y - 2 - bend, dark);
                const unsigned tint = (dark ? 143u : 117u) + 48u * (LW_V51_CLOCK_H - y) / LW_V51_CLOCK_H;
                color = mix(color, porcelain, tint);
                alpha = 216;
            } else {
                alpha -= (unsigned)y / 5;
            }
            if (style != LW_V51_GLASS_SOFT) {
                color = mix(color, dark_rim, lower * 186 / 255);
                color = mix(color, sheen, upper * 246 / 255);
                alpha += (upper + lower) * (255u - alpha) / 510u;
            }
            colors[at] = pack(color);
            opacity[at] = (uint8_t)(ink * alpha / 255u);
        }
    }
    lv_obj_invalidate(image);
}

static void glass_deleted(lv_event_t *event)
{
    lv_image_set_src(lv_event_get_target_obj(event), NULL);
    lv_image_cache_drop(&glass);
    free(pixels);
    pixels = NULL;
    image = NULL;
}

bool lw_v51_glass_bind(lv_obj_t *container)
{
    if (image != NULL || container == NULL) return false;
#ifdef ESP_PLATFORM
    pixels = heap_caps_calloc(PIXELS, 3, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    pixels = calloc(PIXELS, 3);
#endif
    if (pixels == NULL) return false;
    glass = (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565A8,
                   .w = LW_V51_CLOCK_W, .h = LW_V51_CLOCK_H, .stride = LW_V51_CLOCK_W * 2},
        .data_size = PIXELS * 3, .data = pixels,
    };
    image = lv_image_create(container);
    lv_obj_set_pos(image, LW_V51_CLOCK_X, LW_V51_CLOCK_Y);
    lv_obj_remove_flag(image, LV_OBJ_FLAG_CLICKABLE);
    lv_image_set_src(image, &glass);
    lv_obj_add_event_cb(image, glass_deleted, LV_EVENT_DELETE, NULL);
    return true;
}

void lw_v51_glass_clear(void)
{
    if (image != NULL) lv_obj_delete(image);
}
