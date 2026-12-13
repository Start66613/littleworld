/* Direct sun on the native kitchen floor. SPDX-License-Identifier: MIT
 *
 * The two daylight plates already contain a hard window projection. In
 * overcast weather, reconstruct the wood under it from the same plank's
 * unlit ends. Work on the resident RGB565 base only, below all actors.
 * Keep the source trapezoid per live fade slot so no exposure accumulates.
 */
enum {
    SUN_Y = 464, SUN_ROWS = 72, SUN_LEFT = 286, SUN_RIGHT = 509,
    SUN_PIXELS = SUN_ROWS * (SUN_RIGHT - SUN_LEFT)
               + SUN_ROWS * (SUN_ROWS - 1) / 2
               + (SUN_ROWS / 2) * (SUN_ROWS / 2 - 1)
};

_Static_assert(SUN_ROWS % 2 == 0 && SUN_LEFT - SUN_ROWS + 1 >= 214 &&
               SUN_RIGHT + (SUN_ROWS - 1) / 2 <= 545,
               "plank references must stay outside the projection");
static uint8_t *sun_saved[2];

static void kitchen_sun_release(unsigned slot)
{
    free(sun_saved[slot]);
    sun_saved[slot] = NULL;
}

static unsigned kitchen_sun_dose(lw_weather_kind_t weather)
{
    switch (weather) {
    case LW_WEATHER_CLOUDY: return 156;
    case LW_WEATHER_FOG:    return 232;
    case LW_WEATHER_RAIN:   return 240;
    case LW_WEATHER_SNOW:   return 222;
    case LW_WEATHER_STORM:  return 252;
    default:                return 0;
    }
}

static bool kitchen_sun_known(const lw_v6_room_pixels_t *p)
{
    /* These are FNV-1a geometry guards, not authentication. Record only
     * the floor, after the existing lamp treatment, never the furniture.
     * Unknown/moved windows and user plates keep their authored image. */
    const bool day = p->key.profile == LW_V6_ROOM_DAY;
    const uint32_t expected = p->key.lamp_on ?
        (day ? 0xffb3ef4bu : 0x47d3cfadu) : (day ? 0x281a5980u : 0x0958df78u);
    uint32_t hash = 2166136261u;
    for (unsigned y = SUN_Y; y < SUN_Y + SUN_ROWS; ++y) {
        const uint8_t *line = p->base + 2 * (y * LW_V6_ROOM_WIDTH + 206);
        for (unsigned i = 0; i < 348 * 2; ++i) hash = (hash ^ line[i]) * 16777619u;
    }
    return hash == expected;
}

static unsigned kitchen_sun_pixel(const uint8_t *p)
{
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

typedef struct { int r, g, b; } sun_rgb_t;

static sun_rgb_t kitchen_sun_wood(const uint8_t *line, int x)
{
    sun_rgb_t sum = {0};
    for (int i = 0; i < 8; ++i) {
        unsigned v = kitchen_sun_pixel(line + 2 * (x + i));
        sum.r += v >> 11;
        sum.g += (v >> 5) & 63;
        sum.b += v & 31;
    }
    return sum; /* three fractional bits */
}

static int kitchen_sun_subdue(int source, int a, int b, int x, int strength)
{
    const int wood = x < 400 ? (a * (400 - x) + b * (x - 206) + 97) / 194
                             : (a * (554 - x) + b * (x - 400) + 77) / 154;
    const int excess = source * 8 - wood;
    if (excess <= 0) return source;
    return source - (excess * strength + 9216) / 18432; /* 8 * 256 * 9 */
}

static void kitchen_sun_apply(unsigned slot)
{
    room_plate_t *plate = &view.plate[slot];
    const lw_v6_room_pixels_t *p = &plate->pixels;
    if (!p->base || p->key.room != LW_V6_SPACE_KITCHEN ||
        (p->key.profile != LW_V6_ROOM_DAY && p->key.profile != LW_V6_ROOM_DUSK))
        return;
    const int dose = (int)kitchen_sun_dose(view.lighting.weather);
    const bool first = sun_saved[slot] == NULL;
    if (first) {
        if (!dose || !kitchen_sun_known(p)) return;
        sun_saved[slot] = lw_pixel_alloc(SUN_PIXELS * 2);
        if (!sun_saved[slot]) return;
    }

    uint8_t *old = sun_saved[slot];
    const bool day = p->key.profile == LW_V6_ROOM_DAY;
    for (int y = 0; y < SUN_ROWS; ++y) {
        uint8_t *line = p->base + 2 * ((SUN_Y + y) * LW_V6_ROOM_WIDTH);
        const int left = SUN_LEFT - y, right = SUN_RIGHT + y / 2;
        const size_t bytes = 2u * (unsigned)(right - left);
        if (first) memcpy(old, line + 2 * left, bytes);
        if (!dose) {
            memcpy(line + 2 * left, old, bytes);
            old += bytes;
            continue;
        }
        const sun_rgb_t a = kitchen_sun_wood(line, 206);
        const sun_rgb_t b = kitchen_sun_wood(line, 545);
        const sun_rgb_t mid = {a.r + (day ? 0 : 10), a.g + (day ? 11 : 12), a.b + (day ? 7 : 3)};
        /* Preserve a broad, diffuse bounce at centre. Fade gently at the
         * trapezoid edges so no new straight border is projected. */
        int fade = 9;
        if (2 * y < fade) fade = 2 * y;
        if (2 * (SUN_ROWS - 1 - y) < fade) fade = 2 * (SUN_ROWS - 1 - y);
        for (int x = left; x < right; ++x, old += 2) {
            int edge = fade;
            if (x - left < edge) edge = x - left;
            if (right - 1 - x < edge) edge = right - 1 - x;
            const unsigned v = kitchen_sun_pixel(old);
            const sun_rgb_t lo = x < 400 ? a : mid;
            const sun_rgb_t hi = x < 400 ? mid : b;
            const int strength = dose * edge;
            const int r = kitchen_sun_subdue(v >> 11, lo.r, hi.r, x, strength);
            const int g = kitchen_sun_subdue((v >> 5) & 63, lo.g, hi.g, x, strength);
            const int blue = kitchen_sun_subdue(v & 31, lo.b, hi.b, x, strength);
            const int result = (r << 11) | (g << 5) | blue;
            line[2 * x] = (uint8_t)result;
            line[2 * x + 1] = (uint8_t)(result >> 8);
        }
    }
    if (!dose) kitchen_sun_release(slot);
    lv_image_cache_drop(&plate->base);
}
