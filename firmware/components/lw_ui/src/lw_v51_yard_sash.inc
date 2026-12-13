/* The living room casement, seen from the courtyard. SPDX-License-Identifier: MIT
 *
 * The inside viewer sees the right sash. From outside the hinge is on the
 * left; the room-side free stile recedes in depth. The fixed centre mullion,
 * lamp shade, flower box and overhanging leaves belong to the yard painting.
 * Use this painting's own wood, framing and reflections, not an indoor crop.
 */
#include "lw_v51_room.h"

enum { SASH_X = 39, SASH_W = 106, SASH_H = 195 };
static struct {
    lv_obj_t *image;
    lv_image_dsc_t source;
    uint8_t *pixels;
    bool attempted;
} yard_sash;

static void sash_release(void)
{
    if (yard_sash.image) {
        lv_image_set_src(yard_sash.image, NULL);
        lv_image_cache_drop(&yard_sash.source);
    }
    free(yard_sash.pixels);
    memset(&yard_sash, 0, sizeof(yard_sash));
}

static bool sash_known(const lv_image_dsc_t *art, bool night)
{
    if (!art || !art->data || art->header.cf != LV_COLOR_FORMAT_RGB565 ||
        art->header.w != WIDTH || art->header.h != HEIGHT ||
        art->header.stride != 2 * WIDTH || art->data_size < 2u * WIDTH * HEIGHT) return false;
    /* Native empty bench and its registered winter variant share this
     * aperture exactly. A different painting keeps its original window. */
    uint32_t key = 2166136261u;
    for (int y = 0; y < 197; ++y) {
        const uint8_t *row = art->data + 2 * (y * WIDTH + 27);
        for (int i = 0; i < 244; ++i) key = (key ^ row[i]) * 16777619u;
    }
    return key == (night ? 0x36675caeu : 0x90643b25u);
}

static uint16_t sash_mix(uint16_t a, uint16_t b, unsigned t)
{
    const unsigned inv = 32u - t;
    return (uint16_t)(((((a >> 11) * inv + (b >> 11) * t + 16) >> 5) << 11) |
                  (((((a >> 5) & 63) * inv + ((b >> 5) & 63) * t + 16) >> 5) << 5) |
                  ((((a & 31) * inv + (b & 31) * t + 16) >> 5)));
}

static unsigned sash_clearance(int x, int y)
{
    /* The out-of-focus twig crosses the frame on a diagonal. Keep its
     * core intact, and feather the glass beneath the defocused edges. */
    if (y < 15) return x < 72 ? 0 : 32;
    if (y < 23) return x < 96 ? 0 : 32;
    if (y < 36) return x < 106 ? 0 : 32;
    if (y < 80) {
        if (x < 99) return y < 68 ? 0 : 32;
        int clear = abs(y - 50 - (x - 100) / 3) - (12 - abs(x - 111) / 4);
        if (clear < x - 134) clear = x - 134;
        return clear <= 0 ? 0 : clear >= 8 ? 32 : (unsigned)clear * 4u;
    }
    /* Preserve the original three flower clusters, including their tips. */
    if (x < 48) return y < 194 ? 32 : 0;
    if (x >= 94 && x <= 125) return y < 184 ? 32 : 0;
    return y < 190 ? 32 : 0;
}

static uint16_t sash_under_rails(const uint16_t *src, int x, int y)
{
    int y0 = y < 70 ? 26 : 104;
    const int y1 = y0 + 12;
    if (y <= y0 || y >= y1) return src[y * WIDTH + x];
    return sash_mix(src[y0 * WIDTH + x], src[y1 * WIDTH + x],
                    (unsigned)(y - y0) * 32u / 12u);
}

