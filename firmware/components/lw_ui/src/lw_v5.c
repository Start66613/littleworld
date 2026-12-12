/* Little World Anniversary Edition LVGL application. SPDX-License-Identifier: MIT */
#include "lw_v5.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lw/lw_platform.h"
#include "lw/lw_state.h"
#include "lw_content.h"
#include "lw_sfx.h"
#include "lw_path.h"
#include "lw_environment.h"
#include "lw_weather.h"
#include "lw_ui_clock.h"
#include "lw_v5_photo.h"
#include "lw_v5_reminders_ui.h"
#include "lw_v51_controls.h"
#include "lw_v51_courtyard.h"
#include "lw_v51_gift.h"
#include "lw_v51_ime.h"
#include "lw_v51_motion.h"
#include "lw_v51_room.h"
#include "lw_v6_runtime.h"
#include "lw_v52_weather_icons.h"
#include "lw_v52_wardrobe.h"
#include "lw_v52_scene_audio.h"
#include "lw_v52_duo_life.h"
#include "lw_v52_resident_brain.h"
#include "lw_v52_resident_link.h"

LV_FONT_DECLARE(lw_font_18);
LV_FONT_DECLARE(lw_font_22);
LV_FONT_DECLARE(lw_font_28);
LV_FONT_DECLARE(lw_font_44);
LV_FONT_DECLARE(lw_font_88);
LV_FONT_DECLARE(lw_font_device_18);
LV_FONT_DECLARE(lw_font_device_22);

#define ARRAY_COUNT(array) (sizeof(array) / sizeof((array)[0]))

enum { WIDTH = 1024, HEIGHT = 600, PHOTO_SECONDS_DEFAULT = 15, NIGHT_END = 7 * 60 };
enum { PAPER = 0xf7f2e9, SHEET = 0xfffaf1, MAT = 0xece2d6, PETAL = 0xeee1d9,
       INK = 0x302923, SOFT = 0x6f5f53, LINE = 0xddd3c5, ROSE = 0x90584a,
       DARK = 0x1e1b1a, DARK_PANEL = 0x312a28, GLOW = 0xc9a895, NIGHT_TEXT = 0xaf9689 };

typedef struct {
    lw_date_t anniversary;
    unsigned interval;
    unsigned night_start;
    bool night_auto;
    bool night_photo;
} preferences_t;

typedef enum { EDIT_TIME, EDIT_ANNIVERSARY, EDIT_INTERVAL, EDIT_NIGHT } edit_kind_t;

static struct {
    lv_obj_t *root, *page, *overlay, *blank, *letter_music, *controls[LW_V5_CONTROL_COUNT];
    lv_obj_t *sheet, *sheet_trigger, *retiring_sheet, *retiring_surface, *retiring_trigger;
    lv_obj_t *viewer_info;
    bool viewer_bar_open;
    lv_point_t sheet_origin;
    lv_obj_t *weather_summary, *weather_detail, *weather_error;
    lv_obj_t *clock_summary, *backup_detail, *backup_report;
    lv_obj_t *backup_summary, *backup_track, *backup_knob;
    bool backup_request_rejected;
    unsigned weather_choice, more_flags;
    lv_obj_t *more_error;
    lw_v52_life_t life; /* V5.2 paired artwork can still converse in the absence of resident packs. */
    lw_resident_brain_t resident_brain;
    lv_obj_t *life_bubble, *life_line, *life_speech_panel, *life_speech_dot[2];
    lv_obj_t *life_rows[4], *life_dates[4], *life_page_number;
    unsigned life_page, life_diary_actor;
    unsigned life_last_speaker;
    char life_last_line[160];
    uint32_t life_day, life_dialogue_offered, life_link_started, life_link_wardrobe_due;
    lw_resident_link_request_t life_link_pending;
    unsigned life_link_actor;
    bool life_link_waiting;
    lv_obj_t *life_diary_title;
    lv_obj_t *photo, *caption, *photo_detail, *album_list, *letter_scroll, *viewer_bar;
    lv_obj_t *time, *date, *status, *anniversary, *next, *slider_values[2];
    lv_timer_t *timer;
    lw_system_t *system;
    const char *resource_root;
    lw_v51_services_t services;
    bool home_mode, room_mounted, courtyard_available, music_playing, manual_music, music_disabled, lamp_warm;
    lw_v5_page_t current, viewer_return, courtyard_return;
    preferences_t prefs;
    uint32_t last_switch;
    bool paused, night_override, auto_entered;
#if LV_USE_FS_MEMFS
    lv_font_t *content_font;
#endif
} ui;

static const unsigned intervals[] = {5, 10, 15, 30, 60, 120, 300};
static const char *const weekdays[] = {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"};

static void paint_page(lw_v5_page_t page);
static void refresh_data(void);
static void paint_settings(void);
static void open_editor(lv_event_t *event);
static void open_weather(lv_event_t *event);
static void open_more_settings(lv_event_t *event);
static void open_wifi_backup(lv_event_t *event);
static void switch_wifi_backup(lv_event_t *event);
static void sync_weather(uint32_t seconds);
static void sync_persistence(void);
static void change_backlight(bool night);
static void update_room_music(void);
static void toggle_room_music(void);
static void update_room(bool rotate);

static bool dim_backlight(lw_v5_page_t page)
{
    return page == LW_V5_NIGHT || (page == LW_V5_COURTYARD && ui.courtyard_return == LW_V5_NIGHT);
}

static uint32_t le32(const unsigned char *data)
{
    return data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static bool store_blob(const char *key, const void *bytes, size_t length)
{
    const lw_platform_t *platform = lw_platform_get();
    return platform != NULL && platform->storage_write != NULL &&
           platform->storage_write(key, bytes, length);
}

static bool read_blob(const char *key, void *bytes, size_t length)
{
    const lw_platform_t *platform = lw_platform_get();
    size_t actual = length;
    return platform != NULL && platform->storage_read != NULL &&
           platform->storage_read(key, bytes, &actual) && actual == length;
}

/* Independent, versioned preferences: 0 = automatic; 1..5 = fixed art.
 * No city, network identifier, or credentials are stored here. */
static bool store_weather(unsigned choice)
{
    unsigned char data[8] = {'L', 'W', 1, (unsigned char)choice};
    const uint32_t crc = lw_crc32(data, 4);
    for (unsigned i = 0; i < 4; ++i) data[4 + i] = (unsigned char)(crc >> (i * 8));
    return store_blob("lwweather", data, sizeof(data));
}

enum { WEATHER_SNOW_CHOICE = LW_ENV_ART_COUNT + 1 };

static unsigned load_weather(void)
{
    unsigned char data[8];
    if (read_blob("lwweather", data, sizeof(data)) && data[0] == 'L' && data[1] == 'W' &&
        data[2] == 1 && data[3] <= WEATHER_SNOW_CHOICE && lw_crc32(data, 4) == le32(data + 4))
        return data[3];
    return 1; /* clear; IP lookup is opt-in */
}

/* Independent NVS preference record. Existing installs retain the former defaults.
 * Flags are opt-outs except for the optional Fahrenheit display. */
enum {
    MORE_REDUCED = 1, MORE_MUTE_YARD = 2, MORE_NO_AUTOMUSIC = 4, MORE_FAHRENHEIT = 8,
    MORE_FLAGS_MASK = 15
};

static unsigned load_more_flags(void)
{
    unsigned char data[8];
    if (read_blob("lwmore", data, sizeof(data)) && data[0] == 'L' && data[1] == 'M' &&
        data[2] == 1 && data[3] <= MORE_FLAGS_MASK && lw_crc32(data, 4) == le32(data + 4))
        return data[3];
    return 0;
}

static bool save_more_flags(unsigned flags)
{
    unsigned char data[8] = {'L', 'M', 1, (unsigned char)flags};
    const uint32_t crc = lw_crc32(data, 4);
    for (unsigned i = 0; i < 4; ++i) data[4 + i] = (unsigned char)(crc >> (i * 8));
    return store_blob("lwmore", data, sizeof(data));
}

static bool save_preferences(preferences_t prefs)
{
    unsigned char data[20] = {'L', 'W', 'V', '5', 1,
        (unsigned char)(prefs.night_auto | (prefs.night_photo << 1)),
        (unsigned char)prefs.interval, (unsigned char)(prefs.interval >> 8),
        (unsigned char)prefs.anniversary.year, (unsigned char)(prefs.anniversary.year >> 8),
        (unsigned char)prefs.anniversary.month, (unsigned char)prefs.anniversary.day,
        (unsigned char)prefs.night_start, (unsigned char)(prefs.night_start >> 8)};
    const uint32_t crc = lw_crc32(data, 16);
    for (unsigned i = 0; i < 4; ++i) data[16 + i] = (unsigned char)(crc >> (i * 8));
    if (!store_blob("lwv5prefs", data, sizeof(data))) return false;
    ui.prefs = prefs;
    return true;
}

static void load_preferences(void)
{
    unsigned char data[20];
    ui.prefs = (preferences_t){.interval = PHOTO_SECONDS_DEFAULT, .night_start = 22 * 60};
    const lw_content_home_t *home = &lw_content_get()->home;
    if (ui.home_mode && home->configured) {
        ui.prefs.interval = home->slideshow_interval;
        ui.prefs.night_start = home->night_start;
        ui.prefs.night_auto = home->night_auto;
        ui.prefs.night_photo = home->night_photo;
    }
    if (!read_blob("lwv5prefs", data, sizeof(data)) || memcmp(data, "LWV5\1", 5) != 0 ||
        data[5] > 3 || lw_crc32(data, 16) != le32(data + 16)) return;
    const unsigned interval = data[6] | ((unsigned)data[7] << 8);
    const unsigned night = data[12] | ((unsigned)data[13] << 8);
    const lw_date_t date = {data[8] | (data[9] << 8), data[10], data[11]};
    if (interval < intervals[0] || interval > intervals[6] || night >= 24 * 60) return;
    if (lw_date_valid(date)) ui.prefs.anniversary = date;
    ui.prefs.interval = interval;
    ui.prefs.night_start = night;
    ui.prefs.night_auto = (data[5] & 1) != 0;
    ui.prefs.night_photo = (data[5] & 2) != 0;
}

static lw_date_t anniversary_date(void)
{
    return lw_date_valid(ui.prefs.anniversary) ? ui.prefs.anniversary : lw_content_get()->anniversary;
}

lw_date_t lw_v5_anniversary_start(void) { return anniversary_date(); }

const char *lw_v5_resource_root(void)
{
    return ui.resource_root;
}

const lv_font_t *lw_v5_body_font(void)
{
#if LV_USE_FS_MEMFS
    if (ui.content_font != NULL) return ui.content_font;
#endif
    return &lw_font_22;
}

#if LV_USE_FS_MEMFS
static unsigned le16(const unsigned char *data)
{
    return data[0] | ((unsigned)data[1] << 8);
}

static unsigned read_bits(const unsigned char *data, unsigned bit, unsigned count)
{
    unsigned value = 0;
    for (unsigned i = bit; i < bit + count; ++i) value = (value << 1) | (data[i / 8] >> (7 - i % 8) & 1u);
    return value;
}

/* Accept the bounded, uncompressed lv_font_conv subset written by Studio.
 * Check the section sizes, map indices and glyph extents before resizing or
 * allocating from any external offsets in the LVGL loader. */
static bool font_valid(const unsigned char *data, size_t length)
{
    const char *const tags[] = {"head", "cmap", "loca", "glyf"};
    const unsigned minimums[] = {48, 12, 12, 8};
    const unsigned char *table[4];
    unsigned size[4];
    for (unsigned i = 0; i < ARRAY_COUNT(tags); ++i) {
        if (length < minimums[i] || memcmp(data + 4, tags[i], 4) != 0) return false;
        size[i] = le32(data);
        if (size[i] < minimums[i] || size[i] > length) return false;
        table[i] = data;
        data += size[i];
        length -= size[i];
    }
    const unsigned char *head = table[0];
    const int descent = (int16_t)le16(head + 18);
    if (length != 0 || size[0] != 48 || le32(head + 8) != 1 || le16(head + 12) != 3 ||
        le16(head + 14) != 22 || le16(head + 16) > 64 || descent < -64 || descent > 0 ||
        head[34] > 1 || head[35] > 1 || head[36] > 1 || head[37] != 2 ||
        head[38] == 0 || head[38] > 8 || head[39] == 0 || head[39] > 8 ||
        head[40] > 12 || head[41] != 0 || head[42] != 0) return false;

    const unsigned char *cmap = table[1], *loca = table[2], *glyf = table[3];
    const unsigned maps = le32(cmap + 8), glyphs = le32(loca + 8);
    const unsigned offset_bytes = head[34] ? 4 : 2;
    if (maps == 0 || maps > 511 || maps > (size[1] - 12) / 16 ||
        glyphs < 2 || glyphs > 8192 || glyphs > (size[2] - 12) / offset_bytes) return false;
    for (unsigned i = 0; i < maps; ++i) {
        const unsigned char *map = cmap + 12 + i * 16;
        const unsigned offset = le32(map), range = le16(map + 8);
        const unsigned first = le16(map + 10), entries = le16(map + 12), format = map[14];
        if (range == 0 || first >= glyphs || format > 3 || offset > size[1] ||
            (format != LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY && offset < 12 + maps * 16)) return false;
        if (format == LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY) {
            if (range > glyphs - first) return false;
        } else if (format == LV_FONT_FMT_TXT_CMAP_FORMAT0_FULL) {
            if (range != entries || entries > size[1] - offset) return false;
            for (unsigned j = 0; j < entries; ++j) if (cmap[offset + j] >= glyphs - first) return false;
        } else {
            const bool with_glyph_ids = format == LV_FONT_FMT_TXT_CMAP_SPARSE_FULL;
            if (entries == 0 || entries > (size[1] - offset) / (with_glyph_ids ? 4 : 2)) return false;
            for (unsigned j = 0; j < entries; ++j) {
                const unsigned code = le16(cmap + offset + j * 2);
                const unsigned glyph = with_glyph_ids ? le16(cmap + offset + (entries + j) * 2) : j;
                if (code >= range || glyph >= glyphs - first) return false;
            }
        }
    }

    const unsigned dimension_bit = head[40] + 2u * head[38];
    const unsigned header_bits = dimension_bit + 2u * head[39];
    for (unsigned i = 0; i < glyphs; ++i) {
        const unsigned char *index = loca + 12 + i * offset_bytes;
        const unsigned offset = offset_bytes == 2 ? le16(index) : le32(index);
        const unsigned char *next_index = index + offset_bytes;
        const unsigned next = i + 1 == glyphs ? size[3] : offset_bytes == 2 ? le16(next_index) : le32(next_index);
        if (offset < 8 || next > size[3] || offset > next || (i != 0 && offset == next) ||
            header_bits > (size[3] - offset) * 8u) return false;
        if (i == 0) continue;
        const unsigned width = read_bits(glyf + offset, dimension_bit, head[39]);
        const unsigned height = read_bits(glyf + offset, dimension_bit + head[39], head[39]);
        if (width > 64 || height > 64 || header_bits + width * height * 2 > (next - offset) * 8u) return false;
    }
    return true;
}
#endif

static void load_content_font(const char *root)
{
#if LV_USE_FS_MEMFS
    char path[416];
    if (!lw_path_join(path, sizeof(path), root, "content-font.bin")) return;
    FILE *file = fopen(path, "rb");
    if (file == NULL) return;
    long length = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    if (length < 48 || length > 512 * 1024 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return;
    }
    unsigned char *data = malloc((size_t)length);
    if (data != NULL && fread(data, 1, (size_t)length, file) == (size_t)length && font_valid(data, (size_t)length)) {
        ui.content_font = lv_binfont_create_from_buffer(data, (uint32_t)length);
        if (ui.content_font != NULL) ui.content_font->fallback = &lw_font_22;
    }
    free(data);
    fclose(file);
#else
    (void)root;
#endif
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, w, h);
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(object, radius, 0);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return object;
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                       int x, int y, int width, uint32_t color)
{
    lv_obj_t *object = lv_label_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_style_text_font(object, font, 0);
    lv_obj_set_style_text_color(object, lv_color_hex(color), 0);
    lv_label_set_text(object, text);
    lv_obj_set_width(object, width > 0 ? width : LV_SIZE_CONTENT);
    lv_obj_set_pos(object, x, y);
    return object;
}

static lv_obj_t *center_label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                              int x, int y, int width, uint32_t color)
{
    lv_obj_t *object = label(parent, text, font, x, y, width, color);
    lv_obj_set_style_text_align(object, LV_TEXT_ALIGN_CENTER, 0);
    return object;
}

