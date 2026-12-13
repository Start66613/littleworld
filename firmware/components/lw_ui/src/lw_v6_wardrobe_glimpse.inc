/* The near edge of the bedroom armoire, during an actual inspection.
 * SPDX-License-Identifier: MIT
 *
 * This reads an in-progress action. It models neither a change of clothes
 * nor a second furniture state. A clipped sliver of the original door slides
 * in front of the two folded hems. The room clock is the only animation timer.
 */
#include "lw_v6_runtime.h"
#include "lw_v6_rooms_geometry.h"

enum {
    WARD_X = 693, WARD_Y = 128, WARD_W = 23, WARD_H = 256,
    WARD_BYTES = WARD_W * WARD_H * 2, WARD_GAP = 6
};

static struct {
    lv_obj_t *image;
    lv_image_dsc_t source;
    uint8_t *pixels;
    unsigned gap, profile, weather, mix;
    unsigned checked[2];
    bool blocked;
} wardrobe;

static unsigned wardrobe_progress(void)
{
    const lw_life_t *w = lw_v6_world();
    if (!w || w->caps.camera != LW_V6_SPACE_BEDROOM) return 0;
    unsigned open = 0;
    for (unsigned a = 0; a < 2; ++a) {
        const lw_life_plan_t *p = &w->plan[a];
        const lw_life_person_t *who = &w->state.people[a];
        lw_v6_room_point_t point;
        if (who->room != LW_V6_SPACE_BEDROOM || p->phase != LW_PHASE_ACT ||
            p->intent.action != LW_V6_ADVICE_CHECK_WARDROBE || p->canceled || p->suspended ||
            p->phase_ms >= p->duration_ms ||
            !lw_v6_rooms_target(LW_V6_SPACE_BEDROOM, LW_V6_ROOM_WARDROBE, a, &point) ||
            who->x != point.x || who->y != point.y) continue;
        uint32_t left = p->duration_ms - p->phase_ms;
        uint32_t edge = left < p->phase_ms ? left : p->phase_ms;
        unsigned extent = (unsigned)(edge / 120u);
        if (extent > open) open = extent;
    }
    return open > WARD_GAP ? WARD_GAP : open;
}

/* The crop is local, after the plate's original light pass, before LVGL's
 * weather wash. Unknown artwork is safer left entirely unmodified. */
static bool wardrobe_edge_matches(const uint8_t *base, unsigned profile)
{
    static const uint32_t edge[] = {
        0x7599d200u, 0x5e5a7b70u, 0x4e6140b5u,
        0xf523db79u, 0x93860328u, 0x4c7e6cc3u
    };
    if (!base || profile >= sizeof(edge) / sizeof(edge[0])) return false;
    uint32_t hash = 2166136261u;
    for (unsigned y = 0; y < WARD_H; ++y) {
        size_t pos = ((WARD_Y + y) * LW_V6_ROOM_WIDTH + WARD_X) * 2u;
        for (unsigned b = 0; b < WARD_W * 2u; ++b)
            hash = (hash ^ base[pos + b]) * 16777619u;
    }
    return hash == edge[profile];
}

static uint16_t wardrobe_color(uint32_t color, unsigned gain)
{
    unsigned r = ((color >> 16) & 255u) * gain / 256u;
    unsigned g = ((color >> 8) & 255u) * gain / 256u;
    unsigned b = (color & 255u) * gain / 256u;
    return (uint16_t)(((r & 248u) << 8) | ((g & 252u) << 3) | (b >> 3));
}

static uint16_t wardrobe_mix(uint16_t a, uint16_t b, unsigned t)
{
    /* 16 steps, rounded. Five empty green bits between red and blue
     * leave ample headroom for the four fractional bits. */
    unsigned rb = (a & 0xf81fu) * (16u-t) + (b & 0xf81fu) * t + 0x4008u;
    unsigned g = (a & 0x07e0u) * (16u-t) + (b & 0x07e0u) * t + 0x0100u;
    return (uint16_t)(((rb >> 4) & 0xf81fu) | ((g >> 4) & 0x07e0u));
}

