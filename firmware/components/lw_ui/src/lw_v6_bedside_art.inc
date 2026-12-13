/* Bedside light, painted locally over the original glass. SPDX-License-Identifier: MIT
 *
 * A 26x34 pull and a 40x36 lantern on the existing room. New images never
 * accept input. Only the native lamp command can change light state. The
 * two small surfaces sit below residents; no full-plate invalidation.
 */
#include "lw_v6_wardrobe_glimpse.inc"

enum {
    PULL_W = 26, PULL_H = 34, PULL_X = 622, PULL_Y = 158,
    GLASS_W = 40, GLASS_H = 36, GLASS_X = 624, GLASS_Y = 276,
    PULL_BYTES = PULL_W * PULL_H * 3, GLASS_BYTES = GLASS_W * GLASS_H * 3,
    PULL_STEPS = 12
};

typedef struct {
    lv_obj_t *image;
    lv_image_dsc_t source;
    uint8_t *data;
    unsigned w, h;
} bedside_patch_t;

static struct {
    uint8_t *pixels;
    lv_timer_t *timer;
    bedside_patch_t pull, glass;
    unsigned step, phase;
    uint8_t daylight;
    bool lamp;
} bedside_art;

/* Only apply hand-aligned details to a matching plate. Compare local
 * edges, not absolute brightness: plates are already exposure-adjusted. */
static unsigned bedside_green(const uint8_t *base, unsigned x, unsigned y)
{
    size_t p = 2u * (LW_V6_ROOM_WIDTH * y + x);
    unsigned rgb = base[p] | ((unsigned)base[p + 1] << 8);
    return (rgb >> 5) & 63u;
}

static bool bedside_layout(const uint8_t *base)
{
    return base &&
        bedside_green(base, 633, 168) > bedside_green(base, 633, 161) + 4u &&
        bedside_green(base, 646, 296) > bedside_green(base, 638, 306) + 5u &&
        bedside_green(base, 597, 161) > bedside_green(base, 601, 109) + 6u &&
        bedside_green(base, 647, 296) > bedside_green(base, 645, 304) + 4u;
}

static void bedside_dot(bedside_patch_t *patch, int x, int y, uint32_t color, unsigned alpha)
{
    if ((unsigned)x >= patch->w || (unsigned)y >= patch->h) return;
    unsigned p = (unsigned)y * patch->w + (unsigned)x;
    unsigned rgb = ((color >> 8) & 0xf800u) | ((color >> 5) & 0x07e0u) | ((color >> 3) & 31u);
    patch->data[p * 2u] = (uint8_t)rgb;
    patch->data[p * 2u + 1u] = (uint8_t)(rgb >> 8);
    patch->data[patch->w * patch->h * 2u + p] = (uint8_t)alpha;
}

static void bedside_begin(bedside_patch_t *patch)
{
    lv_image_cache_drop(&patch->source);
    memset(patch->data, 0, patch->w * patch->h * 3u);
}

static void bedside_pull(unsigned step)
{
    static const int8_t shift[PULL_STEPS] = {0, 1, 3, 4, 3, 0, -2, -3, -2, 0, 1, 0};
    static const uint8_t stretch[PULL_STEPS] = {3, 4, 2, 0, 0, 1, 0, 0, 1, 0, 0, 0};
    static const char jewel[10][10] = {
        "...aba...", "..abcba..", "...aba...", "..addda..", ".adeceda.",
        ".afdddba.", "..afbba..", "...aba...", "....a....", "....b...."
    };
    static const uint32_t brass[] = {0x844431,0xd88634,0xffdf8a,0xd65f47,0xffac77,0xa03c39};
    static const uint32_t shadow[] = {0x452c2b,0x885342,0xbc8862,0x87403d,0xc27a5b,0x692e33};
    bedside_patch_t *patch = &bedside_art.pull;
    bedside_begin(patch);
    int length = 16 + (step < PULL_STEPS ? stretch[step] : 0);
    int dx = step < PULL_STEPS ? shift[step] : 0;
    int x = 12;
    const uint32_t *colors = bedside_art.lamp || bedside_art.daylight >= 160u ? brass : shadow;
    for (int i = 0; i < length; ++i) {
        x = 12 + i * dx / (length - 1);
        int y = 2 + i;
        bedside_dot(patch, x + 2, y + 1, 0x713c30, 48);
        bedside_dot(patch, x, y, colors[0], 225);
        if (i % 3 == 0) bedside_dot(patch, x + 1, y, colors[1], 244);
        if (i % 3 == 1) bedside_dot(patch, x, y, colors[2], 238);
    }
    for (int y = 0; y < 10; ++y) {
        for (int u = 0; u < 9; ++u) {
            char c = jewel[y][u];
            if (c == '.') continue;
            int px = x + u - 4, py = 2 + length + y;
            bedside_dot(patch, px + 2, py + 1, 0x733836, 66);
            bedside_dot(patch, px, py, colors[c - 'a'], 249);
        }
    }
    lv_obj_invalidate(patch->image);
}

