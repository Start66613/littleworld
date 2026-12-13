/* Window views on the native kitchen and bedroom plates. SPDX-License-Identifier: MIT
 *
 * Only the outdoor material is touched. Kitchen rain lives behind the
 * existing frames; bedroom snow rests on the same garden's ivy, flowers
 * and a few stone edges. No new weather source, timers or file reads.
 */
typedef struct { uint16_t x, y; uint8_t w, h; const char *shape; } inset_stamp_t;
typedef struct { uint8_t *raw; } inset_save_t;
static inset_save_t inset_saved[2];

/* The lowest right pane is behind a real potted herb, not exterior glass. */
static const inset_stamp_t rain_panes[] = {
    {354,145,17,39,NULL}, {378,145,29,39,NULL}, {429,145,28,39,NULL}, {466,145,15,39,NULL},
    {344,191,27,37,NULL}, {378,191,29,37,NULL}, {429,191,28,37,NULL}, {466,191,26,37,NULL},
    {345,236,26,36,NULL}, {378,236,29,36,NULL}, {429,236,26,36,NULL},
};

/* Row-major snow palette: . clear, , dust, - underside, + cool shadow,
 * w snow body, * highlighted crest. Small caps follow the real leaves. */
static const inset_stamp_t garden_frost[] = {
    /* Ivy: the snowy side faces upwards and slightly toward the courtyard lamp. */
    {876,109,12,4, "......,+ww.." "...+www**ww." ",www*ww++,-." "++,+,,......"},
    {885,104,12,5, ".....,ww+..." "....w**ww+,." "..,w*ww++..." ".,w+,-......" "+,.........."},
    {898,102,12,4, "....,**w,.+w" ".w**www*www+" ",www+,++,+,," "++-,........"},
    {908,97,7,3, "..,+w*." "+++w+,." "+,..,.."},
    {896,111,6,3, "..+w+." "www++," ",+,,.."},
    {881,115,5,3, ".,w*," "ww+,." "+-..."},
    {878,125,8,5, "...ww+,." "..w**ww+" "..www-+," ".,+,...." ",,......"},
    {888,123,7,3, "..+ww,." "ww*++,-" "+-....."},
    {882,134,9,4, "....w+,.," ",ww**www+" ",+www-++," "..,+....."},
    {900,136,8,4, "..+w...," "+www++,." "ww++w+.." "-..,+..."},
    {876,146,11,4, "..,w*ww++.." ".w**w++,,-," "ww+-,......" "+,........."},
    {877,155,5,3, ".w*,." ",w+++" ",...-"},
    {889,159,12,4, "....,*w+...." "..www**w*+,." ",wwwww+www+-" "+...-,..,+.."},
    {883,165,6,3, "...,ww" ",wwww+" "-++-.."},
    {897,168,9,4, "..ww+...." "..+www*+," "....,+ww+" "......,+,"},
    {876,178,9,4, ".....,w*+" ".,w*www+," "www-++..." "++,......"},
    {900,187,8,3, "..,.+w,." "...,w++-" "..,++..."},
    {881,193,12,5, ".ww,........" "..w**w+....." "..+wwww*ww,." "...-,+www++-" "........,+.."},
    {895,198,7,3, "...,ww." "..ww++," ",++-..."},
    {877,204,9,3, "...+www+." ".+wwww++-" "w++....,."},
    {927,98,9,4, ".,ww+...." "ww**ww,,." "+--,+ww+." "......,+,"},
    {939,102,8,3, "..+www,." ",w*++ww+" "-++...,,"},
    {946,95,8,3, "..,wwww." "+www+--," "+-,....."},
    {926,114,8,4, "....,ww+" ".,www*+," "ww++,..." "-,......"},
    {950,115,7,3, ".,w++.." ",+www+," "....,++"},
    /* Pink hydrangeas and the second, smaller pot. */
    {934,190,10,4, "....+ww,.." "..www**w,." "w*www++ww+" "+--,,..-+,"},
    {941,185,10,4, "...+**ww,." "..w*w*ww++" "+www++,,-." ",+,,......"},
    {943,193,9,4, ".....,w*." ".*ww,w**w" "wwwww+,,+" ",++--...."},
    {952,182,8,4, "...+ww,." "..www**w" ",ww++,++" "+-,....."},
    {955,190,11,5, "....+**w..." "..ww***www," ".w*www++ww+" "+ww+,---.,," ".,,........"},
    {967,196,8,4, "..,w**,." "ww*wwww+" ",www+,+," "---....."},
    {932,201,8,4, "...,*w,." "..ww*ww+" ",www++++" "+-....,,"},
    {942,204,10,4, "..,+w*,..." ".+w*www*+," "www++wwww+" "-,....,++-"},
    {954,200,11,4, "...+w*ww..." ".ww***ww+,." "wwww++wwww+" ",++,...-,++"},
    {969,208,9,4, "..+*w...." "www*ww*+," "++,+wwww+" ".....,++-"},
    {965,226,8,3, "...+www." ",www++.," "++,...,."},
    {972,222,7,4, "..,ww.." ".ww*www" "ww++,,+" "-,....,"},
    /* A dusting of slush caught in the diagonal paving joints. */
    {877,239,16,3, "...,,+wwww,+.,.." ",+wwww+++,,...,," "++,............."},
    {894,239,8,2, ".,,,+ww." "+wwww+,,"},
    {905,245,10,3, ".....,,,++" ",,+wwwww+." ",+,......."},
    {879,249,10,3, ".,ww+,...." "...,+www,," "........+,"},
    {889,256,10,3, ",.....,,w+" "..,+www++," "+++,......"},
    {906,256,6,2, "..,+w+" ",ww+,."},
    {927,246,11,3, ",www+,,...." "...,++www,." ".......,,+,"},
    {943,249,8,2, ".,,www+," "+,..,,.."},
    {955,255,14,3, "...,+ww+,....." ".+ww++,+www+,," "..,-.......+,,"},
    {947,264,10,3, "....,,.++w" "..,+wwwww+" ",+++,....."},
    {966,266,7,3, ".,w+..." ".,++ww+" ".....,,"},
    {956,277,10,3, "...,,ww+,." ",www+++.,," "+-........"},
};

