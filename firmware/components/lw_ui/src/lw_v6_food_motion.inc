/* Small transitions on the existing kitchen sprites. SPDX-License-Identifier: MIT
 *
 * Only react to a change that has already happened in a mounted room.
 * Never advance a recipe, seat somebody, or replay an older saved meal.
 * Both 40x22 slots already belong to the kitchen; no new pixel buffers.
 */
enum { TRAY_STILL, TRAY_PREP, TRAY_PLATE, TRAY_SIP, TRAY_STEP_MS = 80 };
_Static_assert(40 * 22 <= TABLE_ART_CAPACITY, "tray art needs the original bowl slots");
static struct {
    lv_timer_t *timer;
    uint8_t phase, recipe, bites[2], motion, step, seats, contact[2];
    uint32_t served;
    bool seen;
} tray;

static void tray_stop(void)
{
    if (tray.timer) lv_timer_delete(tray.timer);
    tray.timer = NULL;
    tray.motion = TRAY_STILL;
}

static void tray_dispose(void)
{
    tray_stop();
    memset(&tray, 0, sizeof(tray));
}

static void tray_mark(uint8_t *p, int x, int y, uint16_t color, unsigned opacity)
{
    if ((unsigned)x >= 40u || (unsigned)y >= 22u) return;
    unsigned index = (unsigned)(y * 40 + x);
    if (p[2 * 40 * 22 + index] == 255 && opacity < 255u) {
        const uint16_t old = (uint16_t)(p[2 * index] | ((unsigned)p[2 * index + 1] << 8));
        const unsigned inv = 255u - opacity;
        unsigned r = ((old >> 11) * inv + (color >> 11) * opacity + 127u) / 255u;
        unsigned g = (((old >> 5) & 63u) * inv + ((color >> 5) & 63u) * opacity + 127u) / 255u;
        unsigned b = ((old & 31u) * inv + (color & 31u) * opacity + 127u) / 255u;
        color = (uint16_t)((r << 11) | (g << 5) | b);
        opacity = 255;
    }
    meal_pixel(p, 40u * 22u, index, color, (uint8_t)opacity);
}

/* A little wooden measure tips towards the plate. Its lip stays over the
 * food; the last grains land before it lifts away. */
static void tray_millet(uint8_t *p, unsigned step, const uint16_t *colors)
{
    static const char cup[3][15 * 10 + 1] = {
        ".....BCCDDB...." "...BDQRRQPQDB.." "..BDQQRQQPQQDB."
        ".BCDPORQPQOQDCB" ".BCDDDEDEDEDDCB" "..BVDDWDDDWDCB."
        "..BVDVWDDVWDCB." "...BCDDWDDDVB.." "....BVCCCCVB..." ".....BBBBBB....",
        ".......BCDB...." ".....BDQRQPDB.." "...BDOQRQQPQDB."
        "..DOPQPRQQQOQCB" ".BVDDDDDEEEEDCB" ".BCDWDDDWVDDCB."
        "..BVWDDVWVVDCB." "..BCDWDVCCBBB.." "...BCVCBBB....." "....BBB........",
        ".........BCB..." ".......BCDDCB.." ".....BCWVDDCB.."
        "...BCDWVDDDDCB." "..BDEEDDDDWDCB." ".BVDDDWDDDVDCB."
        ".BCDDVWDDCBBB.." "..BVDDCCBB....." "...BBCBB......." ".....B........."
    };
    static const int8_t shift[16] = {22,20,17,14,12,11,11,11,11,11,11,12,14,17,20,23};
    static const int8_t high[16] = {8,7,5,4,3,2,2,2,2,2,2,3,4,5,7,8};
    int pose = step < 2 ? 0 : step < 6 ? 1 : 2;
    int x = shift[step], y = high[step];
    unsigned fade = step == 0 ? 168 : step < 13 ? 255 : (16 - step) * 65;
    for (int u = 2; u < 14; ++u)
        tray_mark(p, x + u, 18, colors[0], (45u + 6u * y) * fade / 255u);
    /* Handle pivots up as the scoop tips; keep a dark lip and a narrow
     * maple glint so it can't be mistaken for a floating loaf. */
    int span = 26 - x;
    if (span > 10) span = 10;
    for (int u = 0; u < span; ++u) {
        int q = y + 4 - (pose * u + 1) / 5;
        tray_mark(p, x + 13 + u, q, colors['B'-'A'], fade);
        tray_mark(p, x + 13 + u, q + 1, colors['V'-'A'], fade);
        tray_mark(p, x + 13 + u, q + 2, colors['B'-'A'], fade);
        if (u + 2 == span) tray_mark(p, x + 13 + u, q + 1, colors[0], fade);
    }
    for (int v = 0; v < 10; ++v) for (int u = 0; u < 15; ++u) {
        char c = cup[pose][v * 15 + u];
        if (c != '.') tray_mark(p, x + u, y + v, colors[c - 'A'], fade);
    }
    if (step >= 4 && step <= 12) {
        for (int j = 0; j < 9; ++j) {
            if ((int)step - j / 3 < 4 || (int)step - j / 3 > 10) continue;
            int xx = 13 - j + ((j + step) & 1u);
            int yy = 6 + j * 3 / 4 + ((j * 3 + step) & 1u);
            tray_mark(p, xx, yy + 1, colors['O'-'A'], 225);
            tray_mark(p, xx, yy, colors[((j & 1) ? 'R' : 'Q')-'A'], 255);
        }
    }
}