static void bedside_glass(void)
{
    static const int8_t lean[] = {0,0,1,1,0,0,-1,-1,0,1,1,0,-1,0,0,0};
    static const uint8_t warm[] = {5,7,8,6,3,2,4,5,6,6,4,1,2,5,7,6};
    static const uint8_t specks[][2] = {
        {15,15}, {19,15}, {25,15}, {29,15}, {13,18}, {17,18}, {27,18}, {31,18},
        {16,21}, {20,21}, {24,21}, {28,21}, {14,24}, {18,24}, {26,24}, {30,24}
    };
    bedside_patch_t *p = &bedside_art.glass;
    bedside_begin(p);
    unsigned frame = bedside_art.phase & 15u;
    unsigned flicker = warm[frame];
    int tip = 22 + lean[frame];
    unsigned gain = bedside_art.lamp ? 8u : 0u;
    if (bedside_art.step < 4) {
        unsigned rise = (bedside_art.step + 1u) * 2u;
        gain = bedside_art.lamp ? rise : 8u - rise;
    }
    /* The little faceted jar is a secondary light in the room's own
     * lighting model. When switched off, keep its uneven glass silhouette
     * and tone down the authored hot core instead of erasing the object. */
    for (int y = 8; y <= 29; ++y) {
        int r = y < 13 ? y - 2 : (y >= 25 ? 35 - y : 11);
        for (int x = -r; x <= r; ++x) {
            int ax = x < 0 ? -x : x;
            int dy = y > 19 ? y - 19 : 19 - y;
            int distance = ax + dy;
            unsigned glass = (unsigned)(distance < 7 ? 17 - distance : 10);
            if (ax >= r - 1) glass /= 2u;
            unsigned opacity = glass * (8u - gain);
            if (opacity) bedside_dot(p, 22+x, y, 0x5a3b3e, opacity);
            if (gain >= 6u && distance < 10) {
                unsigned light = (unsigned)(10 - distance) * (flicker + 1u) * gain / 10u;
                bedside_dot(p, 22+x, y, 0xffb544, light);
            }
        }
    }
    if (gain != 0u) {
        /* The brightest pixels track the wick; amber carries into the
         * four lines of cut-outs, the handle and the lace-covered shelf. */
        int top = 14 - (int)(flicker / 3u);
        for (int y = top; y < 21; ++y) {
            int x = y < 16 ? tip : 22;
            int half = y < 15 || y == 20 ? 0 : 1;
            for (int d = -half; d <= half; ++d)
                bedside_dot(p, x+d, y, d ? 0xffde7c : 0xfff5c6, gain * (d ? 16u : 24u));
        }
        for (unsigned i = 0; i < sizeof(specks) / sizeof(specks[0]); ++i) {
            unsigned a = warm[(frame + i / 4u) & 15u] + 3u;
            int x = specks[i][0], y = specks[i][1];
            bedside_dot(p, x, y, 0xffffdc, gain * a * 2u);
            bedside_dot(p, x, y+1, 0xffc867, gain * a);
        }
        for (int j = 0; j < 9; ++j) {
            bedside_dot(p, 18+j, 5, 0xffefb2, gain * (4u + flicker));
            bedside_dot(p, 16+j, 32, 0xffc96b, gain * (1u + flicker));
        }
        bedside_dot(p, 5, 11, 0xffdfa6, gain * (4u + flicker));
        bedside_dot(p, 5, 12, 0xffeeaf, gain * (5u + flicker));
        bedside_dot(p, 4, 13, 0xffd18e, gain * (3u + flicker));
    }
    lv_obj_invalidate(p->image);
}