static void inset_release(unsigned slot)
{
    free(inset_saved[slot].raw);
    inset_saved[slot].raw = NULL;
}

static bool inset_known(const lw_v6_room_pixels_t *p, bool kitchen)
{
    /* FNV guards on the current RGB565 glass rectangle after the existing
     * lamp shader. Unsupported geometry retains the unmodified window. */
    static const uint32_t kitchen_keys[3][2] = {
        {0x150f4067u, 0x9f0336d5u}, {0x13fbf618u, 0xb0b7a55bu},
        {0x3450424du, 0x6a76158fu}
    };
    static const uint32_t bedroom_keys[3] = {0x7a27c540u, 0xc8231933u, 0x26548f11u};
    const unsigned phase = p->key.profile;
    if (phase > LW_V6_ROOM_NIGHT) return false;
    uint32_t key = 2166136261u;
    const int x = kitchen ? 340 : 870;
    const int width = kitchen ? 155 : 115;
    for (int y = kitchen ? 140 : 85; y < (kitchen ? 275 : 290); ++y) {
        const uint8_t *line = p->base + (y * LW_V6_ROOM_WIDTH + x) * 2;
        for (int i = 0; i < width * 2; ++i) key = (key ^ line[i]) * 16777619u;
    }
    return key == (kitchen ? kitchen_keys[phase][p->key.lamp_on] : bedroom_keys[phase]);
}

static uint16_t inset_mix(uint16_t a, uint16_t b, int q)
{
    const int inv = 32 - q;
    return (uint16_t)(((((a >> 11) * inv + (b >> 11) * q + 16) >> 5) << 11) |
        (((((a >> 5) & 63) * inv + ((b >> 5) & 63) * q + 16) >> 5) << 5) |
        (((a & 31) * inv + (b & 31) * q + 16) >> 5));
}