static unsigned wardrobe_profile(const lw_v6_room_pixels_t *p)
{
    return (unsigned)p->key.profile * 2u + (p->key.lamp_on ? 1u : 0u);
}

/* A borrowed plate pointer is valid only for this UI tick. Never hand it
 * to the decoder: the room may release it at the end of the lamp fade. */
static void wardrobe_paint(const uint8_t *base, unsigned gap, unsigned profile,
                           const lw_v6_room_pixels_t *incoming, unsigned mix)
{
    static const unsigned exposure[] = {210, 256, 179, 208, 122, 159};
    static const uint32_t colors[] = {
        0x49222a,0x59272a,0x703329,0x8c4631,0xba6c38,  /* carved shelf */
        0x555953,0x707c6a,0x95a185,0xbac6a3,          /* linen */
        0x703638,0x92474a,0xb16358,0xce8a6c,0xd9aa76 /* old rose */
    };
    static const char hems[][WARD_GAP + 1] = {
        "001111","001332","013444","012332","001110","000000",
        "000112","005678","056887","057776","056666","055657",
        "005555","000000","001999","09abcc","09bccb","09baba",
        "09aaba","0999ad","099999","000000","123444","023333",
        "012222","001111","000000"
    };
    uint16_t paint[sizeof(colors) / sizeof(colors[0])];
    for (unsigned c = 0; c < sizeof(colors) / sizeof(colors[0]); ++c) {
        paint[c] = wardrobe_color(colors[c], exposure[profile]);
        if (mix) {
            uint16_t to = wardrobe_color(colors[c], exposure[wardrobe_profile(incoming)]);
            paint[c] = wardrobe_mix(paint[c], to, mix);
        }
    }
    lv_image_cache_drop(&wardrobe.source);
    for (unsigned y = 0; y < WARD_H; ++y) {
        size_t off = 2u * ((WARD_Y + y) * LW_V6_ROOM_WIDTH + WARD_X);
        const uint8_t *row = base + off;
        const uint8_t *to = mix ? incoming->base + off : NULL;
        uint8_t *out = wardrobe.pixels + y * WARD_W * 2u;
        unsigned edge = y < WARD_H / 2 ? y : WARD_H - 1u - y;
        unsigned shift = edge < gap ? edge : gap;
        /* Let the near edge fall away below the brass handle. Move the
         * handle rigidly; squeeze only the plain bevel before the flowers. */
        if (y >= 151u && shift >= 4u) --shift;
        if (y >= 209u && shift >= 4u) --shift;
        for (unsigned x = 0; x < WARD_W; ++x) {
            if (x >= shift) {
                unsigned src = x - shift;
                if (src > 13u) {
                    unsigned span = WARD_W - 14u - shift;
                    src = 13u + ((src - 13u) * (WARD_W - 14u) + span / 2u) / span;
                }
                unsigned ix = 2u * src;
                uint16_t c = (uint16_t)(row[ix] | ((unsigned)row[ix+1u] << 8));
                if (mix) {
                    uint16_t target = (uint16_t)(to[ix] | ((unsigned)to[ix+1u] << 8));
                    c = wardrobe_mix(c, target, mix);
                }
                out[2u*x] = (uint8_t)c;
                out[2u*x + 1u] = (uint8_t)(c >> 8);
            } else {
                unsigned index = x == 0 ? 0 : x < 3 ? 1 : 2;
                if (y >= 31u && y - 31u < sizeof(hems) / sizeof(hems[0])) {
                    char c = hems[y - 31u][x];
                    index = c < 'a' ? (unsigned)(c - '0') : 10u + (unsigned)(c - 'a');
                } else if ((y >= 100u && y <= 103u) || (y >= 182u && y <= 185u)) {
                    index = (y == 100u || y == 182u) ? 3u : 1u;
                }
                out[2u*x] = (uint8_t)paint[index];
                out[2u*x + 1u] = (uint8_t)(paint[index] >> 8);
            }
        }
    }
}