static void bedside_cadence(void)
{
    bool moving = bedside_art.step < PULL_STEPS;
    bool twilight = bedside_art.lamp && bedside_art.daylight < 190u;
    if (!moving && !twilight) {
        lv_timer_pause(bedside_art.timer);
        return;
    }
    lv_timer_set_period(bedside_art.timer, moving ? 65u : 180u);
    lv_timer_reset(bedside_art.timer);
    lv_timer_resume(bedside_art.timer);
}

static void bedside_advance(lv_timer_t *timer)
{
    (void)timer;
    if (!bedside_art.pixels) return;
    if (bedside_art.step < PULL_STEPS) {
        ++bedside_art.step;
        bedside_pull(bedside_art.step);
        if (bedside_art.step == PULL_STEPS) bedside_cadence();
    }
    ++bedside_art.phase;
    if (bedside_art.lamp || bedside_art.step <= 4) bedside_glass();
}

static void bedside_art_tick(const lw_v6_room_lighting_t *light)
{
    if (!bedside_art.pixels) return;
    wardrobe_step();
    bool changed = light->lamp_on != bedside_art.lamp;
    uint8_t before = bedside_art.daylight;
    bedside_art.daylight = light->daylight;
    bedside_art.lamp = light->lamp_on;
    if (changed) {
        bedside_art.step = 0;
        bedside_pull(0);
        bedside_glass();
        bedside_cadence();
    } else if ((before < 190u) != (light->daylight < 190u) ||
               (before < 160u) != (light->daylight < 160u)) {
        bedside_pull(bedside_art.step);
        bedside_cadence();
    }
}

static bool bedside_piece(bedside_patch_t *patch, lv_obj_t *parent, uint8_t *data,
                          int x, int y, unsigned w, unsigned h)
{
    patch->data = data;
    patch->w = w;
    patch->h = h;
    patch->image = lv_image_create(parent);
    if (!patch->image) return false;
    lv_obj_remove_flag(patch->image, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(patch->image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(patch->image, x, y);
    lv_image_set_antialias(patch->image, false);
    patch->source = lw_pixel_rgb565_image(data, w, h, true);
    lv_image_set_src(patch->image, &patch->source);
    return true;
}

static void bedside_art_mount(lv_obj_t *parent, const uint8_t *base, const lw_v6_room_lighting_t *light)
{
    if (!bedside_layout(base)) return;
    bedside_art.pixels = lw_pixel_alloc(PULL_BYTES + GLASS_BYTES);
    if (!bedside_art.pixels) return;
    bedside_art.timer = lv_timer_create(bedside_advance, 180, NULL);
    if (!bedside_art.timer) {
        free(bedside_art.pixels);
        bedside_art.pixels = NULL;
        return;
    }
    bedside_art.lamp = light->lamp_on;
    bedside_art.daylight = light->daylight;
    bedside_art.step = PULL_STEPS;
    if (!bedside_piece(&bedside_art.pull, parent, bedside_art.pixels, PULL_X, PULL_Y, PULL_W, PULL_H) ||
        !bedside_piece(&bedside_art.glass, parent, bedside_art.pixels + PULL_BYTES,
                       GLASS_X, GLASS_Y, GLASS_W, GLASS_H)) {
        lv_timer_delete(bedside_art.timer);
        if (bedside_art.pull.image) {
            lv_image_set_src(bedside_art.pull.image, NULL);
            lv_image_cache_drop(&bedside_art.pull.source);
            lv_obj_delete(bedside_art.pull.image);
        }
        free(bedside_art.pixels);
        memset(&bedside_art, 0, sizeof(bedside_art));
        return;
    }
    bedside_pull(PULL_STEPS);
    bedside_glass();
    lv_obj_remove_flag(bedside_art.pull.image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(bedside_art.glass.image, LV_OBJ_FLAG_HIDDEN);
    wardrobe_mount(parent);
    bedside_cadence();
}

static void bedside_art_unmount(void)
{
    wardrobe_unmount();
    if (!bedside_art.pixels) return;
    lv_timer_delete(bedside_art.timer);
    lv_image_set_src(bedside_art.pull.image, NULL);
    lv_image_set_src(bedside_art.glass.image, NULL);
    lv_image_cache_drop(&bedside_art.pull.source);
    lv_image_cache_drop(&bedside_art.glass.source);
    free(bedside_art.pixels);
    memset(&bedside_art, 0, sizeof(bedside_art));
}