#define INSET_RGB(c) (uint16_t)((((c) >> 8) & 0xf800u) | (((c) >> 5) & 0x07e0u) | (((c) >> 3) & 31u))

static uint16_t inset_rain(uint16_t pixel, const inset_stamp_t *s, int x, int y,
                           unsigned phase, bool storm)
{
    /* Work in world coordinates: one bank of clouds spans all the panes.
     * Their stepped silhouette sits above the translucent rain curtain. */
    static const uint16_t sky[3][4] = {
        {INSET_RGB(0x788ba5), INSET_RGB(0xbcc8d4), INSET_RGB(0x425774), INSET_RGB(0x728c86)},
        {INSET_RGB(0x605978), INSET_RGB(0xd7a299), INSET_RGB(0x343857), INSET_RGB(0x665468)},
        {INSET_RGB(0x111a35), INSET_RGB(0x354868), INSET_RGB(0x101528), INSET_RGB(0x183047)},
    };
    static const uint8_t bank[] = {
        161,158,157,156,155,158,159,161,166,166,168,167,167,164,163,161,
        162,163,165,167,168,167,164,162,162,161,158,156,157,158,158,160,
        163,163,163,164,167,166,165
    };
    static const uint8_t woods[] = {
        213,210,206,205,209,215,221,224,234,236,241,246,251,
        254,254,249,244,239,234,231,224,220,211,207,205,210
    };
    int x0 = s->x, x1 = s->x + s->w - 1;
    if (x0 <= 354 && y < 229) x0 = y < 185 ? 362 - (y - 145) / 6 : 354 - (y - 191) * 10 / 36;
    if (x0 == 466) x1 = y < 185 ? 471 + (y - 145) / 5 : 481 + (y - 191) * 10 / 36;
    if (x < x0 || x > x1 || (x >= 429 && x <= 433 && y >= 268)) return pixel;
    const int sky_y = y - 145;
    const int height = sky_y < 85 ? sky_y * 32 / 85 : 32;
    const int ridge = bank[(x - 340) / 4];
    const int treeline = woods[(x - 340) / 6];
    uint16_t wash = inset_mix(sky[phase][0], sky[phase][1], height);
    if (y < ridge) wash = inset_mix(wash, sky[phase][2], y < ridge - 3 ? 10 : 6);
    if (y >= ridge && y < ridge + 3) wash = inset_mix(wash, sky[phase][1], 7);
    if (storm) wash = inset_mix(wash, sky[phase][2], 10);
    if (y >= treeline - 3) {
        const int w = y - treeline + 3;
        wash = inset_mix(wash, sky[phase][3], w < 7 ? w * 3 : 22);
    }
    const int band = (x + y / 5) % 43;
    if (band < 3 || (band >= 26 && band < 31))
        wash = inset_mix(wash, sky[phase][1], band < 3 ? 4 : 3);
    int strength = phase == LW_V6_ROOM_NIGHT ? 15 : phase == LW_V6_ROOM_DUSK ? 19 : 22;
    if (storm) strength += 4;
    if (phase == LW_V6_ROOM_NIGHT && y < 183 && ((pixel >> 5) & 63) > 15) strength = 29;
    if (y >= treeline) strength -= 4;
    if (x == x0 || x == x1 || y == s->y || y == s->y + s->h - 1) strength = strength * 3 / 4;
    if (x0 == 429 && y >= 236 && x >= 451) strength = strength * (456 - x) / 5;
    return inset_mix(pixel, wash, strength);
}