/* Carrot face, carrot heel, scallion and leaves. The original plate
 * stays at 512,301. Its right edge meets the spare 40x22 board patch. */
static void tray_prep(const lw_v6_room_lighting_t *light, bool soup)
{
    static const char chips[4][5 * 6 + 1] = {
        ".STT." "STNTS" "KTTSK" "KKSK." ".KK.." ".....",
        "..T.." ".STTS" "SKTTK" "KSSKK" ".KK.." ".....",
        ".IHI." "IHFIG" "HGHHG" ".GGG." "....." ".....",
        ".I..I" ".HIIH" "IHHIG" ".HGG." "..G.." "....."
    };
    static const int8_t lift[] = {0, 1, 2, 3, 2, 1, 0};
    static const int8_t travel[] = {0, 1, 3, 6, 10, 13, 15};
    const unsigned step = tray.step;
    uint8_t *dish = meal_paint(false, soup, 0, 0, light);
    for (unsigned y = 0; y < 9; ++y) {
        for (unsigned x = 0; x < 32; ++x) {
            unsigned p = 32u * y + x;
            unsigned land = soup ? 7 + (x < 10 ? 0 : x < 15 ? 3 : x < 20 ? 6 : 9)
                                 : 12u - y + ((x + y) % 3u);
            if (y + ((x + y) & 1u) < 7u && step < land)
                dish[2 * 32 * 16 + p] = 0;
        }
    }
    lv_obj_invalidate(table_art.slot[0].image);

    const bool attach = lv_obj_has_flag(table_art.slot[1].image, LV_OBJ_FLAG_HIDDEN);
    uint8_t *p = meal_begin(1, 40, 22);
    const unsigned gain = meal_gain(light);
    uint16_t colors[sizeof(meal_palette) / sizeof(meal_palette[0])];
    for (unsigned i = 0; i < sizeof(colors) / sizeof(colors[0]); ++i)
        colors[i] = meal_color(meal_palette[i], gain);
    if (!soup) tray_millet(p, step, colors);
    else for (int k = 3; k >= 0; --k) {
        int t = (int)step - k * 3;
        if (t >= 7) continue;
        if (t < 0) t = 0;
        const int x0 = 20 + k * 5;
        const int x = x0 - (x0 - 3 - k * 3) * travel[t] / 16;
        const int y = 13 - lift[t] - t / 3 + (k & 1);
        for (int j = 0; j < 5; ++j)
            tray_mark(p, x + j, 17 + (k & 1), colors[0], 108 - lift[t] * 15);
        for (int v = 0; v < 6; ++v) for (int u = 0; u < 5; ++u) {
            char c = chips[k][v * 5 + u];
            if (c != '.') tray_mark(p, x + u, y + v, colors[c - 'A'], 255);
        }
        if (t == 1 || t == 2) {
            tray_mark(p, x0, 12 - t, colors['F'-'A'], 192);
            tray_mark(p, x0 + 1, 13 - t, colors['N'-'A'], 140);
        }
    }
    if (attach) meal_show(1, 523, 294);
    else lv_obj_invalidate(table_art.slot[1].image);
}

