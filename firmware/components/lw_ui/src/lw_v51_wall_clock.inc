/* Wall clock and reminder typography, intended for lw_v51_room.c only.
 * Uses the room's existing panel/text builders; no file I/O, scene sampling,
 * storage fields or new timers. SPDX-License-Identifier: MIT */
#ifndef LW_V51_COMPACT_WALL_CLOCK
#define LW_V51_COMPACT_WALL_CLOCK 1
#endif

#if LW_V51_COMPACT_WALL_CLOCK
LV_FONT_DECLARE(lw_font_44);

enum {
    WALL_X = 636, WALL_Y = 20, WALL_W = 130, WALL_H = 84,
    WALL_HIT_X = LW_V51_CLOCK_X, WALL_HIT_RIGHT = LW_V51_CLOCK_X + LW_V51_CLOCK_W
};
_Static_assert(WALL_X >= WALL_HIT_X && WALL_X + WALL_W <= WALL_HIT_RIGHT,
               "compact clock must remain inside the established clock hit area");
_Static_assert(WALL_Y + WALL_H + 21 < 158, "stale-time caption must also stay inside the hit area");

static void wall_clock_mount(void)
{
    /* The right-hand gap between the framed flowers and the lamp. The solid
     * inset keeps the digits legible in both sunlight and storm transitions. */
    lv_obj_t *casework = panel(room.container, WALL_X, WALL_Y, WALL_W, WALL_H,
                               0x955942, LV_OPA_COVER, 10);
    lv_obj_set_style_outline_width(casework, 1, 0);
    lv_obj_set_style_outline_color(casework, lv_color_hex(0x603b34), 0);
    lv_obj_set_style_shadow_width(casework, 3, 0);
    lv_obj_set_style_shadow_offset_x(casework, 2, 0);
    lv_obj_set_style_shadow_offset_y(casework, 3, 0);
    lv_obj_set_style_shadow_opa(casework, LV_OPA_30, 0);
    lv_obj_set_style_shadow_color(casework, lv_color_hex(0x482d31), 0);
    panel(casework, 7, 1, WALL_W - 14, 2, 0xf3be83, LV_OPA_COVER, 1);
    lv_obj_t *face = panel(casework, 4, 4, WALL_W - 8, WALL_H - 9, 0x283644, LV_OPA_COVER, 7);
    panel(face, 9, 47, WALL_W - 26, 1, 0x776251, LV_OPA_COVER, 0);
    room.fallback_time = text(face, "--:--", &lw_font_44, 0, -3, WALL_W - 8, 0xfff1d0);
    lv_obj_set_style_text_letter_space(room.fallback_time, -1, 0);
    lv_obj_set_style_text_align(room.fallback_time, LV_TEXT_ALIGN_CENTER, 0);
    room.date = text(face, "", &lw_font_device_18, 0, 51, WALL_W - 8, 0xffda98);
    lv_obj_set_style_text_letter_space(room.date, -1, 0);
    lv_obj_set_style_text_align(room.date, LV_TEXT_ALIGN_CENTER, 0);
}

static void wall_clock_date(const char *date)
{
    if (strcmp(lv_label_get_text(room.date), date) == 0) return;
    const int extra = strchr(date, '\n') ? 21 : 0;
    lv_obj_t *face = lv_obj_get_parent(room.date);
    lv_obj_set_height(lv_obj_get_parent(face), WALL_H + extra);
    lv_obj_set_height(face, WALL_H - 9 + extra);
    lv_obj_set_height(room.date, lv_font_get_line_height(&lw_font_device_18) + extra);
    lv_label_set_text(room.date, date);
}

static void wall_clock_finish(lw_v51_glass_style_t style)
{
    /* Compact mode has three face finishes, not a rescaled glass bitmap. */
    const uint32_t face = style == LW_V51_GLASS_FROSTED ? 0x385062 :
                          style == LW_V51_GLASS_SOFT ? 0x46373c : 0x283644;
    lv_obj_set_style_bg_color(lv_obj_get_parent(room.fallback_time), lv_color_hex(face), 0);
}
#endif

static void room_reminder_measure(unsigned i, const char *time)
{
    /* Reserve the rendered time first. Never ellipsize tomorrow's minute
     * just because an item title is long. Re-run only on changed rows. */
    const int right = TODO_W - 16 - 6;
    lv_point_t width = {0};
    if (time[0]) lv_text_get_size(&width, time, &lw_font_18, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int tail = time[0] ? width.x + 2 : 1;
    lv_obj_set_width(room.at[i], tail);
    lv_obj_set_x(room.at[i], right - tail);
    lv_obj_set_width(room.titles[i], right - tail - 29 - (time[0] ? 6 : 0));
}

/* Suppress only an exact redundant time+title, never a clock/storage warning,
 * a due-now notice, an undated item or an entry beyond the visible list. */
static bool room_reminder_repeated(const char *summary)
{
    const char *sep = strstr(summary, "  ");
    if (!sep) return false;
    size_t n = (size_t)(sep - summary);
    char stamp[sizeof(room.todos[0].time)];
    if (n == 0 || n >= sizeof(stamp)) return false;
    memcpy(stamp, summary, n);
    stamp[n] = '\0';
    if (n == 11 && stamp[2] == '-') stamp[2] = '/'; /* summary MM-DD vs row MM/DD */
    for (unsigned i = 0; i < room.todo_count; ++i) {
        if (!strcmp(room.todos[i].time, stamp) && !strcmp(room.todos[i].title, sep + 2)) return true;
    }
    return false;
}