static void update_label(lv_obj_t *object, const char *text)
{
    if (object != NULL && strcmp(lv_label_get_text(object), text) != 0) {
        lv_label_set_text(object, text);
    }
}

static void button_press(lv_obj_t *object, lv_event_cb_t callback, intptr_t action)
{
    lv_obj_add_flag(object, LV_OBJ_FLAG_CLICKABLE);
    if (callback != NULL) lv_obj_add_event_cb(object, callback, LV_EVENT_CLICKED, (void *)action);
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, int x, int y, int width, int height,
                        uint32_t surface, uint32_t text_color, lv_event_cb_t callback, intptr_t action)
{
    lv_obj_t *object = box(parent, x, y, width, height, surface, 8);
    lv_obj_set_style_bg_color(object, lv_color_hex(surface == PAPER ? MAT : PETAL), LV_STATE_PRESSED);
    if (surface == DARK_PANEL || surface == ROSE) lv_obj_set_style_bg_opa(object, LV_OPA_70, LV_STATE_PRESSED);
    if (ui.home_mode) lw_v51_motion_press(object);
    lv_obj_t *title = center_label(object, text, &lw_font_22, 0, 0, width, text_color);
    lv_obj_center(title);
    button_press(object, callback, action);
    return object;
}

static void update_button(lv_obj_t *object, const char *text)
{
    if (object != NULL) update_label(lv_obj_get_child(object, 0), text);
}

typedef enum { ICON_PHOTO, ICON_LETTER, ICON_BELL, ICON_SETTINGS, ICON_MOON } icon_t;

static void stroke(lv_obj_t *parent, const lv_point_precise_t *points, uint16_t length,
                   int x, int y, uint32_t color)
{
    lv_obj_t *object = lv_line_create(parent);
    lv_obj_remove_style_all(object);
    lv_line_set_points(object, points, length);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_style_line_width(object, 2, 0);
    lv_obj_set_style_line_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_line_rounded(object, true, 0);
}

#define STROKE(parent, path, x, y, color) stroke(parent, path, ARRAY_COUNT(path), x, y, color)

static void icon(lv_obj_t *parent, icon_t which, int x, int y, uint32_t color)
{
    static const lv_point_precise_t frame[] = {{2, 4}, {25, 4}, {25, 21}, {2, 21}, {2, 4}};
    static const lv_point_precise_t mountains[] = {{4, 17}, {10, 12}, {14, 16}, {18, 13}, {23, 17}};
    static const lv_point_precise_t envelope[] = {{3, 5}, {13, 13}, {24, 5}};
    static const lv_point_precise_t bell[] = {{3, 19}, {6, 16}, {6, 10}, {7, 6}, {11, 3},
        {16, 3}, {20, 6}, {21, 10}, {21, 16}, {24, 19}, {3, 19}};
    static const lv_point_precise_t clapper[] = {{11, 23}, {16, 23}};
    static const lv_point_precise_t sliders[] = {{3, 6}, {24, 6}, {24, 12}, {3, 12}, {3, 18}, {24, 18}};
    static const lv_point_precise_t moon[] = {{20, 5}, {15, 3}, {9, 4}, {5, 8}, {4, 13}, {6, 18},
        {11, 21}, {17, 20}, {22, 16}, {17, 16}, {13, 13}, {13, 9}, {15, 6}, {20, 5}};

    switch (which) {
    case ICON_PHOTO: STROKE(parent, frame, x, y, color); STROKE(parent, mountains, x, y, color); break;
    case ICON_LETTER: STROKE(parent, frame, x, y, color); STROKE(parent, envelope, x, y, color); break;
    case ICON_BELL: STROKE(parent, bell, x, y, color); STROKE(parent, clapper, x, y, color); break;
    case ICON_SETTINGS:
        STROKE(parent, sliders, x, y, color);
        for (int i = 0; i < 3; ++i) {
            box(parent, x + 7 + i * 4, y + 3 + i * 6, 4, 6, color, 1);
        }
        break;
    case ICON_MOON: STROKE(parent, moon, x, y, color); break;
    }
}

static void show_event(lv_event_t *event)
{
    const lw_v5_page_t target = (lw_v5_page_t)(intptr_t)lv_event_get_user_data(event);
    if (ui.home_mode && ui.current == LW_V5_LETTER && target == LW_V5_HOME &&
        lw_v51_gift_return_from_letter()) {
        update_room_music();
        return;
    }
    lw_v5_show(target);
}

static void open_reminders(lv_event_t *event)
{
    (void)event;
    lw_v5_reminders_open();
}

static void page_head(const char *title)
{
    ui.controls[LW_V5_BACK] = button(ui.page, "返回", 28, 22, 96, 50,
                                    PAPER, SOFT, show_event, LW_V5_HOME);
    lv_obj_t *heading = label(ui.page, title, &lw_font_28, 146, 32, 600, INK);
    lv_obj_t *rule = box(ui.page, 40, 86, 944, 1, LINE, 0);
    if (ui.home_mode) {
        lw_v51_motion_enter(heading, LW_V51_MOTION_X, 17, 140);
        lw_v51_motion_enter(ui.controls[LW_V5_BACK], LW_V51_MOTION_X, -12, 130);
        /* The rule draws itself across the page. A one-pixel bar costs a few
         * thousand pixels per step, which is why the page body cannot do this
         * but the line under its title can. */
        lw_v51_motion_grow(rule, 944, 190);
    }
}

static lv_obj_t *nav(const char *text, icon_t which, int x,
                     lv_event_cb_t action, intptr_t value)
{
    lv_obj_t *object = box(ui.page, x, 479, 86, 76, PAPER, 8);
    lv_obj_set_style_bg_color(object, lv_color_hex(MAT), LV_STATE_PRESSED);
    icon(object, which, 29, 9, ROSE);
    center_label(object, text, &lw_font_18, 0, 42, 86, INK);
    button_press(object, action, value);
    return object;
}

static void placeholder(lv_obj_t *parent, int w, int h, bool dark, const char *hint)
{
    const uint32_t ink = dark ? NIGHT_TEXT : SOFT;
    icon(parent, ICON_PHOTO, (w - 27) / 2, h / 2 - 50, ink);
    center_label(parent, hint, &lw_font_28, 0, h / 2 - 12, w, ink);
    if (!dark && lw_v5_photos_count() == 0) {
        center_label(parent, "导入照片后会显示在这里", &lw_font_18, 0, h / 2 + 30, w, SOFT);
    }
}

static uint32_t photo_zoom(const lv_image_dsc_t *image, unsigned w, unsigned h)
{
    const uint32_t horizontal = w * LV_SCALE_NONE / image->header.w;
    const uint32_t vertical = h * LV_SCALE_NONE / image->header.h;
    /* A nearly square landscape fills the desk mat. Portraits, panoramas and
     * the two viewing pages keep their full composition. */
    const bool fill = ui.current == LW_V5_HOME && image->header.w >= image->header.h &&
                      2u * image->header.w <= 3u * image->header.h;
    const uint32_t smaller = horizontal < vertical ? horizontal : vertical;
    const uint32_t larger = horizontal > vertical ? horizontal : vertical;
    const uint32_t scale = fill ? larger : smaller;
    return scale > 2 * LV_SCALE_NONE ? 2 * LV_SCALE_NONE : scale;
}

static void paint_photo(void)
{
    if (ui.photo == NULL) return;
    const int w = lv_obj_get_style_width(ui.photo, 0);
    const int h = lv_obj_get_style_height(ui.photo, 0);
    const lv_image_dsc_t *data = lw_v5_photos_image();
    if (data != NULL) {
        lv_obj_t *image = lv_image_create(ui.photo);
        lv_image_set_src(image, data);
        lv_image_set_scale(image, photo_zoom(data, (unsigned)w, (unsigned)h));
        lv_obj_center(image);
        if (ui.current == LW_V5_NIGHT) lv_obj_set_style_image_opa(image, LV_OPA_40, 0);
    } else {
        placeholder(ui.photo, w, h, ui.current == LW_V5_NIGHT || ui.current == LW_V5_FULLSCREEN,
                    lw_v5_photos_count() ? "照片无法读取" : "还没有照片");
    }
    const char *title = lw_v5_photos_title(lw_v5_photos_index());
    char caption[176];
    if (data != NULL && title != NULL) {
        snprintf(caption, sizeof(caption), "%s    %u / %u", title,
                 lw_v5_photos_index() + 1, lw_v5_photos_count());
    } else {
        caption[0] = '\0';
    }
    update_label(ui.caption, caption);
    if (ui.photo_detail != NULL) {
        const lw_content_t *content = lw_content_get();
        char detail[768] = "";
        if (data != NULL && lw_v5_photos_index() < content->photo_count) {
            const lw_content_photo_t *photo = &content->photos[lw_v5_photos_index()];
            const lw_date_t date = photo->date;
            const char *description = photo->description != NULL ? photo->description : "";
            int length;
            if (lw_date_valid(date)) {
                length = snprintf(detail, sizeof(detail), "%04d.%02d.%02d    %s",
                                  date.year, date.month, date.day, description);
            } else {
                length = snprintf(detail, sizeof(detail), "%s", description);
            }
            if (length >= (int)sizeof(detail)) {
                size_t end = sizeof(detail) - 2;
                while (end != 0 && ((unsigned char)detail[end] & 0xc0) == 0x80) --end;
                detail[end] = '\0';
            }
        }
        update_label(ui.photo_detail, detail);
    }
    if (ui.album_list != NULL) {
        const unsigned count = lv_obj_get_child_count(ui.album_list);
        for (unsigned i = 0; i < count; ++i) {
            lv_obj_t *row = lv_obj_get_child(ui.album_list, (int32_t)i);
            const bool selected = i == lw_v5_photos_index();
            lv_obj_set_style_bg_color(row, lv_color_hex(selected ? PETAL : PAPER), 0);
            if (selected) lv_obj_scroll_to_view(row, LV_ANIM_OFF);
        }
    }
}

static void photo_step(int direction)
{
    if (ui.photo == NULL || lw_v5_photos_count() == 0) return;
    lv_obj_clean(ui.photo);
    (void)lw_v5_photos_step(direction);
    paint_photo();
    if (ui.home_mode && ui.caption != NULL &&
        !lv_obj_has_flag(lv_obj_get_parent(ui.caption), LV_OBJ_FLAG_HIDDEN)) {
        lw_v51_motion_enter(ui.caption, LW_V51_MOTION_X, direction > 0 ? 9 : -9, 105);
    }
    ui.last_switch = lv_tick_get();
}

static void step_event(lv_event_t *event)
{
    photo_step((int)(intptr_t)lv_event_get_user_data(event));
}

static void select_photo(lv_event_t *event)
{
    if (ui.photo == NULL) return;
    lv_obj_clean(ui.photo);
    (void)lw_v5_photos_select((unsigned)(uintptr_t)lv_event_get_user_data(event));
    paint_photo();
}

static void pause_event(lv_event_t *event)
{
    (void)event;
    ui.paused = !ui.paused;
    ui.last_switch = lv_tick_get();
    update_button(ui.controls[LW_V5_PAUSE], ui.paused ? "播放" : "暂停");
}

static void gesture_event(lv_event_t *event)
{
    (void)event;
    lv_indev_t *input = lv_indev_active();
    if (input == NULL) return;
    const lv_dir_t direction = lv_indev_get_gesture_dir(input);
    if (direction != LV_DIR_LEFT && direction != LV_DIR_RIGHT) return;
    /* A recognized swipe still emits a click when released by default. */
    lv_indev_wait_release(input);
    photo_step(direction == LV_DIR_LEFT ? 1 : -1);
}

static void viewer_visibility(bool show)
{
    if (ui.home_mode) {
        if (ui.viewer_bar_open == show) return;
        ui.viewer_bar_open = show;
        const lw_v5_control_t ids[] = {LW_V5_BACK, LW_V5_PREVIOUS, LW_V5_PAUSE, LW_V5_NEXT};
        for (unsigned i = 0; i < ARRAY_COUNT(ids); ++i) {
            lv_obj_t *control = ui.controls[ids[i]];
            if (control) {
                if (show) lv_obj_add_flag(control, LV_OBJ_FLAG_CLICKABLE);
                else lv_obj_remove_flag(control, LV_OBJ_FLAG_CLICKABLE);
            }
        }
        if (ui.viewer_info) {
            if (show) lv_obj_add_flag(ui.viewer_info, LV_OBJ_FLAG_CLICKABLE);
            else lv_obj_remove_flag(ui.viewer_info, LV_OBJ_FLAG_CLICKABLE);
        }
        /* Reversing the strip doesn't rebuild, rescale or reread the photo. */
        lw_v51_motion_strip(ui.viewer_bar, show, 34);
        return;
    }
    if (show) lv_obj_remove_flag(ui.viewer_bar, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(ui.viewer_bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_height(ui.photo, show ? HEIGHT - 68 : HEIGHT);
    lv_obj_clean(ui.photo);
    paint_photo();
}

static void viewer_tap(lv_event_t *event)
{
    (void)event;
    viewer_visibility(ui.home_mode ? !ui.viewer_bar_open : lv_obj_has_flag(ui.viewer_bar, LV_OBJ_FLAG_HIDDEN));
}

static void retired_sheet_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) == ui.retiring_sheet)
        ui.retiring_sheet = ui.retiring_surface = ui.retiring_trigger = NULL;
}

static void enter_sheet(lv_obj_t *sheet, lv_event_t *event)
{
    ui.sheet = sheet;
    if (!ui.home_mode) return;
    lv_obj_t *trigger = event ? lv_event_get_target_obj(event) : NULL;
    ui.sheet_trigger = trigger;
    ui.sheet_origin = lw_v51_motion_origin(sheet, trigger, (lv_point_t){.x = 0, .y = 21});
    /* Detail forms present above their source; preserve the source's left
     * or right hint, but let vertical travel read as a temporary sheet. */
    if (ui.sheet_origin.y < 16) ui.sheet_origin.y = 16;
    lv_point_t from = ui.sheet_origin;
    if (ui.retiring_sheet) {
        if (trigger && trigger == ui.retiring_trigger && ui.retiring_surface) {
            from.x = lv_obj_get_style_translate_x(ui.retiring_surface, 0);
            from.y = lv_obj_get_style_translate_y(ui.retiring_surface, 0);
        }
        lv_obj_delete(ui.retiring_sheet);
    }
    lw_v51_motion_sheet_open(sheet, from);
}

static void dismiss_sheet(void)
{
    lv_obj_t *overlay = ui.overlay;
    lv_obj_t *sheet = ui.sheet;
    lv_obj_t *trigger = ui.sheet_trigger;
    ui.overlay = ui.sheet = ui.sheet_trigger = NULL;
    if (!overlay) return;
    if (!ui.home_mode || !sheet) {
        lv_obj_delete(overlay);
        return;
    }
    if (ui.retiring_sheet) lv_obj_delete(ui.retiring_sheet);
    ui.retiring_sheet = overlay;
    ui.retiring_surface = sheet;
    ui.retiring_trigger = trigger;
    lv_obj_add_event_cb(overlay, retired_sheet_deleted, LV_EVENT_DELETE, NULL);
    lw_v51_motion_sheet_close(overlay, sheet, ui.sheet_origin);
}

static void close_photo_details(lv_event_t *event)
{
    (void)event;
    if (ui.overlay == NULL) return;
    dismiss_sheet();
    viewer_visibility(true);
    ui.last_switch = lv_tick_get();
}