/* Both settings retain their original place mats. The soup surface
 * settles a little later than the ceramic; only a changed bowl ripples. */
static void tray_plate(const lw_v6_room_lighting_t *light, bool soup)
{
    static const int8_t slide[] = {-4,-3,-2,-1,0};
    static const int8_t ripple[] = {0,1,2,4,6,8};
    const unsigned gain = meal_gain(light);
    const uint16_t shine = meal_color(soup ? 0xffe3b5u : 0xfff4c2u, gain);
    const uint16_t dark = meal_color(soup ? 0x93422fu : 0xb27729u, gain);
    for (unsigned i = 0; i < 2; ++i) {
        if (!(tray.seats & (1u << i))) continue;
        int t = tray.step;
        lv_obj_t *image = table_art.slot[i].image;
        if (tray.motion == TRAY_PLATE) {
            /* Let the nearer setting glide first, keeping at most one
             * moving LVGL object per tick. No bounce at contact. */
            if (i) t -= 4;
            if (t < 0) t = 0;
            if (t > 9) continue;
            if (t < 5) lv_obj_set_y(image, 450 + slide[t]);
            t -= 3;
        }
        uint8_t *p = meal_paint(true, soup, i, tray.bites[i], light);
        if (t >= 0 && t < 6 && tray.bites[i]) {
            const int cx = i ? 21 : 17;
            int radius = ripple[t] * (tray.bites[i] + 1) / 4 + 1;
            int y = tray.bites[i] == 1 ? 8 : 7;
            unsigned opacity = 187u - 24u * (unsigned)t;
            for (int side = -1; side <= 1; side += 2) {
                int x = cx + side * radius;
                if (soup) {
                    tray_mark(p, x, y, shine, opacity);
                    tray_mark(p, x + side, y - 1, shine, opacity);
                    tray_mark(p, x - side, y + 1, dark, opacity * 2 / 3);
                    if (t > 0 && t < 4) {
                        tray_mark(p, x + side, y, shine, opacity / 2);
                        tray_mark(p, x, y + 1, dark, opacity / 2);
                    }
                } else {
                    int roll = cx + side * (7 - t);
                    tray_mark(p, roll, y, shine, opacity);
                    tray_mark(p, roll - side, y + 1, dark, opacity);
                    tray_mark(p, roll - side, y, shine, opacity / 2);
                }
            }
        }
        lv_obj_invalidate(image);
    }
}

static void tray_draw(void)
{
    const bool soup = tray.recipe == LW_V6_KITCHEN_SOUP;
    if (tray.motion == TRAY_PREP) tray_prep(&fixtures.light, soup);
    else tray_plate(&fixtures.light, soup);
}

static void tray_tick(lv_timer_t *timer)
{
    (void)timer;
    unsigned n = tray.motion == TRAY_PREP ? 16 : tray.motion == TRAY_PLATE ? 11 : 6;
    if (++tray.step < n) {
        tray_draw();
        return;
    }
    if (tray.motion == TRAY_PREP) {
        lv_obj_add_flag(table_art.slot[1].image, LV_OBJ_FLAG_HIDDEN);
        (void)meal_paint(false, tray.recipe == LW_V6_KITCHEN_SOUP, 0, 0, &fixtures.light);
        lv_obj_invalidate(table_art.slot[0].image);
    } else {
        for (unsigned i = 0; i < 2; ++i) {
            if (!(tray.seats & (1u << i))) continue;
            (void)meal_paint(true, tray.recipe == LW_V6_KITCHEN_SOUP, i, tray.bites[i], &fixtures.light);
            lv_obj_invalidate(table_art.slot[i].image);
        }
    }
    tray_stop();
}

/* Waiting for the existing SERVE command. Two small bowls share one
 * transparent 40x22 slot at the back counter. No extra object or clock. */