static void sash_paint(const uint16_t *src, bool night)
{
    uint16_t *out = (uint16_t *)yard_sash.pixels;
    const uint16_t shade = night ? 0x18e6 : 0x61e5;
    const uint16_t light = night ? 0xf409 : 0xff36;
    for (int y = 0; y < SASH_H; ++y) {
        const int edge = 106 + y * 10 / 190;
        for (int x = SASH_X; x < SASH_X + SASH_W; ++x) {
            uint16_t c = src[y * WIDTH + x];
            const unsigned clear = sash_clearance(x, y);
            if (clear) {
                c = sash_under_rails(src, x, y);
                const int u = x - SASH_X, span = edge - SASH_X;
                const int sill = 191 - 12 * u / span;
                const int top = -11 + 23 * u / span;
                if (x > edge) {
                    /* The open sliver no longer reflects the blue sky. A
                     * warm value from the room wall behind the lamp replaces
                     * only the reflected layer; retain the sofa at the foot. */
                    const int coat = y < 94 ? 19 : y < 132 ? (132 - y) / 2 : 0;
                    uint16_t wall = sash_mix(src[141 * WIDTH + 116], src[142 * WIDTH + 141],
                                             (unsigned)(x - 103) * 32u / 42u);
                    if (y < 120) wall = sash_mix(wall, shade, (unsigned)(120 - y) / 5);
                    c = sash_mix(c, wall, (unsigned)coat);
                    if (x >= 142) c = sash_mix(c, shade, (unsigned)(x - 141) * 2);
                    if (x == edge + 1 && y >= top && y <= sill) c = sash_mix(c, shade, 10);
                } else if (y >= top && y <= sill) {
                    const int along = edge - x;
                    const int rail1 = 31 + 13 * u / span, rail2 = 110 + 6 * u / span;
                    const int rail = y < 70 ? rail1 : rail2;
                    const int dy = y - rail;
                    /* The glass catches a thin stepped sky glint, never a
                     * new painted reflection across the lamp or curtain tie. */
                    if (y > 69 && y < 104 && x > 66 && x < edge - 6) {
                        const int d = 2 * x + y;
                        c = sash_mix(c, night ? 0x6bda : 0xc73f, (d > 257 && d < 266) ? 5 : 2);
                    }
                    if (dy >= -3 && dy <= 2) {
                        const int source_y = (y < 70 ? 31 : 110) + dy;
                        c = src[source_y * WIDTH + x];
                        if (dy == -3) c = sash_mix(c, light, night ? 3 : 5);
                        if (dy == 2) c = sash_mix(c, shade, 9);
                    }
                    if (y <= top + 3 || y >= sill - 3) {
                        c = src[109 * WIDTH + x];
                        if (y == top || y == sill) c = sash_mix(c, shade, 15);
                        if (y == top + 1 || y == sill - 3) c = sash_mix(c, light, night ? 2 : 6);
                    }
                    if (along < 6 || u < 3) {
                        const int column = along < 6 ? along : 5 - u;
                        c = src[y * WIDTH + ((column == 0 || column == 5) ? 145 : 147 + column % 2)];
                        if (column == 0 || column == 5) c = sash_mix(c, shade, 9);
                        else if (column == 4) c = sash_mix(c, light, night ? 3 : 8);
                    }
                    /* Small brass finger catch on the free stile. */
                    if (y >= 90 && y < 97 && along >= 2 && along <= 4) {
                        c = (y == 90 || y == 96 || along == 2) ? sash_mix(c, shade, 22) :
                            sash_mix(c, light, night ? 16 : 23);
                    }
                }
            }
            *out++ = clear == 32 ? c : sash_mix(src[y * WIDTH + x], c, clear);
        }
    }
}

static void sash_sync(bool enabled, bool night, bool changed)
{
    if (!enabled || !lw_v51_room_window_target()) {
        if (yard_sash.image) lv_obj_add_flag(yard_sash.image, LV_OBJ_FLAG_HIDDEN);
        yard_sash.attempted = false;
        return;
    }
    if (changed || !yard_sash.attempted) {
        const lv_image_dsc_t *art = lv_image_get_src(court.backdrop);
        yard_sash.attempted = true;
        if (yard_sash.image) lv_obj_add_flag(yard_sash.image, LV_OBJ_FLAG_HIDDEN);
        if (!sash_known(art, night)) return;
        if (!yard_sash.pixels) {
            yard_sash.pixels = lw_pixel_alloc(2u * SASH_W * SASH_H);
            if (!yard_sash.pixels) return;
            yard_sash.image = lv_image_create(court.backdrop);
            if (!yard_sash.image) {
                free(yard_sash.pixels);
                yard_sash.pixels = NULL;
                return;
            }
            lv_obj_remove_flag(yard_sash.image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_pos(yard_sash.image, SASH_X, 0);
            yard_sash.source = lw_pixel_rgb565_image(yard_sash.pixels, SASH_W, SASH_H, false);
        }
        lv_image_cache_drop(&yard_sash.source);
        sash_paint((const uint16_t *)art->data, night);
        lv_image_set_src(yard_sash.image, &yard_sash.source);
        lv_obj_remove_flag(yard_sash.image, LV_OBJ_FLAG_HIDDEN);
    }
    /* Match the actual bound layer; sky and rain still render above both. */
    if (yard_sash.image) {
        lv_opa_t opacity = lv_obj_get_style_image_recolor_opa(court.backdrop, 0);
        if (changed || opacity != lv_obj_get_style_image_recolor_opa(yard_sash.image, 0)) {
            lv_obj_set_style_image_recolor(yard_sash.image,
                lv_obj_get_style_image_recolor(court.backdrop, 0), 0);
            lv_obj_set_style_image_recolor_opa(yard_sash.image, opacity, 0);
        }
    }
}
