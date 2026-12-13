/* Soup and millet respond to an existing seated bite, never a timer or
 * button inference. The 32 pose indices are shared with the eating art.
 * No writes to the world, no additional images, buffers or wall clocks.
 * SPDX-License-Identifier: MIT */
#include "lw_v6_runtime.h"
#include "lw_v6_rooms_geometry.h"
#include "lw_v6_meal_parts.h"

bool lw_v6_meal_dishes_ready(void)
{
    return table_art.pixels && table_art.slot[0].image && table_art.slot[1].image;
}

static unsigned tray_contact_frame(const lw_life_t *w, unsigned actor,
                                   const lw_v6_kitchen_t *s)
{
    if (!lw_v6_meal_pair_sync()) return 0;
    if (!w || w->paused || s != &w->state.kitchen || w->caps.camera != LW_V6_SPACE_KITCHEN ||
        !s->bites[actor] || s->bites[actor] > LW_V6_KITCHEN_BITES || !(s->seated & (1u << actor))) return 0;
    const lw_life_plan_t *p = &w->plan[actor];
    const lw_life_person_t *who = &w->state.people[actor];
    lw_v6_room_point_t foot;
    if (who->room != LW_V6_SPACE_KITCHEN || who->seat != LW_LIFE_CHAIR ||
        !p->token || p->phase != LW_PHASE_BITE || p->intent.action != LW_V6_ADVICE_EAT ||
        p->canceled || p->suspended || p->duration_ms != 5300u || p->phase_ms >= p->duration_ms ||
        !lw_v6_rooms_chair_point(actor, &foot) || foot.x != who->x || foot.y != who->y) return 0;
    unsigned f = p->phase_ms * 32u / p->duration_ms;
    if (f >= 3u && f <= 7u) return f - 2u;
    if (f >= 27u && f <= 30u) return f - 21u;
    return 0;
}

/* Paint only an occupied food texel. Near the last spoonful the exposed
 * glaze is much larger, and the disturbance narrows with the liquid. */
static void tray_drop(uint8_t *data, const char *mask, int x, int y, uint16_t c, unsigned a)
{
    if (x < 4 || x >= 34 || y < 3 || y >= 11 || mask[(y-3)*30 + x-4] == '.') return;
    tray_mark(data, x, y, c, a);
}

static void tray_contact_art(uint8_t *data, unsigned i, unsigned left, unsigned step, bool soup)
{
    static const uint8_t radius[] = {2, 3, 5, 8, 11, 2, 4, 7, 9};
    static const uint8_t strength[] = {128, 190, 167, 123, 60, 112, 156, 112, 54};
    const char *mask = meal_servings[soup ? 1 : 0][left-1u];
    const int turn = i ? 1 : -1;
    const int cx = i ? 21 : 17, y = left == 1u ? 8 : 7;
    unsigned gain = meal_gain(&fixtures.light);
    if (i && fixtures.light.lamp_on) gain -= (255u - fixtures.light.daylight) / 15u;
    uint16_t rim = meal_color(soup ? 0xffecb2u : 0xffefb7u, gain);
    uint16_t dip = meal_color(soup ? 0x9e4028u : 0xb37432u, gain);
    uint16_t glint = meal_color(soup ? 0xfff7dbu : 0xffd76bu, gain);
    int r = (int)(radius[step-1u] * (left+1u) / 4u);
    unsigned a = strength[step-1u];
    if (soup) {
        /* In a full bowl the first visible crest skirts the spoon. The
         * last mouthful stays small enough to be occluded by its lip. */
        if (left > 1u) r = 4 + (r*2)/3;
        for (int side = -1; side <= 1; side += 2) {
            int x = cx + side * r;
            tray_drop(data, mask, x, y, rim, a);
            tray_drop(data, mask, x+side, y, rim, a/2u);
            tray_drop(data, mask, x-side, y-1, glint, a);
            tray_drop(data, mask, x-2*side, y-1, rim, a/2u);
            tray_drop(data, mask, x-side, y+1, dip, a*3u/4u);
            if (r > 2) tray_drop(data, mask, x-2*side, y+1, rim, a/2u);
        }
        if (step <= 3u || (step >= 6u && step <= 7u)) {
            tray_drop(data, mask, cx, y, dip, a);
            tray_drop(data, mask, cx+turn, y, dip, a*3u/4u);
            tray_drop(data, mask, cx-turn, y+1, glint, a);
        }
    } else {
        /* The thicker porridge folds in instead of ringing like soup.
         * A grain catches the light and slips back along the spoon path. */
        int x = cx + turn * (r/2);
        tray_drop(data, mask, x, y, dip, a);
        tray_drop(data, mask, x+turn, y, glint, a);
        tray_drop(data, mask, x+2*turn, y-1, rim, a);
        tray_drop(data, mask, x+turn, y-1, rim, a);
        tray_drop(data, mask, x-turn, y+1, dip, a*2u/3u);
        const int far = cx-turn*(left == 1u ? r/2+1 : 5+r/3);
        tray_drop(data, mask, far, y, rim, a*3u/4u);
        tray_drop(data, mask, far-turn, y-1, rim, a/2u);
        if (left > 1u) tray_drop(data, mask, far, y+1, dip, a/2u);
    }
}

/* A full fixture update already rebuilt both bowls. On intervening ticks
 * touch only the active serving, and never interrupt its settling timer. */
static void tray_contact_tick(const lw_v6_kitchen_t *s, bool fresh)
{
    if (!s || !table_art.pixels || s->phase != LW_V6_KITCHEN_SERVED) {
        tray.contact[0] = tray.contact[1] = 0;
        return;
    }
    const lw_life_t *w = lw_v6_world();
    const bool soup = s->recipe == LW_V6_KITCHEN_SOUP;
    for (unsigned i = 0; i < 2; ++i) {
        if (tray.timer && (tray.seats & (1u << i))) {
            tray.contact[i] = 0;
            continue;
        }
        unsigned step = tray_contact_frame(w, i, s);
        if (fresh) tray.contact[i] = 0;
        if (step == tray.contact[i]) continue;
        tray.contact[i] = (uint8_t)step;
        uint8_t *data = meal_paint(true, soup, i, s->bites[i], &fixtures.light);
        if (step) tray_contact_art(data, i, s->bites[i], step, soup);
        if (fresh) continue;
        lv_obj_t *image = table_art.slot[i].image;
        lv_area_t clip;
        lv_obj_get_coords(image, &clip);
        clip.x1 += 4; clip.x2 = clip.x1 + 29;
        clip.y1 += 3; clip.y2 = clip.y1 + 7;
        if (lv_obj_invalidate_area(image, &clip) != LV_RESULT_OK)
            lv_obj_invalidate(image);
    }
}