static void tray_waiting(const lw_v6_room_lighting_t *light, bool soup)
{
    static const char cup[] =
        "....CFFFFFFFC...."
        "..CFFEEDDDEEFFC.."
        ".CFEEEEEEEEEEEFC."
        "BFEEDDDDDDDDEEFEB"
        "BFEEDDDDDDDDEEFEB"
        ".BFFFFFFFFFFFFEB."
        ".BGEFFEGIJGEFEDB."
        "..BGHEFJJHEFECB.."
        "...CEEHHEFEEBC..."
        "....BCDEDCBBBAA.."
        ".....BBCCBBAAAA.."
        "......AAAAAAA....";
    static const char filling[2][13 * 5 + 1] = {
        "...NQRROQRN.."
        "..NRQPOPQPNR."
        ".QQPJQRFHQPPQ"
        "..OQQNOPQOQP."
        "....OOQOPO...",
        "...NMSSMNM..."
        "..TJSNNKTIMT."
        ".TIGHSTKKEHSK"
        "..KSJTKHSSTM."
        "....KKJMKK..."
    };
    _Static_assert(sizeof(cup) == 17u * 12u + 1u, "counter bowl shape");
    uint8_t *p = meal_begin(0, 40, 22);
    uint16_t colors[sizeof(meal_palette) / sizeof(meal_palette[0])];
    const unsigned gain = meal_gain(light);
    for (unsigned i = 0; i < sizeof(colors) / sizeof(colors[0]); ++i)
        colors[i] = meal_color(meal_palette[i], gain);

    /* Warm bentwood rim, raised handles, one narrow contact shadow. */
    for (int x = 0; x < 40; ++x) {
        int edge = x < 20 ? x : 39 - x;
        if (edge >= 2) {
            tray_mark(p, x, 20, colors[0], 108);
            tray_mark(p, x, 19, colors['B'-'A'], 255);
        }
        tray_mark(p, x, 18, colors[(edge < 2 ? 'B' : 'V')-'A'], 255);
        tray_mark(p, x, 17, colors[(edge < 2 ? 'B' : 'W')-'A'], 255);
        tray_mark(p, x, 16, colors['C'-'A'], 255);
        tray_mark(p, x, 15, colors['U'-'A'], 255);
        if (edge < 4) tray_mark(p, x, 14, colors['B'-'A'], 255);
    }
    for (int side = 0; side < 2; ++side) {
        for (int y = 0; y < 12; ++y) for (int x = 0; x < 17; ++x) {
            char c = cup[y * 17 + x];
            if (x >= 2 && x <= 14 && y >= 1 && y <= 5) {
                int tx = side ? 14 - x : x - 2;
                char top = filling[soup ? 1 : 0][(y - 1) * 13 + tx];
                if (top != '.') c = top;
            }
            if (c != '.') tray_mark(p, 2 + 19 * side + x, 5 + side + y, colors[c - 'A'], c == 'A' ? 92 : 255);
        }
    }
    meal_show(0, 517, 294);
}

static void tray_receive(const lw_v6_kitchen_t *s)
{
    if (!s) {
        tray_dispose();
        return;
    }
    if (s->phase == LW_V6_KITCHEN_READY)
        tray_waiting(&fixtures.light, s->recipe == LW_V6_KITCHEN_SOUP);
    unsigned next = TRAY_STILL, seats = 0;
    if (tray.seen) {
        if (s->phase == LW_V6_KITCHEN_PREPARED && tray.phase == LW_V6_KITCHEN_EMPTY)
            next = TRAY_PREP;
        if (s->phase == LW_V6_KITCHEN_SERVED && s->recipe == tray.recipe) {
            if (tray.phase == LW_V6_KITCHEN_READY) {
                next = TRAY_PLATE;
                seats = 3;
            } else if (tray.phase == LW_V6_KITCHEN_SERVED && s->served_since == tray.served) {
                for (unsigned i = 0; i < 2; ++i)
                    if (s->bites[i] < tray.bites[i] && s->bites[i]) seats |= 1u << i;
                if (seats) next = TRAY_SIP;
            }
        }
    }
    if (s->phase != tray.phase || s->recipe != tray.recipe || s->served_since != tray.served ||
        s->bites[0] != tray.bites[0] || s->bites[1] != tray.bites[1]) tray_stop();
    tray.phase = s->phase;
    tray.recipe = s->recipe;
    tray.served = s->served_since;
    tray.bites[0] = s->bites[0];
    tray.bites[1] = s->bites[1];
    tray.seen = true;
    if (next != TRAY_STILL) {
        tray.timer = lv_timer_create(tray_tick, TRAY_STEP_MS, NULL);
        if (!tray.timer) return;
        tray.step = 0;
        tray.motion = (uint8_t)next;
        tray.seats = (uint8_t)seats;
    }
    if (tray.timer) tray_draw();
}

#include "lw_v6_food_contact.inc"