static uint16_t inset_snow(uint16_t pixel, const inset_stamp_t *s, int x, int y, unsigned phase)
{
    static const uint16_t snow[3][3] = {
        {INSET_RGB(0xfff9ec), INSET_RGB(0xd9e2f4), INSET_RGB(0x8f9bc0)},
        {INSET_RGB(0xfbe6ce), INSET_RGB(0xc6bfdb), INSET_RGB(0x837eae)},
        {INSET_RGB(0xc2cfe9), INSET_RGB(0x859dcb), INSET_RGB(0x435885)}
    };
    const int dx = x - s->x, dy = y - s->y;
    const char mark = s->shape[dy * s->w + dx];
    if (mark == '.') return pixel;
    const bool stone = s->y >= 239;
    const int tone = mark == '*' ? 0 : mark == 'w' ? 1 : 2;
    uint16_t color = snow[phase][tone];
    if (!stone && x > 931 && x < 964 && y >= 180)
        color = inset_mix(color, INSET_RGB(0xffdaa0), phase == LW_V6_ROOM_NIGHT ? 6 : 3);
    int opacity = mark == '*' ? 26 : mark == 'w' ? 23 : mark == '+' ? 17 : mark == '-' ? 9 : 6;
    if (stone) opacity = opacity * 3 / 5;
    if (s->y < 175) opacity = opacity * 9 / 10;
    return inset_mix(pixel, color, opacity);
}
#undef INSET_RGB

static void inset_apply(unsigned slot)
{
    room_plate_t *plate = &view.plate[slot];
    const lw_v6_room_pixels_t *p = &plate->pixels;
    if (!p->base || (p->key.room != LW_V6_SPACE_KITCHEN && p->key.room != LW_V6_SPACE_BEDROOM)) return;
    const bool kitchen = p->key.room == LW_V6_SPACE_KITCHEN;
    const lw_weather_kind_t weather = view.lighting.weather;
    const bool active = kitchen ? weather == LW_WEATHER_RAIN || weather == LW_WEATHER_STORM :
                                  weather == LW_WEATHER_SNOW;
    const inset_stamp_t *marks = kitchen ? rain_panes : garden_frost;
    const size_t count = (kitchen ? sizeof(rain_panes) : sizeof(garden_frost)) / sizeof(*marks);
    uint8_t *old = inset_saved[slot].raw;
    if (old == NULL) {
        if (!active || !inset_known(p, kitchen)) return;
        size_t size = 0;
        for (size_t i = 0; i < count; ++i) {
            const inset_stamp_t *s = &marks[i];
            if (s->x + s->w > LW_V6_ROOM_WIDTH || s->y + s->h > LW_V6_ROOM_HEIGHT) return;
            if (!kitchen && (!s->shape || strlen(s->shape) != (size_t)s->w * s->h)) return;
            size += 2u * s->w * s->h;
        }
        old = lw_pixel_alloc(size);
        if (old == NULL) return;
        inset_saved[slot].raw = old;
        uint8_t *dst = old;
        for (size_t i = 0; i < count; ++i) {
            const inset_stamp_t *s = &marks[i];
            for (int y = s->y; y < s->y + s->h; ++y) {
                memcpy(dst, p->base + (y * LW_V6_ROOM_WIDTH + s->x) * 2, 2u * s->w);
                dst += 2u * s->w;
            }
        }
    }
    for (size_t i = 0; i < count; ++i) {
        const inset_stamp_t *s = &marks[i];
        for (int y = s->y; y < s->y + s->h; ++y) {
            uint8_t *row = p->base + (y * LW_V6_ROOM_WIDTH + s->x) * 2;
            if (!active) {
                memcpy(row, old, 2u * s->w);
                old += 2u * s->w;
                continue;
            }
            for (int x = s->x; x < s->x + s->w; ++x, row += 2, old += 2) {
                const uint16_t pixel = (uint16_t)(old[0] | (old[1] << 8));
                const uint16_t result = kitchen ?
                    inset_rain(pixel, s, x, y, p->key.profile, weather == LW_WEATHER_STORM) :
                    inset_snow(pixel, s, x, y, p->key.profile);
                row[0] = (uint8_t)result;
                row[1] = (uint8_t)(result >> 8);
            }
        }
    }
    if (!active) inset_release(slot);
    lv_image_cache_drop(&plate->base);
}