/* Reserve the hidden node before any rear or front resident is attached.
 * Allocate the 11.5 KiB surface only while the sliver is actually visible. */
static void wardrobe_mount(lv_obj_t *parent)
{
    wardrobe.image = lv_image_create(parent);
    if (!wardrobe.image) return;
    lv_obj_add_flag(wardrobe.image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(wardrobe.image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(wardrobe.image, WARD_X, WARD_Y);
    lv_image_set_antialias(wardrobe.image, false);
}

static void wardrobe_close(void)
{
    if (wardrobe.pixels) {
        lv_obj_add_flag(wardrobe.image, LV_OBJ_FLAG_HIDDEN);
        lv_image_set_src(wardrobe.image, NULL);
        lv_image_cache_drop(&wardrobe.source);
        free(wardrobe.pixels);
        wardrobe.pixels = NULL;
    }
    wardrobe.gap = 0;
    wardrobe.checked[0] = wardrobe.checked[1] = 0;
    wardrobe.blocked = false;
}

static bool wardrobe_check_slot(unsigned slot)
{
    const lw_v6_room_pixels_t *p = &view.plate[slot].pixels;
    const unsigned key = wardrobe_profile(p);
    if (wardrobe.checked[slot] == key + 1u) return true;
    if (!wardrobe_edge_matches(p->base, key)) return false;
    wardrobe.checked[slot] = key + 1u;
    return true;
}

static void wardrobe_step(void)
{
    if (!wardrobe.image) return;
    const lw_v6_room_pixels_t *p = &view.plate[view.slot].pixels;
    unsigned gap = wardrobe_progress();
    if (!gap) {
        if (wardrobe.pixels || wardrobe.blocked) wardrobe_close();
        return;
    }
    if (wardrobe.blocked) return;
    unsigned other = view.slot ^ 1u;
    unsigned profile = wardrobe_profile(p);
    if (!view.fading) wardrobe.checked[other] = 0;
    if (!wardrobe_check_slot(view.slot) || (view.fading && !wardrobe_check_slot(other))) {
        wardrobe_close();
        wardrobe.blocked = true;
        return;
    }
    /* Keep a single surface through lamp and dawn transitions. Quantize
     * the original plate fade; do not start a second animation. */
    unsigned mix = 0;
    if (view.fading)
        mix = ((unsigned)lv_obj_get_style_image_opa(view.base[other], LV_PART_MAIN) + 8u) >> 4;
    if (!wardrobe.pixels) {
        wardrobe.blocked = true;
        wardrobe.pixels = lw_pixel_alloc(WARD_BYTES);
        if (!wardrobe.pixels) return;
        wardrobe.blocked = false;
        wardrobe.source = lw_pixel_rgb565_image(wardrobe.pixels, WARD_W, WARD_H, false);
    }
    if (wardrobe.gap == gap && wardrobe.profile == profile && wardrobe.mix == mix &&
        wardrobe.weather == (unsigned)view.lighting.weather) return;
    wardrobe_paint(p->base, gap, profile, &view.plate[other].pixels, mix);
    wardrobe.profile = profile;
    wardrobe.mix = mix;
    if (!wardrobe.gap || wardrobe.weather != (unsigned)view.lighting.weather) {
        const lw_weather_kind_t weather = view.lighting.weather;
        lv_color_t tint = lv_color_hex(weather == LW_WEATHER_SNOW ? 0xaab6c3 : 0x555265);
        lv_obj_set_style_image_recolor(wardrobe.image, tint, LV_PART_MAIN);
        lv_obj_set_style_image_recolor_opa(wardrobe.image, lw_v6_room_weather_shade(weather), LV_PART_MAIN);
        wardrobe.weather = (unsigned)weather;
    }
    if (!wardrobe.gap) {
        lv_image_set_src(wardrobe.image, &wardrobe.source);
        lv_obj_remove_flag(wardrobe.image, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_invalidate(wardrobe.image);
    }
    wardrobe.gap = gap;
}

static void wardrobe_unmount(void)
{
    wardrobe_close();
    memset(&wardrobe, 0, sizeof(wardrobe));
}
