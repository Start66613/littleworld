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
    /* Keep the extra status line away from the upper-left lamp edge. */
    lv_obj_t *casework = lv_obj_get_parent(face);
    lv_obj_set_y(casework, extra ? WALL_Y - 13 : WALL_Y);
    lv_obj_set_height(casework, WALL_H + extra);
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

#include "src/misc/lv_text_private.h" /* Same UTF-8 iterator as the reminder IME. */

static int room_label_width(const char *value, const lv_font_t *font)
{
    lv_point_t size = {0};
    lv_text_get_size(&size, value, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

static bool room_visible_letter(const lv_font_t *font, uint32_t letter)
{
    lv_font_glyph_dsc_t glyph;
    return lv_font_get_glyph_dsc(font, &glyph, letter, 0) && !glyph.is_placeholder;
}

static bool room_title_fits(const char *title, const lv_font_t *font, int limit)
{
    /* Never replace characters supplied by ime.ttf with placeholder boxes. */
    if (room_label_width(title, font) > limit) return false;
    for (uint32_t at = 0; title[at];) {
        if (!room_visible_letter(font, lv_text_encoded_next(title, &at))) return false;
    }
    return true;
}

static bool room_open_punctuation(uint32_t cp)
{
    return cp == ' ' || cp == '(' || cp == '[' || cp == '{' ||
           cp == 0xff08 || cp == 0x3010 || cp == 0x300a || cp == 0x300c ||
           cp == 0x300e || cp == 0x2018 || cp == 0x201c;
}

static void room_title_layout(unsigned i, int limit)
{
    const char *title = room.todos[i].title;
    const lv_font_t *font = lw_v51_ime_display_font(title);
    char preview[sizeof(room.todos[i].title) + 3];
    if (!room_title_fits(title, font, limit)) {
        if (room_title_fits(title, &lw_font_device_18, limit)) {
            font = &lw_font_device_18;
        } else {
            /* Preserve normal size on a genuinely long title. Keep the
             * original model untouched, stop at complete UTF-8 characters,
             * and never leave an opening parenthesis against the dots. */
            const int available = limit - room_label_width("...", font);
            int width = 0;
            uint32_t end = 0;
            for (uint32_t at = 0; title[at];) {
                const uint32_t cp = lv_text_encoded_next(title, &at);
                if (!room_visible_letter(font, cp) ||
                    width + lv_font_get_glyph_width(font, cp, '.') > available) break;
                const uint32_t next = title[at] ? lv_text_encoded_next(title + at, NULL) : 0;
                width += lv_font_get_glyph_width(font, cp, next);
                if (!room_open_punctuation(cp)) end = at;
            }
            memcpy(preview, title, end);
            memcpy(preview + end, "...", 4);
            title = preview;
        }
    }
    lv_obj_t *label = room.titles[i];
    if (lv_obj_get_style_text_font(label, 0) != font) lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_y(label, font == &lw_font_device_18 ? 3 : 0);
    lv_obj_set_width(label, limit);
    label_text(label, title);
}

static void room_reminder_measure(unsigned i, const char *time)
{
    /* Reserve the rendered time first. Never ellipsize tomorrow's minute
     * just because an item title is long. Re-run only on changed rows. */
    const int right = TODO_W - 16 - 6;
    const int tail = time[0] ? room_label_width(time, &lw_font_18) + 2 : 1;
    lv_obj_set_width(room.at[i], tail);
    lv_obj_set_x(room.at[i], right - tail);
    room_title_layout(i, right - tail - 29 - (time[0] ? 6 : 0));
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