static void open_photo_details(lv_event_t *event)
{
    const unsigned index = lw_v5_photos_index();
    const lw_content_t *content = lw_content_get();
    if (ui.overlay != NULL || index >= content->photo_count) return;
    const lw_content_photo_t *photo = &content->photos[index];
    viewer_visibility(false);
    ui.overlay = box(ui.page, 0, 0, WIDTH, HEIGHT, DARK, 0);
    lv_obj_set_style_bg_opa(ui.overlay, LV_OPA_70, 0);
    button_press(ui.overlay, close_photo_details, 0);
    lv_obj_t *sheet = box(ui.overlay, 182, 143, 660, 314, SHEET, 12);
    lv_obj_add_flag(sheet, LV_OBJ_FLAG_CLICKABLE);
    label(sheet, photo->title, lw_v5_body_font(), 32, 25, 458, INK);
    button(sheet, "关闭", 531, 15, 100, 46, PAPER, ROSE, close_photo_details, 0);
    if (lw_date_valid(photo->date)) {
        char date[32];
        snprintf(date, sizeof(date), "%04d.%02d.%02d",
                 photo->date.year, photo->date.month, photo->date.day);
        label(sheet, date, &lw_font_18, 32, 65, 452, SOFT);
    }
    lv_obj_t *reading = box(sheet, 32, 106, 596, 171, SHEET, 0);
    lv_obj_add_flag(reading, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(reading, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(reading, LV_SCROLLBAR_MODE_AUTO);
    const char *story = photo->description;
    label(reading, story != NULL && story[0] ? story : "这张照片还没有说明。",
          lw_v5_body_font(), 0, 0, 578, INK);
    enter_sheet(sheet, event);
}

static void paint_home(void)
{
    box(ui.page, 24, 22, 572, 556, SHEET, 3);
    ui.photo = box(ui.page, 34, 32, 552, 503, MAT, 2);
    ui.controls[LW_V5_PHOTO] = ui.photo;
    button_press(ui.photo, show_event, LW_V5_FULLSCREEN);
    lv_obj_remove_flag(ui.photo, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(ui.photo, gesture_event, LV_EVENT_GESTURE, NULL);
    ui.caption = label(ui.page, "", lw_v5_body_font(), 42, 546, 258, INK);
    lv_label_set_long_mode(ui.caption, LV_LABEL_LONG_MODE_DOTS);
    if (lw_v5_photos_count() > 0) {
        ui.controls[LW_V5_PREVIOUS] = button(ui.page, "上一张", 319, 535, 78, 43, SHEET, SOFT, step_event, -1);
        ui.controls[LW_V5_PAUSE] = button(ui.page, ui.paused ? "播放" : "暂停", 403, 535, 90, 43,
                                          SHEET, ROSE, pause_event, 0);
        ui.controls[LW_V5_NEXT] = button(ui.page, "下一张", 498, 535, 78, 43, SHEET, SOFT, step_event, 1);
        (void)lw_v5_photos_load();
    }
    paint_photo();

    ui.date = label(ui.page, "", &lw_font_22, 624, 75, 353, SOFT);
    ui.time = label(ui.page, "", &lw_font_88, 614, 118, 370, INK);
    lv_obj_set_style_text_letter_space(ui.time, 3, 0);
    ui.status = label(ui.page, "", &lw_font_18, 624, 229, 347, SOFT);
    ui.controls[LW_V5_OPEN_NIGHT] = box(ui.page, 930, 35, 54, 52, PAPER, 8);
    icon(ui.controls[LW_V5_OPEN_NIGHT], ICON_MOON, 13, 14, ROSE);
    button_press(ui.controls[LW_V5_OPEN_NIGHT], show_event, LW_V5_NIGHT);

    box(ui.page, 624, 271, 352, 1, LINE, 0);
    ui.anniversary = label(ui.page, "", &lw_font_28, 624, 300, 353, ROSE);
    icon(ui.page, ICON_BELL, 624, 367, SOFT);
    ui.next = label(ui.page, "", lw_v5_body_font(), 662, 365, 312, INK);
    lv_label_set_long_mode(ui.next, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_height(ui.next, 56);
    box(ui.page, 624, 451, 352, 1, LINE, 0);

    ui.controls[LW_V5_OPEN_ALBUM] = nav("相册", ICON_PHOTO, 620, show_event, LW_V5_ALBUM);
    ui.controls[LW_V5_OPEN_LETTER] = nav("情书", ICON_LETTER, 710, show_event, LW_V5_LETTER);
    ui.controls[LW_V5_OPEN_REMINDERS] = nav("提醒", ICON_BELL, 800, open_reminders, 0);
    ui.controls[LW_V5_OPEN_SETTINGS] = nav("设置", ICON_SETTINGS, 890, show_event, LW_V5_SETTINGS);
}

static void paint_album(void)
{
    page_head("相册");
    ui.photo = box(ui.page, 40, 109, 620, 398, MAT, 3);
    ui.controls[LW_V5_PHOTO] = ui.photo;
    button_press(ui.photo, show_event, LW_V5_FULLSCREEN);
    lv_obj_remove_flag(ui.photo, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(ui.photo, gesture_event, LV_EVENT_GESTURE, NULL);
    ui.caption = label(ui.page, "", lw_v5_body_font(), 44, 529, 340, INK);
    lv_label_set_long_mode(ui.caption, LV_LABEL_LONG_MODE_DOTS);
    const unsigned count = lw_v5_photos_count();
    if (count != 0) {
        ui.controls[LW_V5_PREVIOUS] = button(ui.page, "上一张", 386, 517, 98, 52, PAPER, SOFT, step_event, -1);
        ui.controls[LW_V5_NEXT] = button(ui.page, "下一张", 486, 517, 98, 52, PAPER, SOFT, step_event, 1);
        button(ui.page, "全屏", 586, 517, 74, 52, PAPER, ROSE, show_event, LW_V5_FULLSCREEN);
        lv_obj_t *list = ui.album_list = box(ui.page, 687, 104, 297, 459, PAPER, 0);
        lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(list, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
        for (unsigned i = 0; i < count; ++i) {
            lv_obj_t *row = box(list, 2, (int)i * 62, 280, 61, PAPER, 0);
            lv_obj_set_style_bg_color(row, lv_color_hex(MAT), LV_STATE_PRESSED);
            char number[16];
            snprintf(number, sizeof(number), "%02u", i + 1);
            label(row, number, &lw_font_18, 8, 20, 38, ROSE);
            lv_obj_t *name = label(row, lw_v5_photos_title(i), lw_v5_body_font(), 50, 16, 220, INK);
            lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
            box(row, 8, 60, 260, 1, LINE, 0);
            button_press(row, select_photo, i);
        }
        (void)lw_v5_photos_load();
    }
    paint_photo();
}

static void paint_fullscreen(void)
{
    ui.photo = box(ui.page, 0, 0, WIDTH, HEIGHT, DARK, 0);
    ui.controls[LW_V5_PHOTO] = ui.photo;
    button_press(ui.photo, viewer_tap, 0);
    lv_obj_remove_flag(ui.photo, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(ui.photo, gesture_event, LV_EVENT_GESTURE, NULL);
    ui.viewer_bar = box(ui.page, 0, 532, WIDTH, 68, DARK_PANEL, 0);
    ui.controls[LW_V5_BACK] = button(ui.viewer_bar, "返回", 20, 8, 92, 52,
        DARK_PANEL, SHEET, show_event, ui.viewer_return);
    ui.caption = label(ui.viewer_bar, "", lw_v5_body_font(), 138, 21, 445, SHEET);
    lv_label_set_long_mode(ui.caption, LV_LABEL_LONG_MODE_DOTS);
    if (ui.home_mode) {
        lv_obj_set_y(ui.caption, 7);
        lv_obj_set_height(ui.caption, 24);
        ui.photo_detail = label(ui.viewer_bar, "", lw_v5_body_font(), 138, 34, 445, GLOW);
        lv_label_set_long_mode(ui.photo_detail, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_height(ui.photo_detail, 24);
        if (lw_v5_photos_count() > 0) {
            ui.viewer_info = box(ui.viewer_bar, 130, 0, 460, 68, DARK_PANEL, 0);
            lv_obj_set_style_bg_opa(ui.viewer_info, LV_OPA_TRANSP, 0);
            button_press(ui.viewer_info, open_photo_details, 0);
        }
    }
    if (lw_v5_photos_count() > 0) {
        ui.controls[LW_V5_PREVIOUS] = button(ui.viewer_bar, "上一张", 605, 8, 111, 52, DARK_PANEL, SHEET, step_event, -1);
        ui.controls[LW_V5_PAUSE] = button(ui.viewer_bar, ui.paused ? "播放" : "暂停", 732, 8, 126, 52,
                                          DARK_PANEL, SHEET, pause_event, 0);
        ui.controls[LW_V5_NEXT] = button(ui.viewer_bar, "下一张", 874, 8, 121, 52, DARK_PANEL, SHEET, step_event, 1);
        (void)lw_v5_photos_load();
    }
    if (ui.home_mode) {
        paint_photo();
        lv_obj_add_flag(ui.viewer_bar, LV_OBJ_FLAG_HIDDEN);
    } else viewer_visibility(false);
}

static void letter_music_event(lv_event_t *event)
{
    (void)event;
    toggle_room_music();
}

static void paint_letter(void)
{
    page_head("情书");
    if (ui.home_mode && lw_v51_gift_active()) update_button(ui.controls[LW_V5_BACK], "读完了");
    const lw_content_t *content = lw_content_get();
    if (ui.home_mode && ui.services.music != NULL && content->home.letter_music &&
        content->letter_count > 0) {
        ui.letter_music = button(ui.page, "播放音乐", 837, 22, 145, 50,
                                 PAPER, SOFT, letter_music_event, 0);
    }
    if (content->letter_count == 0) {
        lv_obj_t *card = box(ui.page, 253, 188, 518, 210, SHEET, 3);
        icon(card, ICON_LETTER, 245, 43, ROSE);
        center_label(card, "还没有收到信", &lw_font_28, 0, 87, 518, INK);
        center_label(card, "写好后，可以从电脑导入。", &lw_font_18, 0, 138, 518, SOFT);
        return;
    }

    const lw_content_letter_t *letter = &content->letters[0];
    lv_obj_t *paper = box(ui.page, 132, 101, 760, 499, SHEET, 3);
    ui.letter_scroll = paper;
    lv_obj_add_flag(paper, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(paper, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(paper, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(paper, lv_color_hex(LINE), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(paper, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(paper, 4, LV_PART_SCROLLBAR);
    const lv_font_t *font = lw_v5_body_font();
    lv_obj_t *title = center_label(paper, letter->title, font, 52, 35, 656, ROSE);
    lv_obj_update_layout(title);
    int y = 47 + lv_obj_get_height(title);
    box(paper, 358, y + 9, 44, 1, LINE, 0);
    y += 41;
    if (letter->greeting != NULL && letter->greeting[0] != '\0') {
        lv_obj_t *greeting = label(paper, letter->greeting, font, 64, y, 632, INK);
        lv_obj_update_layout(greeting);
        y += lv_obj_get_height(greeting) + 20;
    }
    lv_obj_t *body = label(paper, "", font, 64, y, 632, INK);
    lv_label_set_text_static(body, letter->body);
    lv_obj_set_style_text_line_space(body, 14, 0);
    lv_obj_update_layout(body);
    y += lv_obj_get_height(body) + 36;
    if (letter->signature != NULL && letter->signature[0] != '\0') {
        lv_obj_t *signature = label(paper, letter->signature, font, 64, y, 632, INK);
        lv_obj_set_style_text_align(signature, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_update_layout(signature);
        y += lv_obj_get_height(signature) + 12;
    }
    if (lw_date_valid(letter->date)) {
        char date[48];
        snprintf(date, sizeof(date), "%04d 年 %d 月 %d 日", letter->date.year, letter->date.month, letter->date.day);
        lv_obj_t *stamp = label(paper, date, &lw_font_18, 64, y, 632, SOFT);
        lv_obj_set_style_text_align(stamp, LV_TEXT_ALIGN_RIGHT, 0);
        y += 24;
    }
    if (ui.home_mode && lw_v51_gift_active()) {
        button(paper, "继续进入小家", 258, y + 24, 244, 52, ROSE, SHEET, show_event, LW_V5_HOME);
        y += 88;
    }
    box(paper, 0, y, 1, 44, SHEET, 0);
}

static void paint_night(void)
{
    const int x = ui.prefs.night_photo ? 420 : 180;
    const int width = ui.prefs.night_photo ? 568 : 664;
    button_press(ui.page, show_event, LW_V5_HOME);
    if (ui.prefs.night_photo) {
        ui.photo = box(ui.page, 36, 100, 348, 385, DARK_PANEL, 3);
        if (lw_v5_photos_count() > 0) (void)lw_v5_photos_load();
        paint_photo();
    }
    ui.time = center_label(ui.page, "", &lw_font_88, x, 219, width, GLOW);
    ui.date = center_label(ui.page, "", &lw_font_22, x, 343, width, NIGHT_TEXT);
    ui.status = center_label(ui.page, "", &lw_font_18, x, 386, width, NIGHT_TEXT);
    ui.controls[LW_V5_BACK] = button(ui.page, "返回桌面", x + (width - 150) / 2, 491, 150, 52,
                                     DARK, NIGHT_TEXT, show_event, LW_V5_HOME);
}

static void format_clock(lw_ui_clock_t clock, bool present)
{
    char time[8] = "--:--";
    char date[70] = "";
    const char *qualifier = "请设置时间";
    const lw_date_t today = {clock.year, (int)clock.month, (int)clock.day};
    const bool valid = present && lw_date_valid(today);
    if (valid) {
        snprintf(time, sizeof(time), "%02u:%02u", clock.hour, clock.minute);
        const int weekday = (lw_days_from_civil(today.year, today.month, today.day) + 4) % 7;
        snprintf(date, sizeof(date), "%d 年 %d 月 %d 日    %s", today.year, today.month, today.day, weekdays[weekday]);
        if (clock.source == LW_DAY_SOURCE_DEMO) qualifier = "演示时间 · 请校时";
        else if (clock.manual) qualifier = "本地时间";
        else if (clock.stale) qualifier = "时间待确认";
        else qualifier = "";
    }
    update_label(ui.time, time);
    update_label(ui.date, date);
    update_label(ui.status, qualifier);

    const lw_date_t start = anniversary_date();
    char together[64] = "设置纪念日";
    if (lw_date_valid(start)) {
        const int days = valid && clock.trusted ? lw_days_between(start, today) : -1;
        if (days >= 0) snprintf(together, sizeof(together), "在一起  %d  天", days);
        else snprintf(together, sizeof(together), "%04d · %02d · %02d", start.year, start.month, start.day);
    }
    update_label(ui.anniversary, together);
}

static void refresh_data(void)
{
    lw_ui_clock_t clock;
    const bool present = lw_ui_clock_read(&clock);
    if (ui.time != NULL) format_clock(clock, present);
    if (ui.next != NULL) {
        char next[176];
        if (!lw_v5_reminders_summary(next, sizeof(next))) strcpy(next, "暂无待办提醒");
        update_label(ui.next, next);
    }
}

static bool night_due(lw_ui_clock_t clock)
{
    const unsigned minute = clock.hour * 60 + clock.minute;
    const unsigned start = ui.prefs.night_start;
    if (start == NIGHT_END) return minute == start;
    if (start < NIGHT_END) return minute >= start && minute < NIGHT_END;
    return minute >= start || minute < NIGHT_END;
}

static bool music_available(void) { return ui.services.music != NULL; }
static bool music_playing(void) { return ui.music_playing; }

static void update_room_music(void)
{
    if (!ui.home_mode || !music_available()) return;
    const lw_content_home_t *home = &lw_content_get()->home;
    const bool page_music = ui.current == LW_V5_LETTER ? home->letter_music :
        lw_v51_gift_active() ? home->gift_music :
        (ui.current == LW_V5_HOME || ui.current == LW_V5_COURTYARD ||
         ui.current == LW_V5_KITCHEN || ui.current == LW_V5_BEDROOM) && home->ambient_music;
    const bool allowed = ui.system != NULL && !ui.system->prefs.muted &&
                         ui.system->prefs.volume && ui.blank == NULL;
    const bool wanted = allowed && (ui.manual_music || (!ui.music_disabled && !(ui.more_flags & MORE_NO_AUTOMUSIC) && page_music));
    if (wanted != ui.music_playing && ui.services.music(wanted)) ui.music_playing = wanted;
    if (ui.letter_music != NULL) {
        update_button(ui.letter_music, ui.music_playing ? "关闭音乐" : "播放音乐");
    }
    lw_v51_gift_audio_refresh();
}

static void toggle_room_music(void)
{
    ui.manual_music = !ui.music_playing;
    ui.music_disabled = ui.music_playing;
    update_room_music();
}

void lw_v51_wake(void)
{
    if (ui.blank == NULL) return;
    lv_obj_delete(ui.blank);
    ui.blank = NULL;
    lw_v51_room_pause(false);
    if (ui.services.screen != NULL) ui.services.screen(false);
    change_backlight(dim_backlight(ui.current));
    update_room_music();
}

static void wake_event(lv_event_t *event)
{
    (void)event;
    lw_v51_wake();
}

static void control_action(lw_v51_control_action_t action)
{
    switch (action) {
    case LW_V51_CONTROL_NIGHT:
        lw_v51_controls_close();
        lw_v5_show(ui.current == LW_V5_NIGHT ? LW_V5_HOME : LW_V5_NIGHT);
        break;
    case LW_V51_CONTROL_TIME:
        lw_v51_controls_close();
        lw_v5_show(LW_V5_SETTINGS);
        break;
    case LW_V51_CONTROL_BLANK:
        lw_v51_controls_close();
        if (ui.blank != NULL) break;
        ui.blank = box(ui.root, 0, 0, WIDTH, HEIGHT, 0, 0);
        button_press(ui.blank, wake_event, 0);
        lw_v51_room_pause(true);
        if (ui.services.screen != NULL) ui.services.screen(true);
        update_room_music();
        break;
    case LW_V51_CONTROL_MUSIC:
        toggle_room_music();
        break;
    }
}

static lw_v51_control_hooks_t control_hooks = {
    .action = control_action, .music_available = music_available, .music_playing = music_playing,
};

static void life_widgets(void)
{
    if (ui.current != LW_V5_HOME && ui.current != LW_V5_NIGHT && ui.current != LW_V5_COURTYARD) return;
    ui.life_bubble = box(ui.page, 0, 0, 1, 1, SHEET, 0);
    lv_obj_set_style_bg_opa(ui.life_bubble, LV_OPA_TRANSP, 0);
    ui.life_speech_panel = box(ui.life_bubble, 0, 0, 1, 1, SHEET, 11);
    lv_obj_set_style_bg_opa(ui.life_speech_panel, LV_OPA_90, 0);
    ui.life_line = center_label(ui.life_speech_panel, "", &lw_font_device_18, 0, 0, 0, INK);
    ui.life_speech_dot[0] = box(ui.life_bubble, 0, 0, 6, 6, SHEET, 3);
    ui.life_speech_dot[1] = box(ui.life_bubble, 0, 0, 3, 3, SHEET, 2);
    lv_obj_add_flag(ui.life_bubble, LV_OBJ_FLAG_HIDDEN);
}

static void life_speech_place(const char *line, unsigned speaker, bool night)
{
    enum { PAD_X = 11, PAD_Y = 7, MIN_WIDTH = 84, MAX_TEXT_WIDTH = 244, MARK_SPACE = 13 };
    lv_point_t text_size;
    lv_text_get_size(&text_size, line, &lw_font_device_18, 0, 0, MAX_TEXT_WIDTH, LV_TEXT_FLAG_NONE);
    const int text_width = text_size.x > MIN_WIDTH - 2 * PAD_X ? text_size.x : MIN_WIDTH - 2 * PAD_X;
    const int width = text_width + 2 * PAD_X;
    const int height = text_size.y + 2 * PAD_Y;
    /* The bench and sofa use painted seated positions. Place the label on the
     * outside of the speaker's head: the room clock is above the hair, and the
     * rainy courtyard has an umbrella in the same overhead space. */
    const bool yard = ui.current == LW_V5_COURTYARD;
    int head_edge = yard ? (speaker ? 640 : 429) : (speaker ? 617 : 414);
    int y = yard ? (speaker ? 163 : 157) : (speaker ? 181 : 158);
    bool placing_right = speaker != 0;
    int16_t head_x, head_y;
    if (!yard && lw_v51_room_resident_head(speaker, &head_x, &head_y)) {
        if ((placing_right && head_x + width + 34 >= WIDTH) ||
            (!placing_right && head_x - width - 34 < 0)) placing_right = !placing_right;
        head_edge = head_x + (placing_right ? 18 : -18);
        y = head_y > height + 20 ? head_y - height - 4 : head_y + 8;
    }
    const int candidate_x = placing_right ? head_edge : head_edge - width - MARK_SPACE;
    const int x = candidate_x < 7 ? 7 :
        candidate_x > WIDTH - width - MARK_SPACE - 7 ? WIDTH - width - MARK_SPACE - 7 : candidate_x;
    const int panel_x = placing_right ? MARK_SPACE : 0;
    lv_obj_set_pos(ui.life_bubble, x, y);
    lv_obj_set_size(ui.life_bubble, width + MARK_SPACE, height + 6);
    lv_obj_set_pos(ui.life_speech_panel, panel_x, 0);
    lv_obj_set_size(ui.life_speech_panel, width, height);
    lv_obj_set_pos(ui.life_line, PAD_X, PAD_Y);
    lv_obj_set_width(ui.life_line, text_width);
    lv_obj_set_pos(ui.life_speech_dot[0], placing_right ? 5 : width + 2, height / 2 + 2);
    lv_obj_set_pos(ui.life_speech_dot[1], placing_right ? 0 : width + 10, height / 2 + 9);
    const lv_color_t fill = lv_color_hex(night ? 0x392c38 : 0xfff3e3);
    lv_obj_set_style_bg_color(ui.life_speech_panel, fill, 0);
    lv_obj_set_style_bg_color(ui.life_speech_dot[0], fill, 0);
    lv_obj_set_style_bg_color(ui.life_speech_dot[1], fill, 0);
    lv_obj_set_style_text_color(ui.life_line, lv_color_hex(night ? 0xffe8cf : 0x432e2b), 0);
    update_label(ui.life_line, line);
}

static bool life_visible(void)
{
    return ui.life_bubble != NULL && ui.overlay == NULL && ui.blank == NULL &&
           !lw_v51_controls_active() && !lw_v51_gift_active() && !lw_v51_memoir_active() &&
           (ui.current != LW_V5_COURTYARD || lw_v51_courtyard_ready());
}

static void life_tick(void)
{
    const bool visible = life_visible();
    const bool yard = ui.current == LW_V5_COURTYARD;
    lw_ui_clock_t clock;
    ui.life_day = lw_ui_clock_read(&clock) && clock.trusted ?
        (uint32_t)clock.year * 10000u + clock.month * 100u + clock.day : 0u;
    lw_resident_brain_tick(&ui.resident_brain, 1000u, ui.life_day, yard ? 1u : 0u, visible);
    if (!visible) {
        lw_v52_life_suspend(&ui.life);
        ui.life_last_line[0] = '\0';
        if (ui.life_bubble) lv_obj_add_flag(ui.life_bubble, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    if (!yard && ui.room_mounted) {
        lw_v51_room_event_t event;
        while (lw_v51_room_event_poll(&event)) {
            if (event.action == LW_V51_ROOM_EVENT_READ_AND_RETURN &&
                event.object == LW_V51_ROOM_OBJECT_BOOKSHELF)
                (void)lw_resident_brain_observe(&ui.resident_brain, event.actor,
                                                LW_BRAIN_BOOK_RETURNED, 0u);
        }
    }
    unsigned speaker = 0;
    const char *line = lw_resident_brain_line(&ui.resident_brain, &speaker);
    const lw_env_state_t *env = lw_environment_shared();
    /* A room with the original paired art has no movement receipts. Keep the
     * original weather exchange there, but never advance it under another
     * exchange, in an overlay or while the two are moving independently. */
    int16_t hx, hy;
    if (!ui.resident_brain.phase && (yard || (ui.room_mounted &&
            !lw_v51_room_resident_head(0, &hx, &hy) && !lw_v51_room_dock_visible()))) {
        const lw_v52_life_weather_t weather = env->sky == LW_ENV_SKY_SNOW ? LW_V52_LIFE_SNOW :
            env->art >= LW_ENV_ART_RAIN ? LW_V52_LIFE_RAIN :
            env->art == LW_ENV_ART_CLEAR ? LW_V52_LIFE_CLEAR : LW_V52_LIFE_OTHER;
        lw_v52_life_tick(&ui.life, 1000u, (lw_v52_life_context_t){
            .scene = yard ? LW_V52_LIFE_YARD : LW_V52_LIFE_ROOM, .weather = weather,
            .night = env->night, .day = ui.life_day
        });
        line = lw_v52_life_dialogue(&ui.life, &speaker);
    } else {
        lw_v52_life_suspend(&ui.life);
    }
    if (!line || speaker > 1u) {
        ui.life_last_line[0] = '\0';
        lv_obj_add_flag(ui.life_bubble, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const bool moved_speaker = !yard && ui.room_mounted;
    const bool new_line = speaker != ui.life_last_speaker ||
        strcmp(line, ui.life_last_line) != 0 || lv_obj_has_flag(ui.life_bubble, LV_OBJ_FLAG_HIDDEN);
    if (!new_line && !moved_speaker) return;
    ui.life_last_speaker = speaker;
    if (new_line) snprintf(ui.life_last_line, sizeof(ui.life_last_line), "%s", line);
    life_speech_place(line, speaker, env->night);
    lv_obj_remove_flag(ui.life_bubble, LV_OBJ_FLAG_HIDDEN);
    if (new_line && env->quality == LW_ENV_QUALITY_FULL)
        lv_obj_fade_in(ui.life_bubble, 130, 0);
}

static uint8_t life_link_weather(void)
{
    const lw_env_state_t *env = lw_environment_shared();
    if (!env || env->sky == LW_ENV_SKY_UNKNOWN) return LW_RESIDENT_LINK_UNKNOWN;
    if (env->sky == LW_ENV_SKY_SNOW) return LW_RESIDENT_LINK_SNOW;
    if (env->art == LW_ENV_ART_STORM && env->rain >= 100u) return LW_RESIDENT_LINK_STORM;
    if (env->art == LW_ENV_ART_RAIN && env->rain >= 100u) return LW_RESIDENT_LINK_RAIN;
    if (env->art == LW_ENV_ART_CLOUDY) return LW_RESIDENT_LINK_CLOUDY;
    if (env->art == LW_ENV_ART_CLEAR) return LW_RESIDENT_LINK_CLEAR;
    return LW_RESIDENT_LINK_UNKNOWN;
}

static bool life_link_sayable(const char *line)
{
    const unsigned char *p = (const unsigned char *)line;
    if (!*p) return false;
    while (*p) {
        const unsigned char first = *p++;
        uint32_t letter = first;
        unsigned extra = 0;
        if (first >= 0xc2u && first <= 0xdfu) { letter = first & 0x1fu; extra = 1; }
        else if (first >= 0xe0u && first <= 0xefu) { letter = first & 0x0fu; extra = 2; }
        else if (first >= 0x80u) return false;
        for (unsigned i = 0; i < extra; ++i) {
            if ((*p & 0xc0u) != 0x80u) return false;
            letter = (letter << 6) | (*p++ & 0x3fu);
        }
        lv_font_glyph_dsc_t glyph;
        if (!lv_font_get_glyph_dsc(&lw_font_device_18, &glyph, letter, 0u)) return false;
    }
    return true;
}

static bool life_link_offer(lw_resident_link_request_t req, uint32_t now)
{
    if (!lw_resident_link_submit(&req)) return false;
    ui.life_link_started = now;
    ui.life_link_pending = req;
    ui.life_link_waiting = true;
    return true;
}

static void life_link_tick(void)
{
    if (!lw_resident_link_enabled()) return;
    const bool visible = life_visible() && !lw_v51_room_dock_visible();
    const bool yard = ui.current == LW_V5_COURTYARD;
    const uint8_t weather = life_link_weather();
    const uint32_t now = lv_tick_get();
    lw_resident_link_reply_t reply;
    while (lw_resident_link_poll(&reply)) {
        const lw_resident_link_request_t *pending = &ui.life_link_pending;
        if (!ui.life_link_waiting || reply.role != pending->role || reply.kind != pending->kind ||
            reply.id != pending->id) continue;
        ui.life_link_waiting = false;
        if (!visible || reply.role > 1u || reply.source != LW_RESIDENT_LINK_MODEL ||
            pending->scene != (uint8_t)yard || pending->weather != weather) continue;
        switch (reply.kind) {
        case LW_RESIDENT_LINK_ACTION:
            if (!yard && ui.room_mounted && reply.choice < LW_RESIDENT_ACTIVITY_COUNT)
                (void)lw_v51_room_decision_accept(reply.role, reply.id,
                                                  (lw_resident_activity_t)reply.choice);
            break;
        case LW_RESIDENT_LINK_WARDROBE:
            if (reply.choice < LW_OUTFIT_COUNT) {
                const unsigned ready = lw_v52_wardrobe_recent_available(reply.role, yard, now);
                (void)lw_v52_wardrobe_ai_accept(reply.role, yard, ready, now, reply.id,
                                                (lw_outfit_t)reply.choice);
            }
            break;
        case LW_RESIDENT_LINK_DIALOGUE:
            if (life_link_sayable(reply.line))
                (void)lw_resident_brain_model_line(&ui.resident_brain, reply.id, ui.life_day,
                                                   reply.role, reply.line);
            break;
        default:
            break;
        }
    }
    if (!visible) { ui.life_link_waiting = false; return; }
    if (ui.life_link_waiting && now - ui.life_link_started <= 2350u) return;
    ui.life_link_waiting = false;

    unsigned responder = 0;
    const lw_resident_brain_event_t *spoken = lw_resident_brain_offer_reply(&ui.resident_brain, &responder);
    if (spoken && spoken->kind == LW_BRAIN_BOOK_RETURNED && responder < 2u &&
        !yard && spoken->id != ui.life_dialogue_offered) {
        /* The only integrated report is a completed, visible bookshelf cycle.
         * Export its finite action ID, never the history, diary or prompt text. */
        const lw_resident_link_request_t req = {.id = spoken->id, .role = (uint8_t)responder,
            .kind = LW_RESIDENT_LINK_DIALOGUE, .scene = 0u, .weather = weather,
            .event = LW_RESIDENT_LINK_EVENT_READ_AND_RETURN};
        if (life_link_offer(req, now)) ui.life_dialogue_offered = spoken->id;
        return;
    }

    for (unsigned i = 0; !yard && ui.room_mounted && i < 2u; ++i) {
        const unsigned actor = (i + ui.life_link_actor) % 2u;
        lw_resident_decision_query_t q;
        if (!lw_v51_room_decision_begin(actor, &q)) continue;
        const lw_resident_link_request_t req = {.id = q.id, .options = q.allowed,
            .role = (uint8_t)actor, .kind = LW_RESIDENT_LINK_ACTION, .scene = 0u,
            .weather = weather, .event = LW_RESIDENT_LINK_EVENT_NONE};
        if (life_link_offer(req, now)) {
            ui.life_link_actor = actor ^ 1u;
            return;
        }
    }
    if ((int32_t)(now - ui.life_link_wardrobe_due) < 0) return;
    ui.life_link_wardrobe_due = now + 3000u;
    for (unsigned i = 0; i < 2u; ++i) {
        const unsigned actor = (i + ui.life_link_actor) % 2u;
        const unsigned ready = lw_v52_wardrobe_recent_available(actor, yard, now);
        lw_wardrobe_query_t q;
        if (!lw_v52_wardrobe_ai_begin(actor, yard, ready, now, &q)) continue;
        const lw_resident_link_request_t req = {.id = q.id, .options = q.choices,
            .role = (uint8_t)actor, .kind = LW_RESIDENT_LINK_WARDROBE, .scene = (uint8_t)yard,
            .weather = weather, .event = LW_RESIDENT_LINK_EVENT_NONE};
        if (life_link_offer(req, now)) {
            ui.life_link_actor = actor ^ 1u;
            return;
        }
    }
}

static void life_diary_refresh(void)
{
    const bool legacy = ui.life_diary_actor > 1u;
    const unsigned count = legacy ? ui.life.count :
        lw_resident_brain_diary_count(&ui.resident_brain, ui.life_diary_actor);
    const unsigned pages = count ? (count + 3u) / 4u : 1u;
    if (ui.life_page >= pages) ui.life_page = pages - 1u;
    char number[36];
    snprintf(number, sizeof(number), "%u / %u", ui.life_page+1u, pages);
    update_label(ui.life_page_number, number);
    update_label(ui.life_diary_title, legacy ? "角色日记" :
                                          ui.life_diary_actor ? "角色 B 的日记" : "角色 A 的日记");
    for (unsigned i = 0; i < 4u; ++i) {
        const unsigned index = ui.life_page * 4u + i;
        uint32_t day = 0;
        const char *entry = NULL;
        unsigned actor = ui.life_diary_actor;
        if (legacy) {
            const lw_v52_life_entry_t *e = lw_v52_life_diary_at(&ui.life, index);
            if (e) { day = e->day; actor = e->speaker; entry = lw_v52_life_diary_text(e); }
        } else {
            entry = lw_resident_brain_diary(&ui.resident_brain, actor, index, &day);
        }
        char date[42] = "";
        if (entry && day)
            snprintf(date, sizeof(date), "%04u-%02u-%02u  %s", (unsigned)day/10000u,
                (unsigned)day/100u%100u, (unsigned)day%100u, actor ? "角色 B" : "角色 A");
        update_label(ui.life_dates[i], date);
        update_label(ui.life_rows[i], entry ? entry : i == 0u ? "还没有新日记。" : "");
    }
}

static void life_diary_select(lv_event_t *event)
{
    ui.life_diary_actor = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    ui.life_page = 0;
    life_diary_refresh();
}

static void life_diary_move(lv_event_t *event)
{
    const intptr_t step=(intptr_t)lv_event_get_user_data(event);
    if (step<0 && ui.life_page>0) --ui.life_page;
    if (step>0) ++ui.life_page;
    life_diary_refresh();
}

static void life_diary_close(lv_event_t *event)
{
    (void)event;
    ui.controls[LW_V5_CANCEL]=ui.controls[LW_V5_LIFE_PREVIOUS]=ui.controls[LW_V5_LIFE_NEXT]=NULL;
    ui.life_page_number=NULL;
    ui.life_diary_title=NULL;
    dismiss_sheet();
}

static void life_diary_open(void)
{
    if (ui.overlay || ui.blank || lw_v51_controls_active()) return;
    lw_resident_brain_tick(&ui.resident_brain, 0u, ui.life_day,
                           ui.current == LW_V5_COURTYARD ? 1u : 0u, false);
    ui.life_page=0;
    if (!lw_resident_brain_diary_count(&ui.resident_brain, 0) &&
        !lw_resident_brain_diary_count(&ui.resident_brain, 1)) ui.life_diary_actor = 2;
    ui.overlay=box(ui.page,0,0,WIDTH,HEIGHT,INK,0);
    lv_obj_set_style_bg_opa(ui.overlay,LV_OPA_40,0);
    lv_obj_add_flag(ui.overlay,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *panel=box(ui.overlay,128,57,768,486,SHEET,30);
    ui.life_diary_title = label(panel,"角色日记",&lw_font_device_22,35,23,285,INK);
    button(panel,"角色 A",358,17,110,39,MAT,INK,life_diary_select,0);
    button(panel,"角色 B",477,17,110,39,MAT,INK,life_diary_select,1);
    button(panel,"共同日记",596,17,136,39,MAT,INK,life_diary_select,2);
    for (unsigned i=0;i<4;++i) {
        const int y=76+(int)i*78;
        lv_obj_t *row=box(panel,35,y,698,67,0xf2e8df,18);
        ui.life_dates[i]=label(row,"",&lw_font_device_18,15,7,667,ROSE);
        ui.life_rows[i]=label(row,"",&lw_font_device_22,15,33,667,INK);
    }
    ui.controls[LW_V5_LIFE_PREVIOUS]=button(panel,"上一页",35,411,128,45,MAT,INK,life_diary_move,-1);
    ui.controls[LW_V5_LIFE_NEXT]=button(panel,"下一页",175,411,128,45,MAT,INK,life_diary_move,1);
    ui.life_page_number=label(panel,"",&lw_font_device_18,335,425,155,SOFT);
    ui.controls[LW_V5_CANCEL]=button(panel,"返回",580,411,153,45,MAT,INK,life_diary_close,0);
    life_diary_refresh();
    enter_sheet(panel,NULL);
}

static void room_action(lw_v51_room_action_t action)
{
    if (ui.services.touch != NULL && lw_content_get()->home.touch_sound &&
        ui.system != NULL && !ui.system->prefs.muted && ui.system->prefs.volume) ui.services.touch();
    switch (action) {
    case LW_V51_ROOM_ALBUM: lw_v5_show(LW_V5_ALBUM); break;
    case LW_V51_ROOM_DIARY: if (!lw_v6_journal_open()) life_diary_open(); break;
    case LW_V51_ROOM_MEMOIR: lw_v51_memoir_open(); break;
    case LW_V51_ROOM_LETTER: lw_v5_show(LW_V5_LETTER); break;
    case LW_V51_ROOM_REMINDERS: lw_v5_reminders_open(); break;
    case LW_V51_ROOM_CLOCK:
    case LW_V51_ROOM_SETTINGS: lw_v5_show(LW_V5_SETTINGS); break;
    case LW_V51_ROOM_NIGHT: {
        lw_ui_clock_t clock;
        if (ui.current == LW_V5_HOME && lw_ui_clock_read(&clock) && clock.trusted &&
            clock.phase >= LW_DAY_PHASE_NIGHT && !ui.prefs.night_auto) {
            ui.lamp_warm = !ui.lamp_warm;
            lw_v6_lamp(0,ui.lamp_warm);
            update_room(false);
        } else {
            control_action(LW_V51_CONTROL_NIGHT);
        }
        break;
    }
    case LW_V51_ROOM_CONTROL: lw_v51_controls_open(ui.root, ui.system, &control_hooks); break;
    case LW_V51_ROOM_COURTYARD:
        if (lw_v6_active()) (void)lw_v6_switch(LW_V6_SPACE_YARD);
        else lw_v5_show(LW_V5_COURTYARD);
        break;
    case LW_V51_ROOM_TOUCH: lw_resident_brain_nudge(&ui.resident_brain); break;
    }
}

static void update_room(bool rotate)
{
    if (!ui.room_mounted) return;
    if (rotate && !ui.paused && lw_v5_photos_count() > 1 &&
        (ui.current != LW_V5_NIGHT || ui.prefs.night_photo) &&
        lv_tick_elaps(ui.last_switch) >= ui.prefs.interval * 1000u) {
        lw_v5_photos_wall_request(true);
        ui.last_switch = lv_tick_get();
    }
    if (lw_v5_photos_wall_take()) {
        lw_v51_room_photo(lw_v5_photos_image());
        lw_v5_photos_release();
    }
    lw_ui_clock_t clock;
    const bool present = lw_ui_clock_read(&clock);
    if (lw_v6_active()) {
        ui.lamp_warm=present && clock.trusted && clock.phase>=LW_DAY_PHASE_NIGHT && lw_v6_lamp_on(0);
    } else if (present && clock.trusted && ui.lamp_warm) {
        if (clock.phase >= LW_DAY_PHASE_NIGHT) clock.phase = LW_DAY_PHASE_DUSK;
        else ui.lamp_warm = false;
    }
    lw_v51_room_set_lamp_warm(ui.lamp_warm);
    lw_v51_room_tick(present ? &clock : NULL, ui.current == LW_V5_NIGHT);
}

static void gift_open_letter(void) { lw_v5_show(LW_V5_LETTER); }

static void gift_enter_home(void)
{
    if (ui.current != LW_V5_HOME) lw_v5_show(LW_V5_HOME);
    update_room_music();
}

static void effect_audio_policy(void)
{
    lw_sfx_set_enabled(!ui.system || (!ui.system->prefs.muted && ui.system->prefs.volume != 0));
}

static void tick(lv_timer_t *timer)
{
    (void)timer;
    refresh_data();
    if (ui.system != NULL) lw_system_tick(ui.system, 1000);
    effect_audio_policy();
    if (ui.home_mode) {
        sync_weather(1);
        sync_persistence();
        if (!lw_v6_active()) {
            life_tick();
            life_link_tick();
        }
        update_room_music();
        lw_v51_controls_refresh();
        if (!ui.room_mounted) (void)lw_v5_photos_wall_take();
        if (ui.blank != NULL || lw_v51_gift_active() || lw_v51_memoir_active()) return;
        update_room(!lw_v51_controls_active());
    }
    if (!ui.paused && ui.overlay == NULL && ui.photo != NULL && lw_v5_photos_count() > 1 &&
        (ui.current == LW_V5_HOME || ui.current == LW_V5_FULLSCREEN) &&
        lv_tick_elaps(ui.last_switch) >= ui.prefs.interval * 1000u) {
        photo_step(1);
    }
    if (!ui.prefs.night_auto || lw_v6_overlay()) return;
    lw_ui_clock_t clock;
    if (!lw_ui_clock_read(&clock) || !clock.trusted) return;
    if (!night_due(clock)) {
        ui.night_override = false;
        if (ui.current == LW_V5_NIGHT && ui.auto_entered) lw_v5_show(LW_V5_HOME);
    } else if (!ui.night_override && ui.current == LW_V5_HOME &&
               (!ui.home_mode || !lw_v51_controls_active())) {
        lw_v5_show(LW_V5_NIGHT);
        ui.auto_entered = true;
    }
}

static void change_backlight(bool night)
{
    if (ui.system == NULL || ui.system->backend.brightness == NULL) return;
    unsigned level = ui.system->prefs.brightness;
    if (night && level > 12) level = 12;
    (void)ui.system->backend.brightness(ui.system->backend.context, level);
}

static void courtyard_return(void)
{
    if (lw_v6_active()) (void)lw_v6_switch(LW_V6_SPACE_LIVING);
    else lw_v5_show(ui.courtyard_return);
}

static void paint_page(lw_v5_page_t page)
{
    const bool previous_dim = ui.page != NULL && dim_backlight(ui.current);
    if (ui.page != NULL) {
        lw_v6_detach();
        if (ui.current == LW_V5_COURTYARD) lw_v51_courtyard_close();
        if (ui.room_mounted) {
            lw_v5_photos_wall_cancel();
            lw_v51_room_unmount();
            ui.room_mounted = false;
        }
        if (ui.home_mode) lw_v51_controls_close();
        lv_obj_delete(ui.page);
        if (page == LW_V5_LETTER || page == LW_V5_SETTINGS ||
            (page == LW_V5_NIGHT && !ui.prefs.night_photo)) lw_v5_photos_release();
    }
    ui.photo = ui.caption = ui.photo_detail = ui.album_list = ui.letter_scroll = ui.viewer_bar = NULL;
    ui.time = ui.date = ui.status = ui.anniversary = ui.next = ui.overlay = ui.letter_music = NULL;
    ui.sheet = ui.sheet_trigger = ui.retiring_sheet = ui.retiring_surface = ui.retiring_trigger = NULL;
    ui.viewer_info = ui.life_bubble = ui.life_line = NULL;
    ui.viewer_bar_open = false;
    memset(ui.controls, 0, sizeof(ui.controls));
    ui.weather_summary = ui.weather_detail = ui.weather_error = ui.more_error = NULL;
    ui.clock_summary = ui.backup_detail = ui.backup_report = NULL;
    ui.backup_summary = ui.backup_track = ui.backup_knob = NULL;
    ui.current = page;
    if (ui.home_mode) sync_weather(0);
    ui.page = box(ui.root, 0, 0, WIDTH, HEIGHT,
                  page == LW_V5_NIGHT || page == LW_V5_FULLSCREEN || page == LW_V5_COURTYARD ? DARK : PAPER, 0);
    lv_obj_move_to_index(ui.page, 0);
    const bool next_dim = dim_backlight(page);
    if (previous_dim != next_dim) change_backlight(next_dim);
    if (ui.home_mode && (page == LW_V5_HOME || page == LW_V5_NIGHT)) {
        ui.room_mounted = lw_v51_room_mount(ui.page, ui.resource_root, ui.courtyard_available, room_action);
        if (ui.room_mounted) {
            if ((page != LW_V5_NIGHT || ui.prefs.night_photo) && lw_v5_photos_count() != 0) {
                lw_v5_photos_wall_request(false);
            }
            update_room(false);
        }
    }
    if (!ui.room_mounted) switch (page) {
    case LW_V5_HOME: paint_home(); break;
    case LW_V5_ALBUM: paint_album(); break;
    case LW_V5_FULLSCREEN: paint_fullscreen(); break;
    case LW_V5_LETTER: paint_letter(); break;
    case LW_V5_SETTINGS: paint_settings(); break;
    case LW_V5_NIGHT: paint_night(); break;
    case LW_V5_KITCHEN: case LW_V5_BEDROOM: break;
    case LW_V5_COURTYARD: {
        lw_ui_clock_t clock;
        const bool night = ui.courtyard_return == LW_V5_NIGHT ||
                           (lw_ui_clock_read(&clock) && clock.trusted && clock.phase >= LW_DAY_PHASE_NIGHT);
        if (!lw_v51_courtyard_open(ui.page, ui.resource_root, night, courtyard_return)) {
            paint_page(ui.courtyard_return);
            return;
        }
        break;
    }
    }
    if (lw_v6_active()) {
        if (!lw_v6_attach(ui.page,page) && (page==LW_V5_KITCHEN || page==LW_V5_BEDROOM)) {
            paint_page(LW_V5_HOME);
            return;
        }
    } else if (ui.home_mode) life_widgets();
    ui.last_switch = lv_tick_get();
    refresh_data();
    update_room_music();
}

void lw_v5_show(lw_v5_page_t page)
{
    if (ui.root == NULL || page < LW_V5_HOME || page > LW_V5_BEDROOM || page == ui.current) return;
    if (page==LW_V5_KITCHEN || page==LW_V5_BEDROOM) {
        (void)lw_v6_switch(page==LW_V5_KITCHEN?LW_V6_SPACE_KITCHEN:LW_V6_SPACE_BEDROOM);
        return;
    }
    if (lw_v6_active() && page==LW_V5_COURTYARD) {
        (void)lw_v6_switch(LW_V6_SPACE_YARD);return;
    }
    if (page == LW_V5_COURTYARD && (!ui.courtyard_available ||
        (ui.current != LW_V5_HOME && ui.current != LW_V5_NIGHT))) return;
    if (page == LW_V5_COURTYARD) {
        ui.courtyard_return = ui.current;
        paint_page(page);
        return;
    }
    /* Looking outside preserves how the indoor night mode was entered. */
    if (ui.current == LW_V5_COURTYARD && page == ui.courtyard_return) {
        paint_page(page);
        return;
    }
    if (page == LW_V5_FULLSCREEN) ui.viewer_return = ui.current == LW_V5_ALBUM ? LW_V5_ALBUM : LW_V5_HOME;
    if (ui.current == LW_V5_NIGHT) {
        lw_ui_clock_t clock;
        ui.night_override = ui.prefs.night_auto && lw_ui_clock_read(&clock) &&
                            clock.trusted && night_due(clock);
    }
    ui.auto_entered = false;
    paint_page(page);
}

static void slider_event(lv_event_t *event)
{
    const bool volume = (bool)(intptr_t)lv_event_get_user_data(event);
    if (ui.system == NULL) return;
    if (lv_event_get_code(event) == LV_EVENT_RELEASED) {
        if (!lw_system_save(ui.system)) update_label(ui.status, "设置未能保存");
        return;
    }
    const int value = lv_slider_get_value(lv_event_get_target_obj(event));
    const bool applied = volume ? lw_system_volume(ui.system, value) : lw_system_brightness(ui.system, value);
    if (applied) {
        if (volume) effect_audio_policy();
        char text[16];
        snprintf(text, sizeof(text), "%d%%", value);
        update_label(ui.slider_values[volume], text);
    } else {
        update_label(ui.status, "设置未生效");
    }
}

typedef enum {
    SET_CLOCK, SET_HEART, SET_PHOTOS, SET_MOON, SET_SUN, SET_SPEAKER, SET_FILES,
    SET_WEATHER, SET_CARD, SET_MORE, SET_INFO, SET_EFFECTS, SET_WIND, SET_MUSIC, SET_TEMP
} setting_icon_t;

static void setting_icon(lv_obj_t *row, setting_icon_t type, int left, int top)
{
    static const uint32_t colors[][2] = {
        {0xf5e8d9, 0x8a623e}, {0xf2dedb, 0x964c56}, {0xece1ef, 0x76537f},
        {0xe7e5f1, 0x615b86}, {0xf7e9d0, 0x896128}, {0xf2dfd8, 0x8e5446},
        {0xe5eae0, 0x567258}, {0xdfeaed, 0x426b76}, {0xece4db, 0x755e4b},
        {0xf2dfd8, 0x8e5446}, {0xe8e8e6, 0x555e5d}, {0xf6e8d6, 0x8a5e25},
        {0xe1eae5, 0x456c61}, {0xf0e2ed, 0x7f5071}, {0xf3e0da, 0x915947}
    };
    const uint32_t ink = colors[type][1];
    lv_obj_t *tile = box(row, left, top, 42, 42, colors[type][0], 13);
    const int x = 8, y = 8;
    static const lv_point_precise_t clock[] = {{13,2},{20,4},{24,9},{24,17},{20,22},{13,24},{6,22},{2,17},{2,9},{6,4},{13,2}};
    static const lv_point_precise_t hands[] = {{13,6},{13,13},{18,16}};
    static const lv_point_precise_t heart[] = {{13,22},{4,14},{2,9},{4,5},{8,4},{13,8},{18,4},{22,5},{24,9},{22,14},{13,22}};
    static const lv_point_precise_t ray[] = {{13,2},{13,5}}, sun[] = {{13,8},{17,10},{18,14},{15,18},{11,18},{8,14},{9,10},{13,8}};
    static const lv_point_precise_t side[] = {{2,13},{5,13}}, d1[] = {{4,4},{6,6}}, d2[] = {{20,6},{22,4}},
        d3[] = {{4,22},{6,20}}, d4[] = {{20,20},{22,22}};
    static const lv_point_precise_t speaker[] = {{4,10},{8,10},{14,5},{14,21},{8,16},{4,16},{4,10}},
        waves[] = {{18,9},{20,13},{18,17}}, waves2[] = {{21,5},{24,13},{21,21}};
    static const lv_point_precise_t folder[] = {{2,8},{2,5},{10,5},{13,8},{24,8},{24,21},{2,21},{2,8}};
    static const lv_point_precise_t cloud[] = {{6,19},{3,17},{3,14},{6,11},{9,11},{11,7},{16,6},{20,9},{21,12},{24,14},{24,17},{22,19},{6,19}};
    static const lv_point_precise_t card[] = {{6,3},{16,3},{22,9},{22,23},{5,23},{5,4},{6,3}},
        pins[] = {{11,5},{11,10},{14,10},{14,5},{17,5},{17,10},{20,10}};
    static const lv_point_precise_t spark[] = {{13,2},{15,10},{23,13},{15,16},{13,24},{10,16},{2,13},{10,10},{13,2}};
    static const lv_point_precise_t wind[] = {{2,10},{19,10},{23,7},{21,4},{17,4}},
        wind_low[] = {{3,15},{20,15},{23,19},{20,22},{16,21}};
    static const lv_point_precise_t music[] = {{9,20},{9,6},{22,3},{22,17},{17,19},{15,18},{18,15},{22,15}},
        note[] = {{9,18},{5,18},{3,20},{4,23},{7,22},{9,20}};
    static const lv_point_precise_t thermo[] = {{10,15},{10,5},{13,3},{16,5},{16,15},{19,18},{18,22},{13,24},{8,22},{7,18},{10,15}},
        mercury[] = {{13,9},{13,20}};
    switch (type) {
    case SET_CLOCK: STROKE(tile,clock,x,y,ink); STROKE(tile,hands,x,y,ink); break;
    case SET_HEART: STROKE(tile,heart,x,y,ink); break;
    case SET_PHOTOS: icon(tile,ICON_PHOTO,x,y,ink); break;
    case SET_MOON: icon(tile,ICON_MOON,x,y,ink); break;
    case SET_SUN:
        STROKE(tile,sun,x,y,ink); STROKE(tile,ray,x,y,ink); STROKE(tile,ray,x,y+18,ink);
        STROKE(tile,side,x,y,ink); STROKE(tile,side,x+18,y,ink);
        STROKE(tile,d1,x,y,ink); STROKE(tile,d2,x,y,ink);
        STROKE(tile,d3,x,y,ink); STROKE(tile,d4,x,y,ink); break;
    case SET_SPEAKER: STROKE(tile,speaker,x,y,ink); STROKE(tile,waves,x,y,ink); STROKE(tile,waves2,x,y,ink); break;
    case SET_FILES: STROKE(tile,folder,x,y,ink); break;
    case SET_WEATHER: STROKE(tile,cloud,x,y,ink); break;
    case SET_CARD: STROKE(tile,card,x,y,ink); STROKE(tile,pins,x,y,ink); break;
    case SET_MORE: icon(tile,ICON_SETTINGS,x,y,ink); break;
    case SET_INFO:
        STROKE(tile,clock,x,y,ink);
        box(tile,x+12,y+7,3,3,ink,1); box(tile,x+12,y+12,3,7,ink,1); break;
    case SET_EFFECTS: STROKE(tile,spark,x,y,ink); break;
    case SET_WIND: STROKE(tile,wind,x,y,ink); STROKE(tile,wind_low,x,y,ink); break;
    case SET_MUSIC: STROKE(tile,music,x,y,ink); STROKE(tile,note,x,y,ink); break;
    case SET_TEMP: STROKE(tile,thermo,x,y,ink); STROKE(tile,mercury,x,y,ink); break;
    }
}

static lv_obj_t *setting_row(const char *name, const char *value, setting_icon_t glyph,
                             int x, int y, lw_v5_control_t id, lv_event_cb_t action, intptr_t data)
{
    lv_obj_t *row = box(ui.page, x, y, 436, 80, PAPER, 2);
    label(row, name, &lw_font_device_22, 60, 11, 320, INK);
    label(row, value, &lw_font_device_18, 60, 43, 338, SOFT);
    setting_icon(row, glyph, 6, 16);
    box(row, 60, 79, 376, 1, LINE, 0);
    if (action != NULL) {
        label(row, ">", &lw_font_22, 410, 25, 22, ROSE);
        lv_obj_set_style_bg_color(row, lv_color_hex(MAT), LV_STATE_PRESSED);
        if (ui.home_mode) lw_v51_motion_press(row);
        button_press(row, action, data);
        if (id < LW_V5_CONTROL_COUNT) ui.controls[id] = row;
    }
    return row;
}

static void setting_slider(const char *title, int y, bool volume)
{
    lv_obj_t *row = box(ui.page, 548, y, 436, 80, PAPER, 2);
    label(row, title, &lw_font_device_22, 60, 11, 250, INK);
    setting_icon(row, volume ? SET_SPEAKER : SET_SUN, 6, 16);
    box(row, 60, 79, 376, 1, LINE, 0);
    const bool available = ui.system != NULL && (volume ? ui.system->backend.volume != NULL :
                                                               ui.system->backend.brightness != NULL);
    if (!available) {
        label(row, "当前不可用", &lw_font_device_18, 60, 43, 338, SOFT);
        return;
    }
    const unsigned value = volume ? ui.system->prefs.volume : ui.system->prefs.brightness;
    char number[16];
    snprintf(number, sizeof(number), "%u%%", value);
    ui.slider_values[volume] = label(row, number, &lw_font_18, 367, 42, 62, ROSE);
    lv_obj_t *slider = lv_slider_create(row);
    ui.controls[volume ? LW_V5_SET_VOLUME : LW_V5_SET_BRIGHTNESS] = slider;
    lv_obj_set_size(slider, 271, 9);
    lv_obj_set_pos(slider, 60, 51);
    lv_obj_set_ext_click_area(slider, 15);
    lv_obj_set_style_bg_color(slider, lv_color_hex(LINE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(ROSE), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(ROSE), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 7, LV_PART_KNOB);
    lv_slider_set_range(slider, volume ? 0 : 10, 100);
    lv_slider_set_value(slider, (int32_t)value, LV_ANIM_OFF);
    lv_obj_add_event_cb(slider, slider_event, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)volume);
    lv_obj_add_event_cb(slider, slider_event, LV_EVENT_RELEASED, (void *)(intptr_t)volume);
}

static void setting_value(edit_kind_t kind, char value[72])
{
    switch (kind) {
    case EDIT_TIME: {
        lw_ui_clock_t clock;
        if (lw_ui_clock_read(&clock) && clock.trusted)
            snprintf(value, 72, "%04d-%02u-%02u     %02u:%02u", clock.year, clock.month, clock.day,
                     clock.hour, clock.minute);
        else snprintf(value, 72, "请确认本地时间");
        break;
    }
    case EDIT_ANNIVERSARY: {
        const lw_date_t date = anniversary_date();
        if (lw_date_valid(date)) snprintf(value, 72, "%04d-%02d-%02d", date.year, date.month, date.day);
        else snprintf(value, 72, "尚未设置");
        break;
    }
    case EDIT_INTERVAL:
        snprintf(value, 72, "每 %u 秒切换", ui.prefs.interval);
        break;
    case EDIT_NIGHT:
        if (ui.prefs.night_auto)
            snprintf(value, 72, "每天 %02u:%02u 开启", ui.prefs.night_start / 60, ui.prefs.night_start % 60);
        else snprintf(value, 72, "手动开启");
        break;
    }
}

static void paint_settings(void)
{
    page_head("设置");
    char value[72];
    setting_value(EDIT_TIME, value);
    lv_obj_t *clock_row = setting_row("时间与日期", value, SET_CLOCK, 40, 106, LW_V5_SET_TIME,
                lw_ui_clock_can_set_manual() ? open_editor : NULL, EDIT_TIME);
    ui.clock_summary = lv_obj_get_child(clock_row, 1);
    if (ui.services.persist_status != NULL)
        lv_obj_set_style_text_font(ui.clock_summary, &lw_font_device_18, 0);

    setting_value(EDIT_ANNIVERSARY, value);
    setting_row("纪念日", value, SET_HEART, 40, 201, LW_V5_SET_ANNIVERSARY, open_editor, EDIT_ANNIVERSARY);
    setting_value(EDIT_INTERVAL, value);
    setting_row("照片轮播", value, SET_PHOTOS, 40, 296, LW_V5_SET_INTERVAL, open_editor, EDIT_INTERVAL);
    setting_value(EDIT_NIGHT, value);
    setting_row("夜间模式", value, SET_MOON, 40, 391, LW_V5_SET_NIGHT, open_editor, EDIT_NIGHT);

    setting_slider("屏幕亮度", 106, false);
    setting_slider("提醒音量", 201, true);
    char content[84];
    if (lw_content_report()->status == LW_CONTENT_OK && lw_content_get()->content_version > 0) {
        snprintf(content, sizeof(content), "%u 张照片   %s", lw_v5_photos_count(),
                 lw_content_get()->letter_count ? "已导入情书" : "未导入情书");
    } else {
        strcpy(content, "暂无可用内容");
    }
    setting_row("内容状态", content, SET_FILES, 548, 296, LW_V5_CONTROL_COUNT, NULL, 0);
    if (ui.home_mode) {
        setting_row("更多设置", "天气动画 / 声音 / 温度", SET_MORE, 40, 482,
                    LW_V5_SET_MORE, open_more_settings, 0);
        setting_row("天气", "", SET_WEATHER, 548, 391, LW_V5_SET_WEATHER, open_weather, 0);
        ui.weather_summary = lv_obj_get_child(ui.controls[LW_V5_SET_WEATHER], 1);
        lv_obj_set_style_text_font(ui.weather_summary, &lw_font_device_18, 0);
        sync_weather(0);
        if (ui.services.wifi_backup_set != NULL && ui.services.persist_status != NULL) {
            lv_obj_t *row = box(ui.page, 548, 482, 436, 80, PAPER, 2);
            box(row, 60, 79, 376, 1, LINE, 0);
            lv_obj_t *details = box(row, 0, 0, 336, 79, PAPER, 2);
            ui.controls[LW_V5_WIFI_BACKUP] = details;
            label(details, "TF 卡 Wi-Fi 备份", &lw_font_device_22, 60, 11, 240, INK);
            ui.backup_summary = label(details, "", &lw_font_device_18, 60, 43, 242, SOFT);
            setting_icon(details, SET_CARD, 6, 16);
            label(details, ">", &lw_font_22, 309, 24, 22, ROSE);
            lv_obj_set_style_bg_color(details, lv_color_hex(MAT), LV_STATE_PRESSED);
            lw_v51_motion_press(details);
            button_press(details, open_wifi_backup, 0);

            /* Acknowledged state only: no LV_OBJ_FLAG_CHECKABLE or optimistic flip. */
            lv_obj_t *toggle = box(row, 336, 0, 100, 79, PAPER, 2);
            ui.controls[LW_V5_WIFI_BACKUP_SWITCH] = toggle;
            lv_obj_set_style_bg_color(toggle, lv_color_hex(MAT), LV_STATE_PRESSED);
            ui.backup_track = box(toggle, 15, 21, 70, 36, LINE, 18);
            ui.backup_knob = box(ui.backup_track, 5, 5, 26, 26, SHEET, 13);
            button_press(toggle, switch_wifi_backup, 0);
        }
    } else {
        setting_row("关于设备", "Little World 5.0 · Anniversary Edition", SET_INFO, 548, 391, LW_V5_CONTROL_COUNT, NULL, 0);
    }
    ui.status = label(ui.page, "", &lw_font_device_18, 100, 570, 800, ROSE);
    sync_persistence();
}

static const char *const weather_choices[] = {"自动天气", "晴天", "多云", "阴天", "雨天", "雷雨", "下雪"};
_Static_assert(ARRAY_COUNT(weather_choices) == ARRAY_COUNT(lw_weather_icons) + 1, "weather choices and icons must agree");
static const char *const weather_conditions[] = {
    "晴天", "少云", "多云", "阴天", "大雾", "小雨", "雨天", "大雨", "冻雨", "下雪", "雷雨", "未知"
};

static void sync_weather(uint32_t seconds)
{
    lw_ui_clock_t clock;
    const bool night = dim_backlight(ui.current) ||
        (lw_ui_clock_read(&clock) && clock.trusted && clock.phase >= LW_DAY_PHASE_NIGHT);
    const bool automatic = ui.weather_choice == 0;
    const lw_env_settings_t settings = {
        .mode = automatic ? LW_ENV_MODE_AUTO : LW_ENV_MODE_MANUAL,
        .manual_art = automatic || ui.weather_choice == WEATHER_SNOW_CHOICE ?
                      LW_ENV_ART_OVERCAST : (lw_env_art_t)(ui.weather_choice - 1),
        .manual_snow = (ui.weather_choice == WEATHER_SNOW_CHOICE),
        .quality = ui.more_flags & MORE_REDUCED ? LW_ENV_QUALITY_REDUCED : LW_ENV_QUALITY_FULL,
        .night = night
    };
    lw_weather_snapshot_t current = {0};
    if (automatic) lw_weather_get(&current);
    const lw_env_weather_input_t input = {
        .valid = automatic && current.valid && !current.stale,
        .wmo = current.weather_code, .is_day = current.is_day,
        .temperature_c = current.temperature_c, .wind_kmh = current.wind_kmh,
        .wind_gust_kmh = current.wind_gust_kmh, .precipitation_mm = current.precipitation_mm,
        .wind_dir_deg = current.wind_direction_deg
    };
    lw_env_step(lw_environment_shared(), &input, &settings, seconds);
    lw_v52_wardrobe_observe_temperature(input.valid, input.temperature_c);
    if (ui.weather_summary == NULL && ui.weather_detail == NULL) return;
    char info[150];
    if (!automatic) {
        snprintf(info, sizeof(info), "手动：%s", weather_choices[ui.weather_choice]);
    } else if (input.valid) {
        const char *condition = weather_conditions[lw_env_sky_from_wmo(current.weather_code)];
        const bool fahr = (ui.more_flags & MORE_FAHRENHEIT) != 0;
        const double temp = fahr ? (double)current.temperature_c * 1.8 + 32.0 : (double)current.temperature_c;
        snprintf(info, sizeof(info), "%s · %s  %.0f %c%s",
                 current.city[0] ? current.city : "本地", condition, temp, fahr ? 'F' : 'C',
                 current.online && current.status == LW_WEATHER_READY ? "" : " · 上次数据");
    } else {
        const char *reason;
        switch (current.status) {
        case LW_WEATHER_DISABLED: case LW_WEATHER_ERROR_MEMORY: reason = "当前不可用"; break;
        case LW_WEATHER_WAIT_NETWORK: reason = "请连接 Wi-Fi"; break;
        case LW_WEATHER_WAIT_CLOCK: reason = "等待时间同步"; break;
        case LW_WEATHER_ERROR_LOCATION: reason = "无法获取位置"; break;
        case LW_WEATHER_ERROR_FORECAST: reason = "无法获取天气"; break;
        default: reason = "正在获取天气"; break;
        }
        snprintf(info, sizeof(info), "自动：%s", reason);
    }
    update_label(ui.weather_summary, info);
    update_label(ui.weather_detail, info);
}

static void close_device_panel(lv_event_t *event)
{
    (void)event;
    ui.weather_detail = ui.weather_error = ui.backup_detail = ui.backup_report = ui.more_error = NULL;
    for (unsigned i = LW_V5_MORE_EFFECTS; i <= LW_V5_MORE_TEMPERATURE; ++i) ui.controls[i] = NULL;
    for (unsigned i = LW_V5_WEATHER_AUTO; i <= LW_V5_WEATHER_SNOW; ++i) ui.controls[i] = NULL;
    ui.controls[LW_V5_CANCEL] = NULL;
    ui.controls[LW_V5_WIFI_BACKUP_TOGGLE] = ui.controls[LW_V5_WIFI_BACKUP_RETRY] = NULL;
    dismiss_sheet();
}

static const struct {
    const char *title, *caption, *base, *alternate;
    setting_icon_t glyph;
    unsigned flag;
} more_choices[] = {
    {"天气动画", "风动、雨和天气细节", "完整", "轻量", SET_EFFECTS, MORE_REDUCED},
    {"庭院音效", "风声、雨声和雷声", "开启", "关闭", SET_WIND, MORE_MUTE_YARD},
    {"音乐自动播放", "不影响手动播放", "开启", "关闭", SET_MUSIC, MORE_NO_AUTOMUSIC},
    {"温度单位", "用于自动天气", "C", "F", SET_TEMP, MORE_FAHRENHEIT},
};

static void refresh_more(void)
{
    for (unsigned i = 0; i < ARRAY_COUNT(more_choices); ++i) {
        lv_obj_t *button = ui.controls[LW_V5_MORE_EFFECTS + i];
        if (!button) continue;
        const bool alt = (ui.more_flags & more_choices[i].flag) != 0;
        update_button(button, alt ? more_choices[i].alternate : more_choices[i].base);
        if (alt) lv_obj_add_state(button, LV_STATE_CHECKED);
        else lv_obj_remove_state(button, LV_STATE_CHECKED);
    }
}

static void choose_more(lv_event_t *event)
{
    const unsigned i = (unsigned)(intptr_t)lv_event_get_user_data(event);
    if (i >= ARRAY_COUNT(more_choices)) return;
    const unsigned requested = ui.more_flags ^ more_choices[i].flag;
    if (!save_more_flags(requested)) {
        update_label(ui.more_error, "设置未能保存");
        return;
    }
    ui.more_flags = requested;
    update_label(ui.more_error, "");
    lw_v52_scene_audio_set_enabled(!(ui.more_flags & MORE_MUTE_YARD));
    sync_weather(0);
    update_room_music();
    refresh_more();
}

static void open_more_settings(lv_event_t *event)
{
    if (ui.overlay != NULL) return;
    ui.overlay = box(ui.page, 0, 0, WIDTH, HEIGHT, INK, 0);
    lv_obj_set_style_bg_opa(ui.overlay, LV_OPA_40, 0);
    lv_obj_add_flag(ui.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *panel = box(ui.overlay, 104, 45, 816, 510, SHEET, 30);
    label(panel, "更多设置", &lw_font_28, 34, 24, 700, INK);
    for (unsigned i = 0; i < ARRAY_COUNT(more_choices); ++i) {
        const int y = 84 + (int)i * 82;
        lv_obj_t *row = box(panel, 34, y, 748, 71, 0xf3ece4, 20);
        setting_icon(row, more_choices[i].glyph, 14, 14);
        label(row, more_choices[i].title, &lw_font_device_22, 68, 10, 495, INK);
        label(row, more_choices[i].caption, &lw_font_device_18, 68, 39, 490, SOFT);
        lv_obj_t *toggle = button(row, "", 576, 12, 154, 47, MAT, INK, choose_more, i);
        lv_obj_set_style_text_font(lv_obj_get_child(toggle, 0), &lw_font_device_22, 0);
        lv_obj_set_style_radius(toggle, 24, 0);
        lv_obj_set_style_bg_color(toggle, lv_color_hex(0xeedbd4), LV_STATE_CHECKED);
        lv_obj_set_style_bg_color(toggle, lv_color_hex(0xe9cfc6), LV_STATE_CHECKED | LV_STATE_PRESSED);
        ui.controls[LW_V5_MORE_EFFECTS + i] = toggle;
    }
    ui.more_error = label(panel, "", &lw_font_device_18, 34, 454, 520, ROSE);
    ui.controls[LW_V5_CANCEL] = button(panel, "返回", 628, 431, 154, 48, MAT, INK, close_device_panel, 0);
    lv_obj_set_style_radius(ui.controls[LW_V5_CANCEL], 24, 0);
    refresh_more();
    enter_sheet(panel, event);
}

static void weather_icon_offset(void *object, int32_t y)
{
    lv_obj_set_style_translate_y(object, y, 0);
}

static void style_weather_card(unsigned index, bool selected)
{
    lv_obj_t *card = ui.controls[LW_V5_WEATHER_AUTO + index];
    lv_obj_t *check = lv_obj_get_child(card, 1);
    if (selected) {
        lv_obj_add_state(card, LV_STATE_CHECKED);
        lv_obj_remove_flag(check, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_state(card, LV_STATE_CHECKED);
        lv_obj_add_flag(check, LV_OBJ_FLAG_HIDDEN);
    }
}

static void select_weather(lv_event_t *event)
{
    const unsigned choice = (unsigned)(intptr_t)lv_event_get_user_data(event);
    if (choice >= ARRAY_COUNT(weather_choices)) return;
    const unsigned old = ui.weather_choice;
    if (choice == old) {
        update_label(ui.weather_error, "");
        return;
    }
    if (!store_weather(choice)) {
        update_label(ui.weather_error, "设置未能保存");
        return;
    }
    ui.weather_choice = choice;
    lw_weather_set_enabled(choice == 0);
    sync_weather(1);
    update_label(ui.weather_error, "");
    update_label(ui.status, "");
    style_weather_card(old, false);
    style_weather_card(choice, true);
    lv_obj_t *old_icon = lv_obj_get_child(ui.controls[LW_V5_WEATHER_AUTO + old], 2);
    if (lv_anim_delete(old_icon, weather_icon_offset)) weather_icon_offset(old_icon, 0);
    lv_obj_t *icon = lv_obj_get_child(ui.controls[LW_V5_WEATHER_AUTO + choice], 2);
    /* The card remains a fixed touch target. Only the selected icon settles. */
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, icon);
    lv_anim_set_values(&a, -5, 0);
    lv_anim_set_duration(&a, 130);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, weather_icon_offset);
    lv_anim_start(&a);
}

static lv_obj_t *weather_card(lv_obj_t *panel, unsigned index)
{
    static const lv_point_precise_t check_path[] = {{0, 4}, {4, 8}, {11, 0}};
    lv_obj_t *card = box(panel, 34 + (int)(index % 4) * 185, 120 + (int)(index / 4) * 100,
                         175, 86, 0xf2ebe2, 22);
    lv_obj_set_style_bg_color(card, lv_color_hex(0xece0d3), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(card, lv_color_hex(0xf3e3dc), LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(card, lv_color_hex(0xedd7cd), LV_STATE_CHECKED | LV_STATE_PRESSED);
    lv_obj_set_style_outline_color(card, lv_color_hex(0xbc8273), LV_STATE_CHECKED);
    lv_obj_set_style_outline_width(card, 2, LV_STATE_CHECKED);
    lv_obj_set_style_outline_pad(card, -2, LV_STATE_CHECKED);
    label(card, weather_choices[index], &lw_font_device_22, 65, 31, 96, INK);
    lw_v51_motion_press(card);
    lv_obj_t *check = box(card, 146, 7, 22, 22, ROSE, 12);
    stroke(check, check_path, ARRAY_COUNT(check_path), 5, 7, SHEET);
    if (index < ARRAY_COUNT(lw_weather_icons)) {
        lv_obj_t *icon = lv_image_create(card);
        lv_image_set_src(icon, &lw_weather_icons[index]);
        lv_obj_set_pos(icon, 8, 16);
        lv_obj_remove_flag(icon, LV_OBJ_FLAG_CLICKABLE);
    } else {
        lv_obj_t *icon = box(card, 16, 25, 38, 38, 0xdfeaf1, 16);
        static const lv_point_precise_t vertical[] = {{12,0},{12,24}};
        static const lv_point_precise_t diagonal1[] = {{2,6},{22,18}};
        static const lv_point_precise_t diagonal2[] = {{2,18},{22,6}};
        STROKE(icon, vertical, 7, 7, 0x416b85);
        STROKE(icon, diagonal1, 7, 7, 0x416b85);
        STROKE(icon, diagonal2, 7, 7, 0x416b85);
    }
    button_press(card, select_weather, index);
    return card;
}

static void open_weather(lv_event_t *event)
{
    if (ui.overlay != NULL) return;
    ui.overlay = box(ui.page, 0, 0, WIDTH, HEIGHT, INK, 0);
    lv_obj_set_style_bg_opa(ui.overlay, LV_OPA_40, 0);
    lv_obj_add_flag(ui.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *panel = box(ui.overlay, 104, 45, 816, 510, SHEET, 30);
    label(panel, "天气设置", &lw_font_device_22, 34, 28, 660, INK);
    lv_obj_t *badge = box(panel, 34, 66, 730, 36, 0xf4e9e0, 18);
    ui.weather_detail = label(badge, "", &lw_font_device_18, 14, 8, 700, ROSE);
    box(panel, 34, 329, 730, 1, LINE, 0);
    label(panel, "自动模式会使用公网 IP 确定大致位置，获取 Open-Meteo 天气。",
          &lw_font_device_18, 34, 348, 735, SOFT);
    label(panel, "手动天气不联网，客厅和庭院一起切换。", &lw_font_device_18, 34, 383, 735, SOFT);
    ui.weather_error = label(panel, "", &lw_font_device_18, 34, 453, 540, ROSE);
    for (unsigned i = 0; i < ARRAY_COUNT(weather_choices); ++i) {
        ui.controls[LW_V5_WEATHER_AUTO + i] = weather_card(panel, i);
        style_weather_card(i, i == ui.weather_choice);
    }
    ui.controls[LW_V5_CANCEL] = button(panel, "返回", 610, 434, 154, 48, MAT, INK, close_device_panel, 0);
    lv_obj_set_style_radius(ui.controls[LW_V5_CANCEL], 24, 0);
    sync_weather(0);
    enter_sheet(panel, event);
}

static const char *persist_text(lw_persist_result_t value)
{
    switch (value) {
    case LW_PERSIST_PENDING: return "保存中";
    case LW_PERSIST_OK: return "已保存";
    case LW_PERSIST_FAILED: return "保存失败";
    case LW_PERSIST_OFF: return "未开启";
    case LW_PERSIST_NO_CARD: return "无 TF 卡";
    default: return "无记录";
    }
}

static void sync_persistence(void)
{
    if (ui.services.persist_status == NULL || ui.current != LW_V5_SETTINGS) return;
    const lw_persist_status_t status = ui.services.persist_status();
    if (ui.clock_summary != NULL) {
        char text[96];
        lw_ui_clock_t clock;
        if (lw_ui_clock_read(&clock) && clock.source != LW_DAY_SOURCE_DEMO) {
            const char *suffix = status.clock_tf == LW_PERSIST_EMPTY ? (clock.trusted ? "" : " · 待校时") :
                status.clock_tf == LW_PERSIST_PENDING ? " · 写卡中" :
                status.clock_tf == LW_PERSIST_OK ? " · 已存卡" :
                status.clock_tf == LW_PERSIST_NO_CARD ? " · 无 TF 卡" : " · 写卡失败";
            snprintf(text, sizeof(text), "%04d-%02u-%02u  %02u:%02u%s", clock.year,
                     clock.month, clock.day, clock.hour, clock.minute, suffix);
        } else snprintf(text, sizeof(text), "请确认本地时间");
        update_label(ui.clock_summary, text);
    }
    const bool pending = status.wifi_policy == LW_PERSIST_PENDING;
    const bool failed = status.wifi_policy == LW_PERSIST_FAILED ||
                        status.wifi_tf == LW_PERSIST_FAILED;
    lv_obj_t *row_switch = ui.controls[LW_V5_WIFI_BACKUP_SWITCH];
    if (row_switch != NULL) {
        if (pending) lv_obj_add_state(row_switch, LV_STATE_DISABLED);
        else lv_obj_remove_state(row_switch, LV_STATE_DISABLED);
        if (lv_obj_has_state(row_switch, LV_STATE_CHECKED) != status.wifi_backup_enabled) {
            if (status.wifi_backup_enabled) lv_obj_add_state(row_switch, LV_STATE_CHECKED);
            else lv_obj_remove_state(row_switch, LV_STATE_CHECKED);
            lv_obj_set_style_bg_color(ui.backup_track, lv_color_hex(status.wifi_backup_enabled ? ROSE : LINE), 0);
            lv_obj_set_x(ui.backup_knob, status.wifi_backup_enabled ? 39 : 5);
        }
        update_label(ui.backup_summary, ui.backup_request_rejected ? "当前无法保存，请重试" :
                     pending || status.wifi_tf == LW_PERSIST_PENDING ? "保存中" :
                     status.wifi_tf == LW_PERSIST_NO_CARD ? "无 TF 卡" :
                     failed ? "保存失败" :
                     !status.wifi_backup_enabled ? "未开启" :
                     status.wifi_tf == LW_PERSIST_OK ? "已开启 · 已保存" : "已开启 · 无记录");
    }
    if (ui.backup_detail == NULL) return;
    char detail[96];
    snprintf(detail, sizeof(detail), "机身：%s    TF 卡：%s",
             persist_text(status.wifi_nvs), persist_text(status.wifi_tf));
    update_label(ui.backup_detail, detail);
    const char *report = ui.backup_request_rejected ? "当前无法保存，请重试" :
        pending ? "正在更新备份设置" :
        status.wifi_policy == LW_PERSIST_FAILED ? "未完成，请检查原来的 TF 卡再重试" :
        status.wifi_backup_enabled ? "备份已开启" : "备份未开启";
    update_label(ui.backup_report, report);
    lv_obj_t *toggle = ui.controls[LW_V5_WIFI_BACKUP_TOGGLE];
    if (toggle != NULL) {
        if (status.wifi_backup_enabled) lv_obj_add_flag(toggle, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(toggle, LV_OBJ_FLAG_HIDDEN);
        if (pending) lv_obj_add_state(toggle, LV_STATE_DISABLED);
        else lv_obj_remove_state(toggle, LV_STATE_DISABLED);
    }
    lv_obj_t *retry = ui.controls[LW_V5_WIFI_BACKUP_RETRY];
    if (retry != NULL) {
        /* Retrying from NVS is safe only when it contains the current,
         * DHCP-confirmed credential. Otherwise ask the user to reconnect. */
        if (status.wifi_backup_enabled && !pending && status.wifi_nvs == LW_PERSIST_OK &&
            (status.wifi_tf == LW_PERSIST_FAILED || status.wifi_tf == LW_PERSIST_NO_CARD))
            lv_obj_remove_flag(retry, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(retry, LV_OBJ_FLAG_HIDDEN);
    }
}

static void confirm_wifi_backup(lv_event_t *event)
{
    (void)event;
    const lw_persist_status_t status = ui.services.persist_status();
    if (status.wifi_policy == LW_PERSIST_PENDING || status.wifi_backup_enabled) return;
    ui.backup_request_rejected = !ui.services.wifi_backup_set(true);
    sync_persistence();
}

static void switch_wifi_backup(lv_event_t *event)
{
    if (ui.overlay != NULL) return;
    const lw_persist_status_t status = ui.services.persist_status();
    if (status.wifi_policy == LW_PERSIST_PENDING) return;
    if (!status.wifi_backup_enabled) {
        open_wifi_backup(event); /* Explicit consent before writing the password. */
    } else {
        ui.backup_request_rejected = !ui.services.wifi_backup_set(false);
        sync_persistence();
    }
}

static void retry_wifi_backup(lv_event_t *event)
{
    (void)event;
    ui.backup_request_rejected = !ui.services.wifi_backup_retry();
    sync_persistence();
}

static void open_wifi_backup(lv_event_t *event)
{
    if (ui.overlay != NULL || ui.services.wifi_backup_set == NULL || ui.services.persist_status == NULL) return;
    const bool confirm = lv_event_get_target_obj(event) == ui.controls[LW_V5_WIFI_BACKUP_SWITCH];
    ui.overlay = box(ui.page, 0, 0, WIDTH, HEIGHT, INK, 0);
    lv_obj_set_style_bg_opa(ui.overlay, LV_OPA_40, 0);
    lv_obj_add_flag(ui.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *panel = box(ui.overlay, 105, 92, 814, 416, SHEET, 8);
    label(panel, "TF 卡 Wi-Fi 备份", &lw_font_device_22, 35, 25, 710, INK);
    ui.backup_detail = label(panel, "", &lw_font_device_22, 35, 83, 710, ROSE);
    label(panel, "启用后，TF 卡保存最近一次成功连接的 Wi-Fi。", &lw_font_device_22, 35, 139, 740, INK);
    label(panel, "密码以明文储存，拿到卡的人可以查看。", &lw_font_device_22, 35, 183, 740, ROSE);
    label(panel, "仅在你专用的 TF 卡上开启，不要分享备份文件。", &lw_font_device_18, 35, 228, 740, SOFT);
    ui.backup_report = label(panel, "", &lw_font_device_18, 35, 275, 740, ROSE);
    ui.controls[LW_V5_CANCEL] = button(panel, "返回", 441, 322, 134, 55, MAT, INK,
                                       close_device_panel, 0);
    if (confirm) {
        ui.controls[LW_V5_WIFI_BACKUP_TOGGLE] = button(panel, "开启备份", 592, 322, 187, 55,
            ROSE, SHEET, confirm_wifi_backup, 0);
        lv_obj_set_style_text_font(lv_obj_get_child(ui.controls[LW_V5_WIFI_BACKUP_TOGGLE], 0),
                                   &lw_font_device_22, 0);
    }
    if (ui.services.wifi_backup_retry != NULL) {
        ui.controls[LW_V5_WIFI_BACKUP_RETRY] = button(panel, "重试备份", 35, 322, 187, 55,
            MAT, INK, retry_wifi_backup, 0);
        lv_obj_set_style_text_font(lv_obj_get_child(ui.controls[LW_V5_WIFI_BACKUP_RETRY], 0),
                                   &lw_font_device_22, 0);
    }
    sync_persistence();
    enter_sheet(panel, event);
}

static struct {
    edit_kind_t kind;
    lw_date_t date;
    unsigned hour, minute, interval_index;
    bool night_auto, night_photo;
    lv_obj_t *values[5], *error, *night_auto_button, *night_photo_button;
} edit;

static void refresh_editor(void)
{
    const unsigned values[] = {(unsigned)edit.date.year, (unsigned)edit.date.month,
                               (unsigned)edit.date.day, edit.hour, edit.minute};
    for (unsigned i = 0; i < ARRAY_COUNT(values); ++i) {
        if (edit.values[i] == NULL) continue;
        char value[32];
        if (edit.kind == EDIT_INTERVAL) snprintf(value, sizeof(value), "%u 秒", intervals[edit.interval_index]);
        else snprintf(value, sizeof(value), "%02u", values[i]);
        update_label(edit.values[i], value);
    }
    update_button(edit.night_auto_button, edit.night_auto ? "自动开启 · 开" : "自动开启 · 关");
    update_button(edit.night_photo_button, edit.night_photo ? "显示照片 · 开" : "显示照片 · 关");
}

static int wrap(int value, int low, int high)
{
    if (value < low) return high;
    if (value > high) return low;
    return value;
}

static void adjust_editor(lv_event_t *event)
{
    const int action = (int)(intptr_t)lv_event_get_user_data(event);
    const int delta = action < 0 ? -1 : 1;
    switch (action * delta) {
    case 1: edit.date.year = wrap(edit.date.year + delta, 1970, 2200); break;
    case 2: edit.date.month = wrap(edit.date.month + delta, 1, 12); break;
    case 3: edit.date.day = wrap(edit.date.day + delta, 1, lw_days_in_month(edit.date.year, edit.date.month)); break;
    case 4: edit.hour = (unsigned)wrap((int)edit.hour + delta, 0, 23); break;
    case 5: edit.minute = (unsigned)wrap((int)edit.minute + delta, 0, 59); break;
    case 6: edit.interval_index = (unsigned)wrap((int)edit.interval_index + delta, 0, (int)ARRAY_COUNT(intervals) - 1); break;
    case 7: edit.night_auto = !edit.night_auto; break;
    case 8: edit.night_photo = !edit.night_photo; break;
    }
    const int last_day = lw_days_in_month(edit.date.year, edit.date.month);
    if (edit.date.day > last_day) edit.date.day = last_day;
    refresh_editor();
}

static void finish_editor(lv_event_t *event)
{
    const bool confirm = (intptr_t)lv_event_get_user_data(event) != 0;
    if (confirm) {
        bool saved;
        if (edit.kind == EDIT_TIME) {
            saved = lw_ui_clock_set_manual(edit.date, edit.hour, edit.minute);
            if (saved && ui.services.persist_status == NULL) {
                const unsigned char draft[] = {1, (unsigned char)edit.date.year, (unsigned char)(edit.date.year >> 8),
                    (unsigned char)edit.date.month, (unsigned char)edit.date.day,
                    (unsigned char)edit.hour, (unsigned char)edit.minute};
                (void)store_blob("lwclockdraft", draft, sizeof(draft));
            }
        } else {
            preferences_t prefs = ui.prefs;
            if (edit.kind == EDIT_ANNIVERSARY) prefs.anniversary = edit.date;
            if (edit.kind == EDIT_INTERVAL) prefs.interval = intervals[edit.interval_index];
            if (edit.kind == EDIT_NIGHT) {
                prefs.night_photo = edit.night_photo;
                prefs.night_auto = edit.night_auto;
                prefs.night_start = edit.hour * 60 + edit.minute;
            }
            saved = save_preferences(prefs);
            if (saved && edit.kind == EDIT_NIGHT) ui.night_override = false;
        }
        if (!saved) {
            update_label(edit.error, "设置未能保存，请重试。");
            return;
        }
    }
    if (!ui.home_mode) {
        paint_page(LW_V5_SETTINGS);
        return;
    }
    ui.controls[LW_V5_CANCEL] = ui.controls[LW_V5_CONFIRM] = NULL;
    if (confirm) {
        static const lw_v5_control_t rows[] = {
            LW_V5_SET_TIME, LW_V5_SET_ANNIVERSARY, LW_V5_SET_INTERVAL, LW_V5_SET_NIGHT
        };
        lv_obj_t *row = ui.controls[rows[edit.kind]];
        if (row != NULL) {
            char value[72];
            setting_value(edit.kind, value);
            update_label(lv_obj_get_child(row, 1), value);
        }
        sync_persistence();
    }
    dismiss_sheet();
}

static void field(lv_obj_t *parent, const char *name, int index, int action, int x, int width)
{
    center_label(parent, name, &lw_font_18, x, 104, width, SOFT);
    lv_obj_t *up = button(parent, "+", x, 141, width, 50, MAT, INK, NULL, 0);
    lv_obj_t *down = button(parent, "-", x, 261, width, 50, MAT, INK, NULL, 0);
    lv_obj_add_event_cb(up, adjust_editor, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)action);
    lv_obj_add_event_cb(up, adjust_editor, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)action);
    lv_obj_add_event_cb(down, adjust_editor, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)-action);
    lv_obj_add_event_cb(down, adjust_editor, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)-action);
    edit.values[index] = center_label(parent, "", action == 6 ? &lw_font_28 : &lw_font_44,
                                      x, action == 6 ? 210 : 195, width, INK);
}

static void editor_date_from_clock(void)
{
    lw_ui_clock_t clock;
    if (lw_ui_clock_read(&clock) && clock.source != LW_DAY_SOURCE_DEMO) {
        edit.date = (lw_date_t){clock.year, (int)clock.month, (int)clock.day};
        edit.hour = clock.hour;
        edit.minute = clock.minute;
    }
    if (lw_date_valid(edit.date)) return;
    unsigned char draft[7];
    if (ui.services.persist_status == NULL && read_blob("lwclockdraft", draft, sizeof(draft)) && draft[0] == 1 && draft[5] < 24 && draft[6] < 60) {
        edit.date = (lw_date_t){draft[1] | (draft[2] << 8), draft[3], draft[4]};
        edit.hour = draft[5];
        edit.minute = draft[6];
    }
    if (!lw_date_valid(edit.date)) {
        edit.date = (lw_date_t){2026, 1, 1};
        edit.hour = 12;
        edit.minute = 0;
    }
}

static void open_editor(lv_event_t *event)
{
    if (ui.overlay != NULL) return;
    memset(&edit, 0, sizeof(edit));
    edit.kind = (edit_kind_t)(intptr_t)lv_event_get_user_data(event);
    editor_date_from_clock();
    if (edit.kind == EDIT_ANNIVERSARY && lw_date_valid(anniversary_date())) edit.date = anniversary_date();
    if (edit.kind == EDIT_NIGHT) {
        edit.hour = ui.prefs.night_start / 60;
        edit.minute = ui.prefs.night_start % 60;
        edit.night_auto = ui.prefs.night_auto;
        edit.night_photo = ui.prefs.night_photo;
    }
    for (unsigned i = 0; i < ARRAY_COUNT(intervals); ++i) {
        if (ui.prefs.interval == intervals[i]) edit.interval_index = i;
    }
    ui.overlay = box(ui.page, 0, 0, WIDTH, HEIGHT, INK, 0);
    lv_obj_set_style_bg_opa(ui.overlay, LV_OPA_40, 0);
    lv_obj_add_flag(ui.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *panel = box(ui.overlay, 105, 58, 814, 484, SHEET, 8);
    const char *const titles[] = {"设置本地时间", "设置纪念日", "照片轮播", "夜间模式"};
    label(panel, titles[edit.kind], &lw_font_28, 34, 26, 720, INK);
    if (edit.kind == EDIT_TIME) {
        label(panel, "断电后请重新确认时间。", &lw_font_18, 35, 68, 710, SOFT);
    }
    if (edit.kind == EDIT_TIME || edit.kind == EDIT_ANNIVERSARY) {
        int first = edit.kind == EDIT_TIME ? 35 : 186;
        field(panel, "年", 0, 1, first, 130);
        field(panel, "月", 1, 2, first + 150, 130);
        field(panel, "日", 2, 3, first + 300, 130);
    }
    if (edit.kind == EDIT_TIME || edit.kind == EDIT_NIGHT) {
        int first = edit.kind == EDIT_TIME ? 485 : 72;
        field(panel, "时", 3, 4, first, 130);
        field(panel, "分", 4, 5, first + 150, 130);
    }
    if (edit.kind == EDIT_INTERVAL) field(panel, "切换间隔", 0, 6, 300, 214);
    if (edit.kind == EDIT_NIGHT) {
        edit.night_auto_button = button(panel, "", 435, 141, 265, 50, MAT, INK, adjust_editor, 7);
        edit.night_photo_button = button(panel, "", 435, 261, 265, 50, MAT, INK, adjust_editor, 8);
    }
    box(panel, 34, 360, 746, 1, LINE, 0);
    edit.error = label(panel, "", &lw_font_18, 35, 405, 370, ROSE);
    ui.controls[LW_V5_CANCEL] = button(panel, "取消", 482, 394, 116, 56, SHEET, SOFT, finish_editor, 0);
    ui.controls[LW_V5_CONFIRM] = button(panel, "保存", 623, 394, 156, 56, ROSE, SHEET, finish_editor, 1);
    refresh_editor();
    enter_sheet(panel, event);
}

static bool blocked_for_life(void)
{
    return ui.blank || ui.overlay || lw_v51_controls_active() ||
           lw_v51_gift_active() || lw_v51_memoir_active() ||
           (ui.room_mounted && lw_v51_room_dock_visible());
}
static void activate_life(void)
{
    ui.lamp_warm=lw_v6_lamp_on(0);
    if (ui.current==LW_V5_HOME || ui.current==LW_V5_NIGHT || ui.current==LW_V5_COURTYARD)
        paint_page(ui.current);
}
static void present_life(lw_v5_page_t page)
{
    if (page==LW_V5_COURTYARD) ui.courtyard_return=ui.current==LW_V5_NIGHT?LW_V5_NIGHT:LW_V5_HOME;
    if (page==LW_V5_HOME && ui.current==LW_V5_COURTYARD) page=ui.courtyard_return;
    paint_page(page);
}

static bool start(lw_system_t *system, const char *resource_root, bool home_mode,
                  const lw_v51_services_t *services)
{
    if (ui.root != NULL || lv_screen_active() == NULL) return false;
    ui.system = system;
    ui.resource_root = resource_root;
    lw_sfx_init(resource_root);
    effect_audio_policy();
    ui.home_mode = home_mode;
    ui.courtyard_available = home_mode && lw_v51_courtyard_available(resource_root);
    if (services != NULL) ui.services = *services;
    control_hooks.sync_time = ui.services.sync_time;
    control_hooks.persist_status = ui.services.persist_status;
    ui.viewer_return = LW_V5_HOME;
    ui.root = box(lv_screen_active(), 0, 0, WIDTH, HEIGHT, PAPER, 0);
    load_preferences();
    if (home_mode) {
        lw_v52_life_init(&ui.life, lv_tick_get() ^ UINT32_C(0x6f6d6509));
        lw_resident_brain_init(&ui.resident_brain);
        lw_v6_hooks_t hooks={blocked_for_life,activate_life,life_diary_open,present_life};
        if (!lw_v6_runtime_begin(ui.root,resource_root,ui.courtyard_available,hooks) &&
            lw_resident_link_start_configured(resource_root)) {
            for (unsigned actor = 0; actor < 2u; ++actor) {
                lw_v51_room_decision_enable(actor, true);
                lw_v52_wardrobe_ai_enable(actor, true);
            }
        }
        ui.weather_choice = load_weather();
#ifndef ESP_PLATFORM
        /* Isolated native experiments use the injected weather service.
         * Never change a user's persisted setting or enable device GNSS/IP. */
        if (lw_v6_host_testing()) ui.weather_choice=0;
#endif
        ui.more_flags = load_more_flags();
        lw_v52_scene_audio_set_enabled(!(ui.more_flags & MORE_MUTE_YARD));
        lw_env_neutral(lw_environment_shared());
        lw_weather_set_enabled(ui.weather_choice == 0);
        sync_weather(1);
    }
    lw_v5_photos_reset(resource_root);
    load_content_font(resource_root);
    lw_v5_reminders_start(ui.root);
    paint_page(LW_V5_HOME);
    ui.timer = lv_timer_create(tick, 1000, NULL);
    if (ui.timer != NULL) {
        if (home_mode) {
            if (music_available()) lw_v51_gift_audio(toggle_room_music, music_playing);
            (void)lw_v51_gift_start(ui.root, resource_root, gift_open_letter, gift_enter_home);
            update_room_music();
        }
        return true;
    }
    lw_v5_stop();
    return false;
}

bool lw_v5_start(lw_system_t *system, const char *resource_root)
{
    return start(system, resource_root, false, NULL);
}

bool lw_v51_start(lw_system_t *system, const char *resource_root, const lw_v51_services_t *services)
{
    return start(system, resource_root, true, services);
}

void lw_v5_stop(void)
{
    lw_sfx_stop_loop();
    lw_sfx_set_enabled(false);
    if (ui.root == NULL) return;
    if (ui.home_mode) {
        lw_v6_runtime_stop();
        lw_weather_set_enabled(false);
        lw_v51_controls_close();
        lw_v51_courtyard_close();
        lw_v51_gift_stop();
        lw_v5_photos_wall_cancel();
        lw_v51_room_shutdown();
        if (ui.music_playing && ui.services.music != NULL) (void)ui.services.music(false);
        if (ui.blank != NULL && ui.services.screen != NULL) ui.services.screen(false);
    }
    if (dim_backlight(ui.current)) change_backlight(false);
    if (ui.timer != NULL) lv_timer_delete(ui.timer);
    lw_v5_reminders_stop();
    lv_obj_delete(ui.root);
    lw_v51_ime_reset();
    lw_v5_photos_release();
#if LV_USE_FS_MEMFS
    if (ui.content_font != NULL) lv_binfont_destroy(ui.content_font);
#endif
    memset(&ui, 0, sizeof(ui));
}

lv_obj_t *lw_v5_root(void) { return ui.root; }
lw_v5_page_t lw_v5_page(void) { return ui.current; }
lv_obj_t *lw_v5_control(lw_v5_control_t control)
{
    if (control < 0 || control >= LW_V5_CONTROL_COUNT) return NULL;
    if (!ui.room_mounted) return ui.controls[control];
    switch (control) {
    case LW_V5_OPEN_ALBUM: return lw_v51_room_control(LW_V51_ROOM_ALBUM);
    case LW_V5_LIFE_DIARY: return lw_v51_room_control(LW_V51_ROOM_DIARY);
    case LW_V5_OPEN_LETTER: return lw_v51_room_control(LW_V51_ROOM_LETTER);
    case LW_V5_OPEN_REMINDERS: return lw_v51_room_control(LW_V51_ROOM_REMINDERS);
    case LW_V5_OPEN_SETTINGS: return lw_v51_room_control(LW_V51_ROOM_SETTINGS);
    case LW_V5_OPEN_NIGHT: return lw_v51_room_control(LW_V51_ROOM_NIGHT);
    case LW_V5_OPEN_COURTYARD: return lw_v51_room_control(LW_V51_ROOM_COURTYARD);
    default: return ui.controls[control];
    }
}
lv_obj_t *lw_v5_letter_scroll(void) { return ui.letter_scroll; }
unsigned lw_v5_photo_index(void) { return lw_v5_photos_index(); }
size_t lw_v5_photo_bytes(void)
{
    const lv_image_dsc_t *image = lw_v5_photos_image();
    return image != NULL ? image->data_size : 0;
}
bool lw_v5_photo_paused(void) { return ui.paused; }

#ifndef ESP_PLATFORM
unsigned lw_v51_resident_book_entries(unsigned actor)
{
    unsigned count = 0;
    if (actor > 1u) return 0;
    const unsigned entries = lw_resident_brain_diary_count(&ui.resident_brain, actor);
    for (unsigned i = 0; i < entries; ++i) {
        const lw_resident_brain_event_t *event = lw_resident_brain_memory(&ui.resident_brain, actor, i);
        if (event && event->actor == actor && event->kind == LW_BRAIN_BOOK_RETURNED) ++count;
    }
    return count;
}
#endif
