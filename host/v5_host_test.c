/* Real LVGL windowless pointer tests and native framebuffer evidence. SPDX-License-Identifier: MIT */
#include "v5_host_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#include "host_display.h"
#include "host_runtime.h"
#include "lw_assets.h"
#include "lw_content.h"
#include "lw_ui_clock.h"
#include "lw_v5.h"
#include "lw_v51_controls.h"
#include "lw_environment.h"
#include "lw_v51_courtyard.h"
#include "lw_sfx.h"
#include "lw_v52_effects.h"
#include "lw_v52_loop_clock.h"
#include "lw_v52_gust_clock.h"
#include "lw_v52_weather_art.h"
#include "lw_v52_scene_nav.h"
#include "lw_v51_gift.h"
#include "lw_v51_motion.h"
#include "lw_v51_room.h"
#include "lw_v51_perf.h"
#include "lw_v5_reminders_ui.h"
#include "lw_v51_ime.h"
#include "src/misc/lv_text_private.h"

static unsigned s_checks, s_failures;
static lw_v51_perf_t cat_bed_perf;

static uint64_t cat_bed_clock_us(void)
{
    return (uint64_t)(host_wall_ms()*1000.0);
}

static void wait_for_asset_worker(unsigned ms)
{
#ifdef _WIN32
    Sleep(ms);
#else
    (void)nanosleep(&(struct timespec){.tv_sec = (time_t)(ms / 1000),
                                     .tv_nsec = (long)(ms % 1000) * 1000000L}, NULL);
#endif
}

static void expect(bool value, const char *description)
{
    ++s_checks;
    if (!value) {
        ++s_failures;
        fprintf(stderr, "FAIL %s\n", description);
    }
}

static void tap(int x, int y)
{
    lw_host_pointer_t *pointer = lw_host_pointer();
    pointer->x = x;
    pointer->y = y;
    pointer->pressed = true;
    v5_host_test_advance(55);
    pointer->pressed = false;
    v5_host_test_advance(80);
}

static void swipe_photo_left(void)
{
    lw_host_pointer_t *pointer = lw_host_pointer();
    pointer->x = 490;
    pointer->y = 270;
    pointer->pressed = true;
    v5_host_test_advance(30);
    for (unsigned i = 0; i < 10; ++i) {
        pointer->x -= 22;
        v5_host_test_advance(30);
    }
    pointer->pressed = false;
    v5_host_test_advance(60);
}

static void control(lw_v5_control_t control_id)
{
    lv_obj_t *object = lw_v5_control(control_id);
    expect(object != NULL, "visible navigation control is present");
    if (!object) {
        return;
    }
    lv_area_t area;
    lv_obj_update_layout(object);
    lv_obj_get_coords(object, &area);
    tap((area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2);
}

static bool has_label(lv_obj_t *root, const char *text)
{
    if (!root) {
        return false;
    }
    if (lv_obj_check_type(root, &lv_label_class) && strcmp(lv_label_get_text(root), text) == 0) {
        return true;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i) {
        if (has_label(lv_obj_get_child(root, (int32_t)i), text)) {
            return true;
        }
    }
    return false;
}

static unsigned active_timers(void)
{
    unsigned count = 0;
    for (lv_timer_t *t = lv_timer_get_next(NULL); t; t = lv_timer_get_next(t)) {
        ++count;
    }
    return count;
}

static void screenshot(const char *out, const char *name)
{
    char path[768];
    lw_host_pointer_t *pointer = lw_host_pointer();
    pointer->x = 0;
    pointer->y = 0;
    lv_refr_now(NULL);
    bool saved = snprintf(path, sizeof(path), "%s/%s.bmp", out, name) < (int)sizeof(path) &&
                 lw_host_screenshot_bmp(path) == 0;
    expect(saved, name);
}

static void photos_and_letter(const char *out)
{
    const lw_content_t *content = lw_content_get();
    expect(content->photo_count >= 2, "both public test photos arrived in the device index");
    expect(lw_v5_photo_bytes() > 0, "startup decodes a photo");
    size_t landscape = lw_v5_photo_bytes();
    unsigned first = lw_v5_photo_index();
    v5_host_test_advance(16000);
    expect(lw_v5_photo_index() != first && lw_v5_photo_bytes() != landscape, "automatic rotation shows portrait");
    control(LW_V5_PAUSE);
    unsigned paused = lw_v5_photo_index();
    v5_host_test_advance(16000);
    expect(lw_v5_photo_paused() && lw_v5_photo_index() == paused, "pause stops rotation");
    control(LW_V5_PAUSE);
    expect(!lw_v5_photo_paused(), "rotation resumes");

    control(LW_V5_PHOTO);
    expect(lw_v5_page() == LW_V5_FULLSCREEN, "tap the home photo to start full screen");
    screenshot(out, "02-full-screen");
    swipe_photo_left();
    lv_obj_t *next = lw_v5_control(LW_V5_NEXT);
    expect(lw_v5_photo_index() != paused && lw_v5_photo_bytes() == landscape && next &&
           lv_obj_has_flag(lv_obj_get_parent(next), LV_OBJ_FLAG_HIDDEN), "swipe rotates without revealing controls");
    control(LW_V5_PHOTO);
    control(LW_V5_NEXT);
    expect(lw_v5_photo_index() == paused, "touch reveals the working next control");
    control(LW_V5_NEXT);
    control(LW_V5_BACK);
    expect(lw_v5_page() == LW_V5_HOME, "full-screen return goes home");
    control(LW_V5_OPEN_ALBUM);
    expect(lw_v5_page() == LW_V5_ALBUM, "album entry opens");
    screenshot(out, "03-album");
    swipe_photo_left();
    expect(lw_v5_photo_index() == paused && lw_v5_page() == LW_V5_ALBUM, "album swipe stays in the album");
    control(LW_V5_BACK);

    control(LW_V5_OPEN_LETTER);
    expect(lw_v5_page() == LW_V5_LETTER && lw_v5_photo_bytes() == 0, "letter opens and releases photo");
    expect(content->letter_count && strlen(content->letters[0].body) >= 9000 &&
           has_label(lw_v5_root(), content->letters[0].body), "complete long letter is rendered");
    lv_obj_t *letter = lw_v5_letter_scroll();
    expect(letter && lv_obj_get_scroll_bottom(letter) > 2000, "letter can scroll several pages");
    screenshot(out, "04-letter");
    if (letter) {
        lv_obj_scroll_by(letter, 0, -lv_obj_get_scroll_bottom(letter), LV_ANIM_OFF);
        lv_obj_update_layout(letter);
        expect(lv_obj_get_scroll_y(letter) > 2000 && lv_obj_get_scroll_bottom(letter) <= 1,
               "last lines and signature are reachable");
        screenshot(out, "05-letter-end");
    }
    control(LW_V5_BACK);
}

static void choose_first_nihao_candidate(void)
{
    tap(597, 486);   /* n */
    tap(689, 342);   /* i */
    tap(579, 409);   /* h */
    tap(184, 409);   /* a */
    tap(768, 342);   /* o */
    tap(197, 270);   /* first candidate, 你 */
}

static void reminder_editor(const char *out, bool sample)
{
    control(LW_V5_OPEN_REMINDERS);
    tap(861, 535);
    expect(has_label(lw_v5_root(), "保存提醒"), "tap opens a new reminder editor");
    tap(863, 195);
    choose_first_nihao_candidate();
    tap(925, 55);
    expect(!lw_v51_ime_active() && has_label(lw_v5_root(), "你"),
           "device keyboard composes a Chinese title");
    tap(130, 195);
    expect(has_label(lw_v5_root(), "喝水"), "select a Chinese reminder title");
    screenshot(out, "06-reminder-editor");
    tap(870, 520);
    expect(!has_label(lw_v5_root(), "保存提醒") && has_label(lw_v5_root(), "喝水"), "save creates the reminder");
    tap(400, sample ? 218 : 151);
    expect(has_label(lw_v5_root(), "编辑提醒"), "open saved reminder for editing");
    tap(250, 195);
    tap(870, 319);
    tap(870, 520);
    expect(has_label(lw_v5_root(), "吃药"), "edit reminder title and minute");
    tap(400, sample ? 218 : 151);
    tap(288, 520);
    tap(288, 520);
    expect(!has_label(lw_v5_root(), "吃药"), "delete reminder with confirmation");
    tap(877, 66);
}

/* The room needs free Chinese text, which means a real input method rather
 * than a grid of preselected characters. The dictionary is generated from
 * mozillazg/pinyin-data, so these checks guard the generator more than LVGL. */
extern lv_pinyin_dict_t lw_v51_pinyin_dict[];

static const char *pinyin_lookup(const char *py)
{
    for (const lv_pinyin_dict_t *row = lw_v51_pinyin_dict; row->py != NULL; ++row) {
        if (strcmp(row->py, py) == 0) return row->py_mb;
    }
    return NULL;
}

typedef struct {
    unsigned accepted;
    char title[LW_V5_REMINDER_TITLE_BYTES];
} ime_result_t;

static void remember_ime_result(void *context, const char *title)
{
    ime_result_t *result = context;
    ++result->accepted;
    snprintf(result->title, sizeof(result->title), "%s", title);
}

static void chinese_input(const char *root, const char *out)
{
    const char *hello = pinyin_lookup("nihao");
    expect(hello != NULL && strstr(hello, "你") != NULL,
           "the dictionary knows how to spell hello");
    const char *shui = pinyin_lookup("shui");
    expect(shui != NULL && strstr(shui, "水") != NULL,
           "single syllables carry their characters");
    const char *qianqian = pinyin_lookup("qianqian");
    expect(qianqian != NULL && strcmp(qianqian, "倩倩") == 0,
           "her name is a phrase in the table");

    ime_result_t result = {0};
    lw_v51_ime_open(lw_v5_root(), "", "写一句提醒", remember_ime_result, &result);
    expect(lw_v51_ime_active(), "the writing sheet opens over the room");
    choose_first_nihao_candidate();
    expect(lw_v51_ime_uses_card_font() == (root != NULL), "the typing font follows the card fixture");
    lv_obj_t *typed = lw_v51_ime_field();
    const char *composed = typed != NULL ? lv_textarea_get_text(typed) : "";
    expect(composed != NULL && strncmp(composed, "你", strlen("你")) == 0,
           "picking a candidate writes it into the field");
    char picked[LW_V5_REMINDER_TITLE_BYTES];
    snprintf(picked, sizeof(picked), "%s", composed);
    screenshot(out, "17-chinese-input");
    tap(925, 55);
    expect(result.accepted == 1 && strcmp(result.title, picked) == 0,
           "accepting preserves the composed UTF-8 text after closing the sheet");
    expect(!lw_v51_ime_active() && lw_v51_ime_field() == NULL && lw_v51_ime_keyboard() == NULL,
           "closing the sheet clears its field and keyboard handles");

    lw_v51_ime_open(lw_v5_root(), "", NULL, remember_ime_result, &result);
    const char overlong[] = "你你你你你你你你你你你你你你你你你你你你你你你你你你你你你你你你";
    lv_textarea_set_text(lw_v51_ime_field(), overlong);
    tap(925, 55);
    expect(lw_v51_ime_active() && result.accepted == 1 &&
           strcmp(lv_textarea_get_text(lw_v51_ime_field()), overlong) == 0,
           "an overlong Chinese title stays intact for editing");
    (void)lv_obj_send_event(lw_v51_ime_field(), LV_EVENT_CANCEL, NULL);
    expect(!lw_v51_ime_active() && result.accepted == 1, "keyboard cancel discards the edit");

    if (root != NULL) {
        const lv_font_t *display_font = lw_v51_ime_display_font("酿");
        lv_font_glyph_dsc_t glyph;
        expect(display_font != lw_v5_body_font() &&
               lv_font_get_glyph_dsc(display_font, &glyph, 0x917f, 0) && !glyph.is_placeholder,
               "a typed character outside the built-in subset stays readable in a reminder title");
    }
}

static void night_and_alert(const char *out, bool sample)
{
    control(LW_V5_OPEN_NIGHT);
    expect(lw_v5_page() == LW_V5_NIGHT, "enter dark desktop");
    screenshot(out, "08-night");
    if (sample) {
        const lw_date_t date = {2026, 11, 28};
        unsigned before = v5_host_test_chimes();
        v5_host_test_clock(date, 20, 30, false);
        v5_host_test_advance(1200);
        expect(v5_host_test_chimes() == before, "invalid time does not trigger reminders");
        v5_host_test_clock(date, 20, 30, true);
        v5_host_test_advance(1200);
        expect(v5_host_test_chimes() == before + 1 &&
               has_label(lv_layer_top(), "给花浇水（示例）"), "imported reminder fires over night clock and chimes");
        screenshot(out, "07-reminder-alert");
        tap(545, 407);
        expect(!has_label(lv_layer_top(), "给花浇水（示例）"), "snooze closes the active reminder");
        v5_host_test_clock(date, 20, 36, true);
        v5_host_test_advance(1200);
        expect(v5_host_test_chimes() == before + 2, "snoozed reminder returns");
        tap(697, 407);
        v5_host_test_clock(date, 20, 29, true);
        v5_host_test_advance(1200);
        v5_host_test_clock(date, 20, 36, true);
        v5_host_test_advance(1200);
        expect(v5_host_test_chimes() == before + 2, "acknowledgement survives time rollback");
    }
    control(LW_V5_BACK);
    expect(lw_v5_page() == LW_V5_HOME, "touch wakes the normal desktop");
}

int v5_host_test(const char *root, const char *out, bool render_only)
{
    bool sample = root != NULL;
    v5_host_test_advance(1200);
    expect(lw_v5_page() == LW_V5_HOME && has_label(lw_v5_root(), "20:27"), "startup shows the desktop and trusted time");
    screenshot(out, "01-desktop");
    const char *corrupt = getenv("LW_TEST_CORRUPT_PHOTO");
    if (sample && corrupt && *corrupt) {
        expect(lw_v5_photo_index() == 1 && lw_v5_photo_bytes() > 0, "first corrupt photo is skipped");
        return s_failures != 0;
    }
    if (sample) {
        char counter[64];
        snprintf(counter, sizeof(counter), "在一起  %d  天",
                 lw_days_between(lw_content_get()->anniversary, (lw_date_t){2026, 11, 28}));
        expect(has_label(lw_v5_root(), counter), "anniversary counter uses the imported date");
        photos_and_letter(out);
    } else {
        expect(lw_v5_photo_bytes() == 0 && has_label(lw_v5_root(), "导入照片后会显示在这里"),
               "empty media produces an empty photo frame");
        control(LW_V5_OPEN_LETTER);
        expect(has_label(lw_v5_root(), "还没有收到信"), "letter with no media has a usable empty state");
        control(LW_V5_BACK);
    }
    reminder_editor(out, sample);
    night_and_alert(out, sample);

    control(LW_V5_OPEN_SETTINGS);
    lv_obj_t *brightness = lw_v5_control(LW_V5_SET_BRIGHTNESS);
    int32_t old_brightness = brightness ? lv_slider_get_value(brightness) : -1;
    control(LW_V5_SET_BRIGHTNESS);
    expect(brightness && lv_slider_get_value(brightness) != old_brightness, "simulated brightness adjusts");

    control(LW_V5_SET_INTERVAL);
    tap(512, 224);
    control(LW_V5_CONFIRM);
    expect(has_label(lw_v5_root(), "每 30 秒切换"), "change and save the photo interval");

    lw_ui_clock_t clock;
    unsigned minute = lw_ui_clock_read(&clock) ? clock.minute : 0;
    control(LW_V5_SET_TIME);
    expect(lw_v5_control(LW_V5_CONFIRM) != NULL, "open manual date and time editor");
    tap(805, 224);
    control(LW_V5_CONFIRM);
    expect(lw_ui_clock_read(&clock) && clock.trusted && clock.manual && clock.minute == (minute + 1) % 60,
           "adjust and confirm a trusted manual time");

    control(LW_V5_SET_NIGHT);
    tap(673, 224);
    control(LW_V5_CONFIRM);
    control(LW_V5_BACK);
    v5_host_test_clock((lw_date_t){2026, 11, 28}, 22, 30, true);
    v5_host_test_advance(1200);
    expect(lw_v5_page() == LW_V5_NIGHT, "configured auto night begins at the selected time");
    control(LW_V5_BACK);
    if (!render_only) {
        unsigned baseline = active_timers();
        for (unsigned i = 0; i < 100; ++i) {
            lw_v5_show(LW_V5_ALBUM);
            lw_v5_show(LW_V5_LETTER);
            lw_v5_show(LW_V5_SETTINGS);
            lw_v5_show(LW_V5_NIGHT);
            lw_v5_show(LW_V5_HOME);
        }
        expect(active_timers() == baseline && lv_anim_count_running() == 0, "500 page changes leave no new timers or animations");
        expect(v5_host_restart(root), "reminder persistence reloads on app restart");
        v5_host_test_advance(1200);
        expect(lw_v5_page() == LW_V5_NIGHT, "night setting survives restart");
        if (sample) {
            expect(!has_label(lv_layer_top(), "给花浇水（示例）"), "restart does not repeat an acknowledged reminder");
        }
    }
    lw_v5_stop();
    expect(!lw_v5_root() && !lw_v5_photo_bytes() && !lv_obj_get_child_count(lv_layer_top()),
           "shutdown releases app root, decoded photo and alerts");

    char path[768];
    snprintf(path, sizeof(path), "%s/runtime.json", out);
    FILE *report = fopen(path, "wb");
    if (report) {
        fprintf(report, "{\"checks\":%u,\"failures\":%u,\"working_set_peak_bytes\":%zu,\"platform\":\"%s\"}\n",
                s_checks, s_failures, host_peak_working_set_bytes(), LW_HOST_PLATFORM);
        fclose(report);
    }
    printf("Anniversary LVGL: %u checks, %u failures\n", s_checks, s_failures);
    return s_failures != 0;
}


static void swipe(int x, int y, int dx, int dy)
{
    lw_host_pointer_t *pointer = lw_host_pointer();
    pointer->x = x;
    pointer->y = y;
    pointer->pressed = true;
    v5_host_test_advance(40);
    for (int i = 1; i <= 9; ++i) {
        pointer->x = x + dx * i / 9;
        pointer->y = y + dy * i / 9;
        v5_host_test_advance(25);
    }
    pointer->pressed = false;
    v5_host_test_advance(90);
}

static lv_obj_t *find_password(lv_obj_t *root)
{
    if (lv_obj_check_type(root, &lv_textarea_class) && lv_textarea_get_password_mode(root)) return root;
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i) {
        lv_obj_t *match = find_password(lv_obj_get_child(root, (int32_t)i));
        if (match != NULL) return match;
    }
    return NULL;
}

static void set_home_time(unsigned hour, unsigned minute)
{
    v5_host_test_clock((lw_date_t){2026, 11, 28}, hour, minute, true);
    v5_host_test_advance(1100);
}

static bool has_courtyard_motion_fixture(const char *root)
{
    char path[768];
    if (root == NULL || snprintf(path, sizeof(path), "%s/courtyard.lwfa", root) >= (int)sizeof(path)) {
        return false;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) return false;

    unsigned char header[16];
    bool cat = false;
    bool slime = false;
    bool breathing = false;
    if (fread(header, 1, sizeof(header), file) == sizeof(header) &&
        memcmp(header, "LWFA0001", 8) == 0) {
        const unsigned count = header[10] | ((unsigned)header[11] << 8);
        for (unsigned i = 0; i < count && i < 24; ++i) {
            unsigned char record[32];
            if (fread(record, 1, sizeof(record), file) != sizeof(record)) break;
            cat |= memcmp(record, "cat.left", sizeof("cat.left")) == 0;
            slime |= memcmp(record, "slime.walk", sizeof("slime.walk")) == 0;
            breathing |= memcmp(record, "couple.day", sizeof("couple.day")) == 0;
        }
    }
    fclose(file);
    return cat && slime && breathing;
}

static bool has_courtyard_action_fixture(const char *root)
{
    static const char *const required[] = {
        "dog.rise", "dog.jump", "dog.rest", "cat.rise", "cat.jump", "cat.rest",
        "slime.stand", "dragon.flap", "boy.day", "girl.day"
    };
    char path[768];
    if (root == NULL || snprintf(path, sizeof(path), "%s/courtyard.lwfa", root) >= (int)sizeof(path)) {
        return false;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) return false;
    unsigned char header[16];
    unsigned found = 0;
    if (fread(header, 1, sizeof(header), file) == sizeof(header) &&
        memcmp(header, "LWFA0001", 8) == 0) {
        const unsigned count = header[10] | ((unsigned)header[11] << 8);
        for (unsigned i = 0; i < count && i < 48; ++i) {
            unsigned char record[32];
            if (fread(record, 1, sizeof(record), file) != sizeof(record)) break;
            for (unsigned j = 0; j < sizeof(required) / sizeof(required[0]); ++j) {
                if (strncmp((const char *)record, required[j], 12) == 0) found |= 1u << j;
            }
        }
    }
    fclose(file);
    return found == (1u << (sizeof(required) / sizeof(required[0]))) - 1u;
}

static const lv_area_t courtyard_torsos = {459, 263, 606, 292};

static uint32_t courtyard_pixel_hash(lv_area_t area)
{
    const lv_draw_buf_t *buffer = lv_display_get_buf_active(lv_display_get_default());
    uint32_t hash = UINT32_C(2166136261);
    for (int y = area.y1; y <= area.y2; ++y) {
        const uint16_t *row = lv_draw_buf_goto_xy(buffer, area.x1, y);
        for (int x = area.x1; x <= area.x2; ++x) {
            hash = (hash ^ *row++) * UINT32_C(16777619);
        }
    }
    return hash;
}

/* Raindrops cross the yard, so "unchanged" now means "no more than a couple of
 * percent of the pixels moved" rather than a bit-identical buffer. */
static void courtyard_pixel_snapshot(lv_area_t area, uint16_t *dst)
{
    const lv_draw_buf_t *buffer = lv_display_get_buf_active(lv_display_get_default());
    unsigned i = 0;
    for (int y = area.y1; y <= area.y2; ++y) {
        const uint16_t *row = lv_draw_buf_goto_xy(buffer, area.x1, y);
        for (int x = area.x1; x <= area.x2; ++x) dst[i++] = *row++;
    }
}

static unsigned courtyard_pixel_changed(lv_area_t area, const uint16_t *snapshot)
{
    const lv_draw_buf_t *buffer = lv_display_get_buf_active(lv_display_get_default());
    unsigned changed = 0, i = 0;
    for (int y = area.y1; y <= area.y2; ++y) {
        const uint16_t *row = lv_draw_buf_goto_xy(buffer, area.x1, y);
        for (int x = area.x1; x <= area.x2; ++x) {
            if (row[x - area.x1] != snapshot[i++]) ++changed;
        }
    }
    return changed;
}

static unsigned courtyard_pixel_count(lv_area_t area)
{
    return (unsigned)(area.x2 - area.x1 + 1) * (unsigned)(area.y2 - area.y1 + 1);
}

static bool has_card_file(const char *root, const char *name)
{
    if (root == NULL) return false;
    char path[768];
    const int n = snprintf(path, sizeof(path), "%s/%s", root, name);
    if (n < 0 || (size_t)n >= sizeof(path)) return false;
    FILE *file = fopen(path, "rb");
    if (file == NULL) return false;
    fclose(file);
    return true;
}

static bool courtyard_matches_plate(const char *root, lv_area_t area)
{
    if (root == NULL || !has_card_file(root, "courtyard-day.lwr")) return false;
    char path[768];
    const int n = snprintf(path, sizeof(path), "%s/courtyard-day.lwr", root);
    if (n < 0 || (size_t)n >= sizeof(path)) return false;
    FILE *file = fopen(path, "rb");
    if (file == NULL) return false;
    const lv_draw_buf_t *buffer = lv_display_get_buf_active(lv_display_get_default());
    const size_t width = (size_t)(area.x2 - area.x1 + 1);
    unsigned char rgb[256];
    bool equal = width <= sizeof(rgb) / 2;
    for (int y = area.y1; equal && y <= area.y2; ++y) {
        const long at = 16L + (1024L * y + area.x1) * 2;
        equal = fseek(file, at, SEEK_SET) == 0 && fread(rgb, 2, width, file) == width;
        if (!equal) break;
        const uint16_t *pixel = lv_draw_buf_goto_xy(buffer, area.x1, y);
        for (size_t x = 0; x < width; ++x) {
            if (pixel[x] != (uint16_t)(rgb[2*x] | (unsigned)rgb[2*x+1] << 8)) { equal = false; break; }
        }
    }
    fclose(file);
    return equal;
}

static void check_courtyard_actions(const char *root, const char *out, bool has_weather_assets)
{
    const lv_area_t dog = {215, 360, 360, 465};
    const lv_area_t cat = {730, 365, 820, 455};
    const lv_area_t slime = {625, 455, 700, 510};
    const lv_area_t boy = {458, 191, 527, 231};
    const lv_area_t girl = {544, 191, 608, 231};
    const uint32_t dog_initial = courtyard_pixel_hash(dog);
    const uint32_t cat_initial = courtyard_pixel_hash(cat);
    const uint32_t slime_initial = courtyard_pixel_hash(slime);
    v5_host_test_advance(650);
    expect(courtyard_pixel_hash(dog) != dog_initial, "the resting puppy has an idle animation");
    expect(courtyard_pixel_hash(cat) != cat_initial, "the standing kitten has an idle animation");
    expect(courtyard_pixel_hash(slime) != slime_initial, "the slime has an idle animation");

    v5_host_test_advance(3250);
    const uint32_t dog_rising = courtyard_pixel_hash(dog);
    screenshot(out, "18e-courtyard-puppy-rising");
    v5_host_test_advance(600);
    expect(courtyard_pixel_hash(dog) != dog_rising, "the puppy rises through intermediate poses");
    screenshot(out, "18f-courtyard-puppy-standing");

    const uint32_t boy_before = courtyard_pixel_hash(boy);
    bool boy_moved = false, restored = true;
    for (unsigned i = 0; i < 31; ++i) {
        v5_host_test_advance(200);
        boy_moved |= courtyard_pixel_hash(boy) != boy_before;
        restored &= courtyard_matches_plate(root, girl);
    }
    expect(restored, "daytime girl eyes match the original plate through a full animation cycle");
    expect(boy_moved, "the daytime boy retains his local head motion");
    const lv_area_t vine = {300, 40, 360, 120};
    const uint32_t vine_before = courtyard_pixel_hash(vine);
    bool vine_moved = false;
    for (unsigned i = 0; i < 320; ++i) {
        v5_host_test_advance(100);
        wait_for_asset_worker(8);
        vine_moved |= courtyard_pixel_hash(vine) != vine_before;
        if (vine_moved && lw_v52_effects_sample().gust_strength > 0 &&
            (has_weather_assets ?
             (lw_v52_effects_plant_steps() >= 4 && lw_v52_effects_plant_fallbacks() == 0) :
             lw_v52_effects_plant_fallbacks() == 2)) break;
    }
    expect(vine_moved, "visible ivy moves in the courtyard, even with the smaller card");
    if (has_weather_assets) {
        expect(lw_v52_effects_plant_steps() >= 4 && lw_v52_effects_plant_fallbacks() == 0,
               "the authored plant frames advance and replace both lightweight fallbacks");
    } else {
        expect(lw_v52_effects_plant_steps() == 0 && lw_v52_effects_plant_fallbacks() == 2,
               "the older card uses two local wind patches without pretending to play authored art");
    }
    expect(lw_sfx_play("click"), "a one shot clip can be queued");
}

static void check_courtyard_perches(const char *root, const char *out, bool action_fixture)
{
    static const struct {
        lw_v51_yard_pet_t id;
        int x, y;
        lv_area_t area;
        const char *capture, *check;
    } samples[] = {
        {LW_V51_YARD_CAT, 696, 319, {663, 254, 727, 317}, "18b-courtyard-cat-bench",
         "cat reaches the right end of the bench"},
        {LW_V51_YARD_SLIME, 371, 319, {345, 280, 396, 317}, "18c-courtyard-slime-bench",
         "slime reaches the left end of the bench"},
        {LW_V51_YARD_CAT, 234, 223, {201, 158, 265, 221}, "18d-courtyard-cat-window",
         "cat reaches the window ledge"},
        {LW_V51_YARD_DOG, 371, 319, {320, 238, 425, 319}, "18g-courtyard-puppy-bench",
         "the puppy reaches the bench"},
    };
    const lv_area_t bare_wall = {620, 90, 720, 116};
    static uint16_t wall_pixels[128 * 64];
    courtyard_pixel_snapshot(bare_wall, wall_pixels);
    const uint32_t torso = courtyard_pixel_hash(courtyard_torsos);
    v5_host_test_advance(1400);
    expect(courtyard_pixel_hash(courtyard_torsos) != torso, "the seated couple breathes in daylight");

    /* Observe the unchanged authored contact points and painted sprites
     * over a full route, regardless of each pet's saved patrol phase. */
    bool reached[sizeof(samples) / sizeof(samples[0])] = {false};
    const unsigned expected = action_fixture ? 4u : 3u;
    unsigned witnesses = 0;
    for (unsigned elapsed = 1400u; elapsed <= 105000u && witnesses < expected; elapsed += 100u) {
        for (unsigned i = 0; i < expected; ++i) {
            int x, y;
            if (!reached[i] && lw_v51_courtyard_pet_position(samples[i].id, &x, &y) &&
                abs(x - samples[i].x) <= 9 && abs(y - samples[i].y) <= 9 &&
                !courtyard_matches_plate(root, samples[i].area)) {
                reached[i] = true;
                ++witnesses;
                screenshot(out, samples[i].capture);
                expect(courtyard_pixel_changed(bare_wall, wall_pixels) * 4u <= courtyard_pixel_count(bare_wall),
                       "perch motion preserves the surrounding courtyard wall");
            }
        }
        if (witnesses < expected) v5_host_test_advance(100);
    }
    for (unsigned i = 0; i < expected; ++i) expect(reached[i], samples[i].check);
}

bool v5_host_wait_for_courtyard(void)
{
    for (unsigned i = 0; i < 250 && !lw_v51_courtyard_ready(); ++i) {
        wait_for_asset_worker(4);
        v5_host_test_advance(25);
    }
    return lw_v51_courtyard_ready();
}

static void tap_scene_nav(void)
{
    tap(LW_SCENE_NAV_X + LW_SCENE_NAV_W / 2, LW_SCENE_NAV_Y + LW_SCENE_NAV_H / 2);
}

typedef struct {
    bool captured;
    bool visible[3];
    int x[3], y[3];
} yard_pet_snapshot_t;

static void snapshot_yard_pets_at_detach(lv_event_t *event)
{
    if (lv_event_get_target(event) != lv_event_get_current_target(event)) return;
    yard_pet_snapshot_t *snapshot = lv_event_get_user_data(event);
    for (unsigned i = 0; i < 3; ++i)
        snapshot->visible[i] = lw_v51_courtyard_pet_position((lw_v51_yard_pet_t)i,
                                                            &snapshot->x[i], &snapshot->y[i]);
    snapshot->captured = true;
}

static void record_window(const char *out)
{
    if (!getenv("LW_WINDOW_FRAMES")) return;
    lw_host_pointer_t *pointer = lw_host_pointer();
    pointer->x = 165; pointer->y = 106;
    for (unsigned i = 0; i < 85; ++i) {
        pointer->pressed = (i >= 8 && i < 11) || (i >= 45 && i < 48);
        v5_host_test_advance(25);
        lv_refr_now(NULL);
        char name[40];
        snprintf(name, sizeof(name), "window-motion-%03u", i);
        screenshot(out, name);
    }
}

static void check_room_window(const char *out)
{
    const lv_area_t sash = {139, 10, 192, 206};
    const lv_area_t protected = {875, 100, 932, 198};
    const lv_area_t old_curtain_shadow = {215, 35, 250, 45};
    lv_refr_now(NULL);
    const uint32_t closed = courtyard_pixel_hash(sash);
    const uint32_t untouched = courtyard_pixel_hash(protected);
    const uint32_t shadow_before = courtyard_pixel_hash(old_curtain_shadow);
    expect(lw_v51_room_window_fraction() == 0, "room begins with the sash closed");
    screenshot(out, "window-closed");
    tap(165, 106);
    const unsigned mid = lw_v51_room_window_fraction();
    expect(lw_v5_page() == LW_V5_HOME && mid > 0 && mid < 1024,
           "touching the room window animates the sash without entering the yard");
    screenshot(out, "window-swing");
    v5_host_test_advance(330);
    expect(lw_v51_room_window_fraction() == 1024 && courtyard_pixel_hash(sash) != closed &&
           courtyard_pixel_hash(protected) == untouched, "open window only changes its local viewport");
    lv_refr_now(NULL);
    expect(courtyard_pixel_hash(old_curtain_shadow) != shadow_before,
           "opening clears the old baked horizontal rail from the translucent curtain");
    screenshot(out, "window-open");
    tap(164, 106);
    const unsigned closing = lw_v51_room_window_fraction();
    tap(164, 106);
    v5_host_test_advance(360);
    expect(closing < 1024 && closing > 0 && lw_v51_room_window_fraction() == 1024,
           "rapid second tap reverses an in-progress close");
    tap(166, 107);
    v5_host_test_advance(450);
    lv_refr_now(NULL);
    screenshot(out, "window-closed-again");
    expect(lw_v51_room_window_fraction() == 0 && courtyard_pixel_hash(sash) == closed &&
           courtyard_pixel_hash(old_curtain_shadow) == shadow_before,
           "closing restores the exact painted closed sash and curtain shadow");
    record_window(out);
}

static void check_courtyard(const char *root, const char *out)
{
    check_room_window(out);
    if (lw_v5_control(LW_V5_OPEN_COURTYARD) == NULL) {
        tap(132, 98);
        expect(lw_v5_page() == LW_V5_HOME, "older cards leave the visitor in their room");
        tap(132, 98);
        v5_host_test_advance(350);
        return;
    }

    tap(132, 98);
    expect(lw_v5_page() == LW_V5_HOME, "the room window is not a second route");
    tap(132, 98);
    v5_host_test_advance(350);
    lv_obj_t *route = lw_v5_control(LW_V5_OPEN_COURTYARD);
    expect(route != NULL && lv_obj_get_x(route) == LW_SCENE_NAV_X &&
           lv_obj_get_y(route) == LW_SCENE_NAV_Y && has_label(route, "去庭院"),
           "the only yard entry is the labeled lower-left button");

    lw_v5_show(LW_V5_COURTYARD);
    expect(has_label(lw_v5_root(), "正在加载") && !lw_v51_courtyard_backdrop_ready(),
           "a cold visit immediately shows the in-firmware loading illustration");
    if (getenv("LW_TEST_CAPTURE_LOADING") != NULL) screenshot(out, "18-courtyard-loading");
    lw_v5_show(LW_V5_HOME);
    expect(!lw_v51_courtyard_ready() && !has_label(lw_v5_root(), "正在加载"),
           "leaving before the first frame cancels the visit and removes the loading layer");

    lw_host_pointer_t *route_pointer = lw_host_pointer();
    route_pointer->x = LW_SCENE_NAV_X + LW_SCENE_NAV_W / 2;
    route_pointer->y = LW_SCENE_NAV_Y + LW_SCENE_NAV_H / 2;
    route_pointer->pressed = true;
    v5_host_test_advance(55);
    const double entered = host_wall_ms();
    route_pointer->pressed = false;
    for (unsigned i = 0; i < 450 && !lw_v51_courtyard_backdrop_ready(); ++i) {
        wait_for_asset_worker(2);
        v5_host_test_advance(1);
    }
    const double visible_ms = host_wall_ms() - entered;
    expect(lw_v51_courtyard_backdrop_ready() &&
           (lw_v51_courtyard_ready() != has_label(lw_v5_root(), "正在加载")),
           "the loading cover remains until the courtyard can be presented");
    expect(lw_v5_page() == LW_V5_COURTYARD && v5_host_wait_for_courtyard() &&
           !lw_v51_courtyard_is_night() && !has_label(lw_v5_root(), "正在加载"),
           "lower-left button opens the daytime courtyard and clears the loading cover");
    printf("Courtyard host route: %.1f ms to decoded backdrop, %.1f ms to scene reveal\n",
           visible_ms, host_wall_ms() - entered);
    screenshot(out, "18-courtyard-day");

    const bool motion_fixture = has_courtyard_motion_fixture(root);
    const bool action_fixture = has_courtyard_action_fixture(root);
    if (action_fixture) {
        check_courtyard_actions(root, out, has_card_file(root, "weather/courtyard-clear-day-vine.lwfa"));
        yard_pet_snapshot_t before = {0};
        /* The page is root child 0; the courtyard scene is its first child.
         * Snapshot before its normal DELETE handler saves/frees actor state.
         * The tap itself advances time, so sampling before it can compare
         * two positions within a perfectly valid jump. */
        lv_obj_t *page = lv_obj_get_child(lw_v5_root(), 0);
        lv_obj_t *yard = page ? lv_obj_get_child(page, 0) : NULL;
        lv_event_dsc_t *snapshot_cb = yard ? lv_obj_add_event_cb(
            yard, snapshot_yard_pets_at_detach, LV_EVENT_DELETE | LV_EVENT_PREPROCESS, &before) : NULL;
        tap_scene_nav();
        if (!before.captured && snapshot_cb && lv_obj_is_valid(yard))
            lv_obj_remove_event_dsc(yard, snapshot_cb);
        expect(before.captured, "pet state was captured at courtyard detach");
        tap_scene_nav();
        expect(v5_host_wait_for_courtyard(), "the reopened courtyard settles");
        expect(lw_v5_page() == LW_V5_COURTYARD && lw_v51_courtyard_ready(),
               "the animated courtyard remounts");
        static const char *const resume_checks[] = {
            "the outdoor dog resumes its route instead of respawning",
            "the outdoor cat resumes its route instead of respawning",
            "the outdoor slime resumes its route instead of respawning",
        };
        for (unsigned i = 0; i < 3; ++i) {
            int x, y;
            const bool resumed = lw_v51_courtyard_pet_position((lw_v51_yard_pet_t)i, &x, &y);
            expect(before.captured && before.visible[i] == resumed && (!before.visible[i] ||
                   (abs(x - before.x[i]) <= 33 && abs(y - before.y[i]) <= 33)), resume_checks[i]);
        }
        if (getenv("LW_TEST_CAPTURE_MOTION") != NULL) {
            v5_host_test_advance(2500);
            for (unsigned frame = 0; frame < 30; ++frame) {
                char name[40];
                snprintf(name, sizeof(name), "motion-pets-%02u", frame);
                screenshot(out, name);
                v5_host_test_advance(100);
            }
            tap_scene_nav();
            tap_scene_nav();
            expect(v5_host_wait_for_courtyard(), "the preview courtyard settles");
            tap(965, 245);
            v5_host_test_advance(1500);
            for (unsigned frame = 0; frame < 20; ++frame) {
                char name[40];
                snprintf(name, sizeof(name), "motion-dragon-%02u", frame);
                screenshot(out, name);
                v5_host_test_advance(100);
            }
            tap_scene_nav();
            tap_scene_nav();
            expect(v5_host_wait_for_courtyard(), "the preview courtyard settles");
        }
    }
    if (motion_fixture) {
        check_courtyard_perches(root, out, action_fixture);
        tap_scene_nav();
        tap_scene_nav();
        expect(v5_host_wait_for_courtyard(), "the reopened courtyard settles");
        expect(lw_v5_page() == LW_V5_COURTYARD && lw_v51_courtyard_ready() &&
               !lw_v51_courtyard_is_night(), "the resumed courtyard remains in daylight");
    }

    const lw_v51_courtyard_assets_t dry_assets = lw_v51_courtyard_asset_stats();
    expect(dry_assets.requested_plate_ready && dry_assets.backdrop_bytes == 1228816u,
           "entering the yard does not load the unused alternate day/night plate");
    if (motion_fixture)
        expect(dry_assets.motion_bytes > 0 && dry_assets.largest_motion_clip < dry_assets.motion_bytes,
               "dry motion loads in validated clip ranges, not one contiguous pack");
    tap(785, 78);
    expect(lw_v51_courtyard_is_night(), "wall lantern switches the courtyard to night");
    for (unsigned i = 0; i < 250 && !lw_v51_courtyard_asset_stats().requested_plate_ready; ++i) {
        wait_for_asset_worker(4);
        v5_host_test_advance(25);
    }
    if (has_card_file(root, "courtyard-night.lwr"))
        expect(lw_v51_courtyard_asset_stats().requested_plate_ready &&
               lw_v51_courtyard_asset_stats().backdrop_bytes == dry_assets.backdrop_bytes * 2u,
               "the alternate authored plate is fetched when the lantern requests it");
    screenshot(out, "19-courtyard-night");
    if (motion_fixture) {
        const uint32_t torso = courtyard_pixel_hash(courtyard_torsos);
        v5_host_test_advance(1400);
        expect(courtyard_pixel_hash(courtyard_torsos) != torso, "the seated couple breathes in moonlight");
    }
    if (action_fixture) {
        const lv_area_t boy = {458, 191, 527, 231};
        const lv_area_t girl = {544, 191, 608, 231};
        const uint32_t boy_initial = courtyard_pixel_hash(boy);
        const uint32_t girl_initial = courtyard_pixel_hash(girl);
        bool boy_moved = false, girl_moved = false;
        for (unsigned elapsed = 0; elapsed < 8000; elapsed += 200) {
            v5_host_test_advance(200);
            boy_moved |= courtyard_pixel_hash(boy) != boy_initial;
            girl_moved |= courtyard_pixel_hash(girl) != girl_initial;
        }
        expect(boy_moved && girl_moved, "both characters blink while the courtyard is dark");
    }
    tap(785, 78);
    expect(!lw_v51_courtyard_is_night(), "wall lantern restores daylight");

    tap(286, 416);
    screenshot(out, "20-courtyard-puppy");
    v5_host_test_advance(720);
    tap(965, 245);
    expect(lw_v51_courtyard_dragon_visible(), "gate calls the dragon");
    v5_host_test_advance(3200);
    screenshot(out, "21-courtyard-dragon");
    v5_host_test_advance(15000);
    expect(!lw_v51_courtyard_dragon_visible(), "dragon banks upward and leaves the courtyard");

    tap(150, 100);
    expect(lw_v5_page() == LW_V5_COURTYARD, "the courtyard window does not send the visitor back");
    tap(15, 559);
    expect(lw_v5_page() == LW_V5_COURTYARD, "bare space beside the return button is not an exit");

    /* Use the real courtyard mount and its clock. The current burst may
     * begin late, so observe long enough to also see the subsequent calm. */
    bool wind_seen = false, wind_ended = false, wind_bounded = true;
    for (unsigned i = 0; i < 300 && !wind_ended; ++i) {
        v5_host_test_advance(100);
        const lw_v52_effects_sample_t painted = lw_v52_effects_sample();
        wind_bounded &= painted.wind_streaks <= 4 &&
                        (!painted.wind_streaks || painted.gust_strength != 0);
        if (painted.wind_streaks && !wind_seen) {
            wind_seen = true;
            if (getenv("LW_TEST_CAPTURE_WIND")) screenshot(out, "18-courtyard-gust");
        } else if (wind_seen && !painted.gust_strength) {
            wind_ended = true;
        }
    }
    expect(wind_seen && wind_ended && wind_bounded,
           "courtyard paints a bounded gust, then clears every visible streak in calm");

    tap_scene_nav();
    expect(lw_v5_page() == LW_V5_HOME && !lw_v51_courtyard_ready(),
           "only the visible return button goes back and releases this visit");

    tap(788, 242);
    tap_scene_nav();
    expect(lw_v5_page() == LW_V5_COURTYARD && lw_v51_courtyard_is_night() && v5_host_wait_for_courtyard(),
           "courtyard enters at night from the dark room");
    tap_scene_nav();
    expect(lw_v5_page() == LW_V5_NIGHT, "courtyard back button restores the dark room");
    tap(788, 242);
    expect(lw_v5_page() == LW_V5_HOME, "night lamp remains usable after returning indoors");


}

static bool room_reaction_is(const char *asset)
{
    const char *active = lw_v51_room_reaction_asset();
    return active != NULL && strcmp(active, asset) == 0;
}

static const struct {
    const char *name, *asset, *capture;
} sofa_reactions[] = {
    {"look", "v51.couple.look", "05c-couple-look"},
    {"fistbump", "v51.couple.fistbump", "05d-couple-fistbump"},
    {"lean", "v51.couple.lean", "05e-couple-lean"},
};

static unsigned sofa_fixture_mask(const char *selection)
{
    if (strcmp(selection, "full") == 0) return 7;
    if (strcmp(selection, "sparse") == 0) return 5;
    unsigned mask = 0;
    for (;;) {
        const size_t length = strcspn(selection, ",");
        unsigned match = 0;
        for (unsigned i = 0; i < sizeof(sofa_reactions) / sizeof(sofa_reactions[0]); ++i) {
            const char *name = sofa_reactions[i].name;
            if (strlen(name) == length && strncmp(selection, name, length) == 0) match = 1u << i;
        }
        if (match == 0 || (mask & match) != 0) return 0;
        mask |= match;
        if (selection[length] == '\0') return mask;
        selection += length + 1;
    }
}

static void wait_sofa_idle(void)
{
    /* LWPX allows 32 frames of up to 2 s each. Wait on the virtual clock. */
    for (unsigned ms = 0; ms < 70000 && lw_v51_room_reaction_asset() != NULL; ms += 25) {
        v5_host_test_advance(25);
    }
    expect(lw_v51_room_reaction_asset() == NULL, "sofa reaction returns to seated idle");
}

static void check_lean_timing(const char *out, const char *asset)
{
    unsigned elapsed = 0;
    while (elapsed < 900 && room_reaction_is(asset) && lw_v51_room_pair_frame() < 6) {
        v5_host_test_advance(25);
        elapsed += 25;
    }
    expect(room_reaction_is(asset) && lw_v51_room_pair_frame() == 6,
           "lean eases in and reaches the shoulder");
    screenshot(out, "05e-lean-on-shoulder");
    v5_host_test_advance(1500);
    expect(room_reaction_is(asset) && lw_v51_room_pair_frame() == 6,
           "lean holds the shoulder pose for at least one and a half seconds");
    tap(516, 342);
    expect(room_reaction_is(asset) && lw_v51_room_pair_frame() == 6,
           "a second tap leaves the shoulder hold in progress");
    v5_host_test_advance(400);
    const unsigned frame = lw_v51_room_pair_frame();
    expect(room_reaction_is(asset) && frame >= 8 && frame <= 11,
           "lean straightens gradually through the recovery frames");
    screenshot(out, "05f-lean-release");
}

static void check_wave_timing(void)
{
    uint32_t seen = 0;
    for (unsigned ms = 0; ms < 1100 && room_reaction_is("v51.couple.wave"); ms += 25) {
        const unsigned frame = lw_v51_room_pair_frame();
        if (frame < 32) seen |= UINT32_C(1) << frame;
        v5_host_test_advance(25);
    }
    expect((seen & (7u << 7)) == 0 && (seen & (1u << 6)) && (seen & (1u << 11)),
           "wave goes from a short raised-hand gesture into the lowering motion");
    expect(lw_v51_room_reaction_asset() == NULL, "short wave returns to seated idle");
}

static void check_sofa_fixture(const char *out, const char *selection)
{
    const unsigned mask = sofa_fixture_mask(selection);
    expect(mask != 0, "sofa fixture names an available test subset");
    if (mask == 0) return;
    for (unsigned i = 0; i < sizeof(sofa_reactions) / sizeof(sofa_reactions[0]); ++i) {
        if (!(mask & (1u << i))) continue;
        wait_sofa_idle();
        tap(516, 342);
        const char *asset = sofa_reactions[i].asset;
        const lw_asset_spec_t *spec = lw_assets_find(asset);
        const bool started = room_reaction_is(asset) && spec != NULL && spec->frames > 1;
        expect(started, "sofa tap plays the next available reaction in order");
        if (!started) continue;
        if (i == 2 && getenv("LW_TEST_SOFA_TIMING") != NULL) {
            check_lean_timing(out, asset);
            continue;
        }
        const unsigned midpoint = spec->frames / 2;
        for (unsigned ms = 0; ms < 70000 && room_reaction_is(asset) &&
             lw_v51_room_pair_frame() < midpoint; ms += 25) {
            v5_host_test_advance(25);
        }
        const bool reached = room_reaction_is(asset) && lw_v51_room_pair_frame() >= midpoint;
        expect(reached, "sofa reaction reaches its middle frame");
        if (reached) screenshot(out, sofa_reactions[i].capture);
    }
    wait_sofa_idle();
    tap(516, 342);
    expect(room_reaction_is("v51.couple.wave"), "sofa reaction order wraps back to the wave");
    if (getenv("LW_TEST_SOFA_TIMING") != NULL) check_wave_timing();
}

static void motion_feedback(void)
{
    lv_obj_t *obj = lv_obj_create(lw_v5_root());
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, 56, 26);
    lv_obj_set_pos(obj, 48, 42);
    const lv_color_t normal = lv_color_hex(0xc09580);
    const lv_color_t pressed = lv_color_hex(0x754b3e);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(obj, normal, 0);
    lv_obj_set_style_bg_color(obj, pressed, LV_STATE_PRESSED);
    lw_v51_motion_press(obj);
    lv_obj_t *caption = lv_label_create(obj);
    lv_label_set_text(caption, "OK");
    lv_obj_center(caption);

    lw_v51_motion_enter(obj, LW_V51_MOTION_X, 18, 140);
    expect(lv_obj_get_style_translate_x(obj, 0) == 18, "entrance starts at its intended offset");
    v5_host_test_advance(55);
    const int32_t offset = lv_obj_get_style_translate_x(obj, 0);
    expect(offset > 0 && offset < 18, "entrance passes through an eased intermediate position");
    lw_v51_motion_enter(obj, LW_V51_MOTION_X, -8, 100);
    expect(lv_obj_get_style_translate_x(obj, 0) == -8, "replacing a running entrance works");
    v5_host_test_advance(140);
    expect(lv_obj_get_style_translate_x(obj, 0) == 0 && lv_anim_get(obj, NULL) == NULL,
           "entrance settles without a running animation");

    lv_refr_now(NULL);
    lv_obj_add_state(obj, LV_STATE_PRESSED);
    v5_host_test_advance(100);
    expect(lv_color_eq(lv_obj_get_style_bg_color(obj, 0), pressed), "pressed feedback reaches its styled color");
    lv_obj_remove_state(obj, LV_STATE_PRESSED);
    v5_host_test_advance(100);
    expect(lv_color_eq(lv_obj_get_style_bg_color(obj, 0), normal), "released feedback restores its baseline");
    (void)lv_obj_send_event(obj, LV_EVENT_PRESSED, NULL);
    v5_host_test_advance(70);
    expect(lv_obj_get_style_translate_y(caption, 0) == 3 && lv_obj_get_style_translate_y(obj, 0) == 0,
           "tactile touch dips the caption without shifting the hit area");
    (void)lv_obj_send_event(obj, LV_EVENT_PRESS_LOST, NULL);
    v5_host_test_advance(155);
    expect(lv_obj_get_style_translate_y(caption, 0) == 0 && !lv_anim_get(obj, NULL),
           "drag-off restores tactile feedback and stops work");
    lw_v51_motion_enter(obj, LW_V51_MOTION_Y, 10, 120);
    lw_v51_motion_enter(obj, LW_V51_MOTION_Y, 0, 0);
    expect(lv_obj_get_style_translate_y(obj, 0) == 0 && lv_anim_get(obj, NULL) == NULL,
           "hidden or interrupted controls can reset their position immediately");
    lw_v51_motion_enter(obj, LW_V51_MOTION_Y, 10, 120);
    lv_obj_delete(obj);
    v5_host_test_advance(140);
}

static unsigned motion_capture_index;
static void motion_capture(const char *out, unsigned frames)
{
    if (!getenv("LW_UI_MOTION_CAPTURE")) return;
    for (unsigned i = 0; i < frames; ++i) {
        char path[768];
        const int n = snprintf(path, sizeof(path), "%s/ui-motion-%04u.bmp", out, motion_capture_index++);
        v5_host_test_advance(20);
        lv_refr_now(NULL);
        if (n < 0 || n >= (int)sizeof(path) || lw_host_screenshot_bmp(path) != 0) {
            expect(false, "save UI animation preview frame");
            return;
        }
    }
}

static void motion_capture_tap(const char *out, lw_v5_control_t id)
{
    lv_obj_t *obj = lw_v5_control(id);
    if (!obj) return;
    lv_area_t area;
    lv_obj_update_layout(obj);
    lv_obj_get_coords(obj, &area);
    lw_host_pointer_t *p = lw_host_pointer();
    p->x = (area.x1 + area.x2) / 2;
    p->y = (area.y1 + area.y2) / 2;
    p->pressed = true;
    motion_capture(out, 3);
    p->pressed = false;
    motion_capture(out, 22);
}

static void motion_capture_gesture(const char *out)
{
    if (!getenv("LW_UI_MOTION_CAPTURE")) return;
    lw_host_pointer_t *pointer = lw_host_pointer();
    motion_capture(out, 12);
    pointer->x = 978;
    pointer->y = 10;
    pointer->pressed = true;
    for (unsigned i = 0; i < 7; ++i) {
        motion_capture(out, 1);
        pointer->y += 18;
    }
    pointer->pressed = false;
    motion_capture(out, 27);
    pointer->x = 916;
    pointer->y = 91;
    pointer->pressed = true;
    motion_capture(out, 5);
    pointer->pressed = false;
    motion_capture(out, 19);
}

static void dock_pointer(const char *out, int x, int y, bool pressed)
{
    lw_host_pointer_t *pointer = lw_host_pointer();
    pointer->x = x;
    pointer->y = y;
    pointer->pressed = pressed;
    if (getenv("LW_UI_MOTION_CAPTURE")) motion_capture(out, 2);
    else v5_host_test_advance(40);
}

static void dock_track_test(const char *out)
{
    int first = 0, second = 0, reversed = 0;
    dock_pointer(out, 510, 586, true);
    dock_pointer(out, 509, 566, true);
    expect(lw_v51_room_dock_position(&first) && !lw_v51_room_dock_visible(),
           "the dock previews while the finger is still down");
    dock_pointer(out, 509, 538, true);
    expect(lw_v51_room_dock_position(&second) && second < first,
           "dragging farther changes the dock position before release");
    dock_pointer(out, 509, 573, true);
    expect(lw_v51_room_dock_position(&reversed) && reversed > second,
           "reversing the finger pulls the same dock back down");
    dock_pointer(out, 509, 573, false);
    motion_capture(out, 10);
    v5_host_test_advance(180);
    expect(!lw_v51_room_dock_position(NULL) && !lw_v51_room_dock_visible(),
           "reversing short of the threshold cancels the open");

    dock_pointer(out, 510, 586, true);
    dock_pointer(out, 510, 570, true);
    dock_pointer(out, 510, 551, true);
    dock_pointer(out, 509, 534, true);
    dock_pointer(out, 509, 534, false);
    motion_capture(out, 20);
    v5_host_test_advance(220);
    expect(lw_v51_room_dock_visible() && lw_v51_room_dock_position(&first) && first == 0,
           "an accepted swipe settles at the exact dock resting position");
    dock_pointer(out, 510, 527, true);
    dock_pointer(out, 510, 547, true);
    dock_pointer(out, 510, 579, true);
    expect(lw_v51_room_dock_position(&first) && first > 20,
           "the open dock follows a downward drag");
    dock_pointer(out, 510, 579, false);
    motion_capture(out, 15);
    v5_host_test_advance(180);
    expect(!lw_v51_room_dock_visible() && !lw_v51_room_dock_position(NULL),
           "a downward swipe hides the dock without blocking the room");
    /* Same final coordinate, different recent velocity. */
    dock_pointer(out, 510, 586, true);
    dock_pointer(out, 510, 564, true);
    v5_host_test_advance(105);
    dock_pointer(out, 510, 564, false);
    v5_host_test_advance(180);
    expect(!lw_v51_room_dock_visible(), "a short drag held at rest does not fling the dock open");
    dock_pointer(out, 510, 586, true);
    dock_pointer(out, 510, 564, true);
    dock_pointer(out, 510, 564, false);
    v5_host_test_advance(200);
    expect(lw_v51_room_dock_visible(), "a short quick flick uses recent velocity to open the dock");
    lw_v51_room_set_dock(false);
    v5_host_test_advance(150);
}

static void settings_motion_test(const char *out)
{
    const lw_v5_page_t page = lw_v5_page();
    lw_v5_show(LW_V5_SETTINGS);
    v5_host_test_advance(220);
    motion_capture(out, 12);
    control(LW_V5_SET_WEATHER);
    lv_obj_t *cancel = lw_v5_control(LW_V5_CANCEL);
    lv_obj_t *sheet = cancel ? lv_obj_get_parent(cancel) : NULL;
    expect(sheet && lv_obj_get_style_translate_x(sheet, 0) != 0,
           "settings sheet travels from the actual weather row");
    motion_capture(out, 25);
    v5_host_test_advance(210);
    expect(sheet && lv_obj_get_style_translate_x(sheet, 0) == 0 &&
           lv_obj_get_style_translate_y(sheet, 0) == 0 && !lv_anim_get(sheet, NULL),
           "settings sheet settles with no running animation");
    lv_obj_t *old_overlay = sheet ? lv_obj_get_parent(sheet) : NULL;
    control(LW_V5_CANCEL);
    expect(lw_v5_control(LW_V5_CANCEL) == NULL && old_overlay && lv_obj_is_valid(old_overlay) &&
           !lv_obj_has_flag(old_overlay, LV_OBJ_FLAG_CLICKABLE) &&
           !lv_obj_has_flag(cancel, LV_OBJ_FLAG_CLICKABLE),
           "the exiting sheet remains visible briefly but accepts no clicks");
    const int32_t before_x = sheet ? lv_obj_get_style_translate_x(sheet, 0) : 0;
    const int32_t before_y = sheet ? lv_obj_get_style_translate_y(sheet, 0) : 0;
    lv_obj_t *trigger = lw_v5_control(LW_V5_SET_WEATHER);
    if (trigger) (void)lv_obj_send_event(trigger, LV_EVENT_CLICKED, NULL);
    lv_obj_t *next = lw_v5_control(LW_V5_CANCEL);
    lv_obj_t *new_sheet = next ? lv_obj_get_parent(next) : NULL;
    expect(new_sheet && lv_obj_get_style_translate_x(new_sheet, 0) == before_x &&
           lv_obj_get_style_translate_y(new_sheet, 0) == before_y,
           "reopening the same settings sheet during exit starts from its visible position");
    motion_capture(out, 12);
    if (getenv("LW_UI_MOTION_CAPTURE")) {
        control(LW_V5_CANCEL);
        motion_capture(out, 18);
    }
    lw_v5_show(page == LW_V5_SETTINGS ? LW_V5_HOME : page);
    v5_host_test_advance(225);
    expect(lw_v5_control(LW_V5_CANCEL) == NULL, "navigation cancels sheet callbacks safely");
}

bool v5_host_enter_resident_room(void)
{
    if (lw_v51_gift_active()) {
        tap(935, 51); /* the first-boot gift's real skip button */
        v5_host_test_advance(500);
    }
    return !lw_v51_gift_active() && lw_v5_page() == LW_V5_HOME;
}

int v51_host_test(const char *root, const char *out, lw_system_t *system)
{
    motion_feedback();
    const lw_content_t *data = lw_content_get();
    bool walkthrough = data->gift_enabled && data->gift_photo_count >= 2 && data->letter_count;
    if (walkthrough) {
        expect(lw_v51_gift_active(), "first boot opens gift");
        v5_host_test_advance(450);
        screenshot(out, "08-gift-welcome");
        tap(512, 456);
        expect(has_label(lw_v5_root(), data->photos[data->gift_photo_indices[0]].title),
               "gift uses curated order and renders the first caption");
        screenshot(out, "09-gift-photo");
        swipe(365, 310, -150, 0);
        expect(has_label(lw_v5_root(), data->photos[data->gift_photo_indices[1]].title),
               "gift advances through a real pointer swipe");
        expect(v5_host_restart(root), "restart inside gift");
        v5_host_test_advance(100);
        data = lw_content_get();
        expect(lw_v51_gift_active() &&
               has_label(lw_v5_root(), data->photos[data->gift_photo_indices[1]].title),
               "gift restarts on the same photo");
        tap(889, 492);
        expect(has_label(lw_v5_root(), "拆开信封"), "curated album leads to envelope");
        screenshot(out, "10-envelope");
        tap(512, 488);
        v5_host_test_advance(450);
        expect(lw_v5_page() == LW_V5_LETTER && lw_v5_letter_scroll() &&
               has_label(lw_v5_root(), data->letters[0].body), "unseal retains complete long letter");
        screenshot(out, "11-long-letter");
        control(LW_V5_BACK);
        expect(has_label(lw_v5_root(), "进入我们的小家"), "letter back leads to home entrance");
        tap(512, 364);
        expect(!lw_v51_gift_active() && lw_v5_page() == LW_V5_HOME, "enter home completes gift");
        expect(v5_host_restart(root) && !lw_v51_gift_active(), "completed first boot stays completed");
    }

    set_home_time(10, 27);
    expect(lw_v51_room_has_full_scene() && lw_v51_room_has_pair(), "room and seated pair load from packaged assets");
    screenshot(out, "01-day-room");
    const double render_start = host_wall_ms();
    const double cpu_start = host_cpu_ms();
    v5_host_test_advance(30000);
    printf("30 s virtual desktop: %.1f ms wall, %.1f ms CPU, %.2f MiB peak process RSS\n",
           host_wall_ms() - render_start, host_cpu_ms() - cpu_start,
           host_peak_working_set_bytes() / (1024.0 * 1024.0));
    lw_v51_room_clock_style(LW_V51_GLASS_FROSTED);
    screenshot(out, "04a-clock-frosted");
    lw_v51_room_clock_style(LW_V51_GLASS_REFRACTED);
    screenshot(out, "04b-clock-refracted");
    lw_v51_room_clock_style(LW_V51_GLASS_SOFT);
    screenshot(out, "04c-clock-soft");
    lw_v51_room_clock_style(LW_V51_GLASS_REFRACTED);
    set_home_time(18, 27);
    screenshot(out, "02-dusk-room");
    set_home_time(22, 27);
    screenshot(out, "03-night-room");
    set_home_time(10, 27);
    tap(788, 242);
    expect(lw_v5_page() == LW_V5_NIGHT, "lamp brings the room into night mode");
    tap(788, 242);
    expect(lw_v5_page() == LW_V5_HOME, "lamp restores daytime room");
    check_courtyard(root, out);
    tap(660, 64);
    expect(lw_v5_page() == LW_V5_SETTINGS, "clock opens date and time settings");
    control(LW_V5_BACK);

    tap(516, 342);
    expect(room_reaction_is("v51.couple.wave"), "seated couple hotspot starts the wave pose");
    const unsigned frame = lw_v51_room_pair_frame();
    v5_host_test_advance(360);
    expect(lw_v51_room_pair_frame() != frame, "seated couple wave advances real asset frames");
    screenshot(out, "05b-couple-wave");
    const unsigned waving_frame = lw_v51_room_pair_frame();
    tap(516, 342);
    expect(room_reaction_is("v51.couple.wave") && lw_v51_room_pair_frame() > waving_frame,
           "rapid sofa taps leave the current reaction playing");
    const char *reaction_fixture = getenv("LW_TEST_SOFA_REACTIONS");
    if (reaction_fixture != NULL) check_sofa_fixture(out, reaction_fixture);
    v5_host_test_advance(1800);
    tap(788, 242);
    tap(516, 342);
    expect(lw_v5_page() == LW_V5_NIGHT && lw_v51_room_reaction_asset() != NULL,
           "the couple responds to sofa taps with the night lamp active");
    tap(788, 242);
    swipe(512, 587, 0, -100);
    expect(lw_v51_room_dock_visible(), "bottom gesture reveals dock");
    screenshot(out, "05-dock");
    lw_v51_room_set_dock(false);
    swipe(980, 10, 0, 115);
    expect(lw_v51_controls_active(), "edge gesture opens control center");
    screenshot(out, "06-control-center");
    tap(511, 165);
    v5_host_test_advance(2900);
    expect(lw_v51_controls_wifi_active() && system->network_count > 0, "Wi-Fi scans simulated networks");
    screenshot(out, "07-wifi");
    tap(571, 241);
    lv_obj_t *password = find_password(lw_v5_root());
    expect(password != NULL, "secured Wi-Fi masks the password");
    screenshot(out, "07b-wifi-password");
    if (password != NULL) {
        lv_textarea_set_text(password, "wrongpass");
        tap(890, 225);
        v5_host_test_advance(2900);
        expect(system->wifi == LW_WIFI_FAILED, "incorrect credentials report failure");
        tap(571, 241);
        password = find_password(lw_v5_root());
        if (password) lv_textarea_set_text(password, "public-mock-pass");
        tap(890, 225);
        v5_host_test_advance(2900);
        expect(system->wifi == LW_WIFI_CONNECTED, "mock can recover and connect");
        tap(884, 481);
        tap(705, 481);
        expect(system->wifi != LW_WIFI_CONNECTED, "disconnect returns to an idle network");
    }
    tap(916, 91);
    expect(!lw_v51_controls_active(), "close dismisses controls and password");
    swipe(980, 10, 0, 115);
    tap(870, 397);
    tap(501, 338);
    expect(!lw_v51_controls_active() && lw_v5_page() == LW_V5_HOME, "blank screen wakes to the room");
    motion_capture_gesture(out);
    dock_track_test(out);
    settings_motion_test(out);

    if (root != NULL && data->photo_count > 0) {
        tap(467, 98);
        expect(lw_v5_page() == LW_V5_HOME, "the wall photo under the clock is passive");
        tap(508, 140);
        expect(lw_v5_page() == LW_V5_HOME, "the legacy wall-frame hotspot is removed");
        tap(991, 99);
        expect(lw_v5_page() == LW_V5_ALBUM, "the album entry still opens the list");
        control(LW_V5_PHOTO);
        expect(lw_v5_page() == LW_V5_FULLSCREEN && lw_v5_photo_bytes() > 0,
               "album opens decoded full screen photo");
        screenshot(out, "13-fullscreen-album");
        swipe(500, 290, -220, 0);
        lv_obj_t *photo = lw_v5_control(LW_V5_PHOTO);
        lv_obj_t *image = photo != NULL ? lv_obj_get_child(photo, 0) : NULL;
        control(LW_V5_PHOTO);
        expect(photo != NULL && image != NULL && lv_obj_get_child(photo, 0) == image &&
               lv_obj_get_height(photo) == LW_HOST_HEIGHT, "viewer controls keep the full-size photo in place");
        lv_obj_t *back = lw_v5_control(LW_V5_BACK);
        lv_obj_t *bar = back ? lv_obj_get_parent(back) : NULL;
        if (photo && bar) {
            (void)lv_obj_send_event(photo, LV_EVENT_CLICKED, NULL);
            v5_host_test_advance(65);
            const int32_t reverse_y = lv_obj_get_style_translate_y(bar, 0);
            expect(reverse_y > 0 && !lv_obj_has_flag(back, LV_OBJ_FLAG_CLICKABLE),
                   "the picture toolbar slides out but cannot be clicked while closing");
            (void)lv_obj_send_event(photo, LV_EVENT_CLICKED, NULL);
            expect(lv_obj_get_style_translate_y(bar, 0) == reverse_y,
                   "a rapid photo tap reverses the toolbar from its current position");
            v5_host_test_advance(200);
            expect(lv_obj_get_child(photo, 0) == image && lv_obj_get_style_translate_y(bar, 0) == 0,
                   "reversing the toolbar neither replaces the photo nor leaves a displaced control");
        }
        tap(260, 560);
        expect(has_label(lw_v5_root(), data->photos[lw_v5_photo_index()].description),
               "full-screen caption opens the complete photo note");
        screenshot(out, "13b-fullscreen-details");
        tap(770, 179);
        control(LW_V5_BACK);
        control(LW_V5_BACK);
        tap(920, 265);
        expect(lw_v51_memoir_active(), "bookshelf opens memoir");
        screenshot(out, "12-memoir");
        if (walkthrough && lw_v51_memoir_active()) {
            tap(871, 541);
            v5_host_test_advance(450);
            expect(lw_v51_gift_active(), "memoir can replay the gift");
            tap(935, 51);
        } else if (lw_v51_memoir_active()) {
            tap(919, 54);
        }
    }

    /* Even when legacy room curtain/vine loops are installed, a closed
     * window may not schedule either; room glass rain is checked separately. */
    if (has_card_file(root, "weather/room-clear-day-curtain.lwfa")) {
        for (unsigned i = 0; i < 25; ++i) {
            v5_host_test_advance(100);
            wait_for_asset_worker(3);
        }
        expect(lw_v52_effects_loop_count() == 0 && lw_v52_effects_sample().gust_count == 0 &&
               lw_v52_effects_sample().wind_streaks == 0,
               "closed room never mounts the old dry curtain or vine loops");
    }
    chinese_input(root, out);
    lw_v5_reminders_open();
    screenshot(out, "14-todo-list");
    tap(861, 535);
    tap(130, 195);
    tap(440, 520);
    expect(has_label(lw_v5_root(), "保存待办"), "reminder UI supports editing a todo");
    screenshot(out, "15-todo-editor");
    tap(870, 520);
    expect(!has_label(lw_v5_root(), "保存待办"), "untimed todo is saved in the same list");
    tap(877, 66);
    v5_host_test_advance(1100);
    lw_v5_reminder_room_row_t rows[3];
    const unsigned count = lw_v5_reminders_room(rows, 3);
    for (unsigned i = 0; i < count; ++i) {
        if (!strcmp(rows[i].title, "喝水")) {
            tap(770, 442 + (3 - (int)count) * 31 + 34 + (int)i * 31 + 13);
            lw_v5_reminder_room_row_t remaining[3];
            expect(lw_v5_reminders_room(remaining, 3) == count - 1,
                   "room checkbox completes an untimed todo");
            break;
        }
    }
    if (walkthrough && data->reminder_count > 0 && !data->reminders[0].undated) {
        const unsigned before = v5_host_test_chimes();
        set_home_time(20, 30);
        expect(v5_host_test_chimes() == before + 1, "timed reminder chimes over room");
        screenshot(out, "16-alert");
        tap(697, 407);
        expect(!has_label(lv_layer_top(), "确认完成"), "dismiss returns to previous page");
    }
    if (root != NULL) {
        expect(v5_host_restart(NULL) && !lw_v51_ime_uses_card_font(), "removing the card clears its typing font");
        expect(v5_host_restart(root) && lw_v51_ime_uses_card_font(), "loading the card again restores its typing font");
    }
    printf("Our Little Home native LVGL: %u checks, %u failures\n", s_checks, s_failures);
    return s_failures ? 1 : 0;
}


static bool observe_pet_excursion(bool courtyard)
{
    bool (*position)(int *, int *) = courtyard ?
        lw_v51_courtyard_cat_position : lw_v51_room_pet_position;
    int x = 0, y = 0, previous = 0, exit_steps = 0, return_steps = 0;
    bool was_inside = false, reached_edge = false, absent = false, returned = false;
    unsigned absent_at = 0;
    for (unsigned ms = 100; ms <= 215000u; ms += 100u) {
        v5_host_test_advance(100);
        if (!position(&x, &y)) {
            if (reached_edge && !absent) { absent = true; absent_at = ms; }
            continue;
        }
        const int edgeward = courtyard ? y : -x;
        const bool inside = courtyard ? y < 550 : x > 200;
        const int offscreen = courtyard ? 640 : 100;
        if (inside && !absent) was_inside = true;
        if (was_inside && !absent && edgeward > (courtyard ? 530 : -150) &&
            edgeward > previous && edgeward - previous < 25) ++exit_steps;
        if (was_inside && edgeward >= offscreen && exit_steps >= 4) reached_edge = true;
        if (absent && !returned) {
            if (ms - absent_at < 14500u || edgeward < offscreen) return false;
            returned = true;
        }
        if (returned && edgeward < previous && previous - edgeward < 25) ++return_steps;
        if (returned && inside) return return_steps >= 4;
        previous = edgeward;
    }
    return false;
}

static void check_moving_lamps(const char *root, const char *out)
{
    if (!has_card_file(root, "courtyard.lwfa")) return;
    const bool expect_room_map = has_card_file(root, "lighting/cat.walk.lwn");
    const bool expect_yard_map = has_card_file(root, "lighting/cat.left.lwn");
    const bool film = getenv("LW_TEST_CAPTURE_LIGHTING") != NULL;
    control(LW_V5_SET_WEATHER);
    control(LW_V5_WEATHER_CLEAR);
    control(LW_V5_CANCEL);
    set_home_time(22, 12);
    lw_v5_show(LW_V5_NIGHT);
    int x = 0, y = 0;
    bool room_ready = false;
    int previous_room_x = 0;
    bool previous_room_sample = false;
    /* Scene swaps no longer reset the cat to the first patrol waypoint.
     * Compare the next actual rug-to-lamp passage on the live schedule. */
    for (unsigned i = 0; i < 1400u && !room_ready; ++i) {
        v5_host_test_advance(100);
        if (i < 55u) wait_for_asset_worker(4);
        const bool visible = lw_v51_room_pet_position(&x, &y);
        room_ready = visible && previous_room_sample && x > previous_room_x &&
                     x >= 381 && x < 485 && y > 465 &&
                     (!expect_room_map || lw_v51_room_pet_has_normal_map());
        previous_room_sample = visible;
        previous_room_x = x;
    }
    expect(room_ready, "the room lamp shades an actual moving pet with a matching normal pack if present");
    if (!room_ready) return;
    const int first_x = x;
    expect(first_x < 485 && y > 465, "the first indoor pet sample is away from the lamp");
    screenshot(out, "lighting-room-far");
    bool near_lamp = false;
    unsigned frame = 0;
    for (unsigned i = 0; i < 120 && !near_lamp; ++i) {
        v5_host_test_advance(100);
        if (film) {
            char stem[56];
            snprintf(stem, sizeof(stem), "moving-light-room-%03u", frame++);
            screenshot(out, stem);
        }
        near_lamp = lw_v51_room_pet_position(&x, &y) && x >= 788;
    }
    expect(near_lamp && x - first_x > 285 && y < 450, "the indoor cat walks through the pool of the table lamp");
    screenshot(out, "lighting-room-near");
    expect(observe_pet_excursion(false), "the room cat walks out, stays away, and walks back in through the left edge");

    lw_v5_show(LW_V5_COURTYARD);
    expect(v5_host_wait_for_courtyard() && lw_v51_courtyard_is_night(),
           "the courtyard opens at night for the wall-lamp test");
    bool lit_sample = false, distant = false;
    frame = 0;
    for (unsigned i = 0; i < 1500u && !distant; ++i) {
        v5_host_test_advance(80);
        if (expect_yard_map && i < 100u) wait_for_asset_worker(2);
        if (!lw_v51_courtyard_cat_position(&x, &y)) continue;
        const bool mapped = lw_v51_courtyard_cat_has_normal_map();
        if (!lit_sample && x > 690 && (!expect_yard_map || mapped)) {
            screenshot(out, "lighting-yard-near");
            lit_sample = true;
        }
        if (film && lit_sample) {
            char stem[56];
            snprintf(stem, sizeof(stem), "moving-light-yard-%03u", frame++);
            screenshot(out, stem);
        }
        if (lit_sample && x < 500 && (!expect_yard_map || mapped)) {
            screenshot(out, "lighting-yard-far");
            distant = true;
        }
    }
    expect(lit_sample && distant, "the courtyard cat crosses the wall lamp with authored walk normals when provided");
    expect(observe_pet_excursion(true), "the courtyard cat walks out, stays away, and walks back in through the foreground");
    tap_scene_nav();
    expect(lw_v5_page() == LW_V5_NIGHT, "leaving a lit courtyard reaches the same night room");
}

static void check_cat_bed_state(const char *root, const char *out)
{
    if (!has_card_file(root, "courtyard.lwfa")) return;
    lw_v5_show(LW_V5_NIGHT);
    int x = 0, y = 0;
    bool went_to_bed = false;
    bool authored_entry=false, authored_idle=false, handoff_gap=false;
    const bool authored_card=has_card_file(root,"weather/room-cat-bed-entry.lwbm") &&
                             has_card_file(root,"weather/room-cat-bed-idle.lwbm");
    const bool film = getenv("LW_TEST_CAPTURE_CAT_BED") != NULL;
    unsigned footfall = 0, departure = 0;
    for (unsigned i = 0; i < 5200u && !lw_v51_room_cat_napping(); ++i) {
        v5_host_test_advance(100);
        if (i < 50u || (authored_card && x > 790)) wait_for_asset_worker(3);
        authored_entry |= lw_v51_room_cat_bed_motion()==1 && lw_v51_room_pet_has_normal_map();
        handoff_gap |= authored_entry && lw_v51_room_cat_napping() &&
                      lw_v51_room_cat_bed_motion()==0;
        if (lw_v51_room_pet_position(&x, &y)) {
            if (x > 854 && x < 915) went_to_bed = true;
            if (film && x > 805) {
                char name[40];
                snprintf(name, sizeof(name), "cat-bed-move-%03u", footfall++);
                screenshot(out, name);
            }
        }
    }
    const bool napping = lw_v51_room_cat_napping() && lw_v51_room_pet_position(&x, &y);
    expect(went_to_bed && napping && x == 923 && y == 405,
           "cat walks to the bookshelf pet bed and settles into its closed-eye pose");
    if (!napping) return;
    if (authored_card) {
        lv_display_t *d=lv_display_get_default();
        if (d) lw_v51_perf_attach(d,&cat_bed_perf,cat_bed_clock_us);
        for (unsigned i=0;i<23;++i) {
            wait_for_asset_worker(3);
            v5_host_test_advance(100);
            handoff_gap |= authored_entry && !authored_idle && lw_v51_room_cat_bed_motion()==0;
            authored_idle |= lw_v51_room_cat_bed_motion()==2 && lw_v51_room_pet_has_normal_map();
            if (film) {
                char name[48];
                snprintf(name,sizeof(name),"cat-bed-authored-idle-%03u",i);
                screenshot(out,name);
            }
        }
        expect(!handoff_gap, "authored sleep starts without a flash of the fallback pose");
        expect(authored_entry && authored_idle,
               "the two reviewed cat-bed clips play with matching normals");
        if (d) {
            const lw_v51_perf_result_t perf=lw_v51_perf_take(&cat_bed_perf);
            expect(perf.frames>0 && perf.full_frames==0,
                   "cat sleeping uses local redraws without full frames");
            printf("Cat-bed idle: %u updates, %u full-screen, %llu area pixels\n",
                   (unsigned)perf.frames,(unsigned)perf.full_frames,
                   (unsigned long long)perf.pixels);
        }
    }
    screenshot(out, "cat-napping-bed");
    for (unsigned repeat = 0; repeat < 2; ++repeat) {
        lw_v5_show(LW_V5_COURTYARD);
        bool isolated = v5_host_wait_for_courtyard();
        for (unsigned i = 0; i < 16; ++i) {
            v5_host_test_advance(100);
            isolated &= !lw_v51_courtyard_cat_position(NULL, NULL);
        }
        expect(isolated, "the sleeping cat cannot appear in the courtyard");
        if (repeat == 0) screenshot(out, "cat-asleep-yard-view");
        lw_v5_show(LW_V5_NIGHT);
        for (unsigned i = 0; i < 110u && !lw_v51_room_cat_napping(); ++i) {
            v5_host_test_advance(25);
            wait_for_asset_worker(3);
        }
        expect(lw_v51_room_cat_napping() && lw_v51_room_pet_position(&x, &y) && x == 923 && y == 405,
               "the same nap and bed contact survive returning to the room");
        if (repeat == 0) screenshot(out, "cat-asleep-back-room");
    }
    lw_v5_show(LW_V5_COURTYARD);
    bool stays_home = v5_host_wait_for_courtyard();
    for (unsigned i = 0; i < 54; ++i) {
        v5_host_test_advance(1000);
        stays_home &= !lw_v51_courtyard_cat_position(NULL, NULL);
    }
    expect(stays_home, "an expired nap never causes the cat to wake outside");
    lw_v5_show(LW_V5_NIGHT);
    bool wakes_at_bed = false;
    for (unsigned i = 0; i < 120u; ++i) {
        v5_host_test_advance(25);
        wait_for_asset_worker(3);
        if (lw_v51_room_pet_position(&x, &y)) {
            wakes_at_bed = !lw_v51_room_cat_napping() && x >= 910 && y < 420;
            break;
        }
    }
    expect(wakes_at_bed, "cat walks back onto the floor from the bed after the nap expires");
    if (film && wakes_at_bed) for (unsigned i = 0; i < 27u; ++i) {
        char name[40];
        snprintf(name, sizeof(name), "cat-bed-wake-%03u", departure++);
        screenshot(out, name);
        v5_host_test_advance(100);
    }
}

LV_FONT_DECLARE(lw_font_device_18);
LV_FONT_DECLARE(lw_font_device_22);

static bool glyphs_available(const lv_font_t *font, const char *text)
{
    uint32_t offset = 0;
    while (text[offset] != '\0') {
        const uint32_t codepoint = lv_text_encoded_next(text, &offset);
        lv_font_glyph_dsc_t glyph;
        if (!lv_font_get_glyph_dsc(font, &glyph, codepoint, 0) || glyph.is_placeholder) return false;
    }
    return true;
}

static void check_weather_effect_clock(void)
{
    static const unsigned cadences[][5] = {
        {16, 16, 16, 16, 16}, {32, 32, 32, 32, 32},
        {48, 48, 48, 48, 48}, {48, 11, 29, 23, 44},
    };
    const uint32_t period = 120u * LW_V52_LOOP_ONE;
    for (unsigned i = 0; i < sizeof(cadences) / sizeof(cadences[0]); ++i) {
        const uint32_t speed = LW_V52_LOOP_ONE;
        uint32_t phase = 0;
        unsigned frames = 0, total = 0;
        for (unsigned j = 0; total < 12000; ++j) {
            unsigned dt = cadences[i][j % 5u];
            if (dt > 12000u - total) dt = 12000u - total;
            total += dt;
            phase = lw_v52_loop_advance(phase, period, dt, speed);
            if (phase >= period) {
                phase -= period;
                ++frames;
            }
        }
        expect(frames == 100 && phase == 0, "authored 120 ms animation keeps time at fixed and jittered UI cadences");
    }
    expect(lw_v52_loop_advance(period, period, 250u, LW_V52_LOOP_ONE) == 130u * LW_V52_LOOP_ONE,
           "one long tick coalesces overdue steps without skipping the pending cache page");
}

static void check_gust_clock(void)
{
    lw_v52_gust_t gust = {.random = 17u};
    unsigned burst = 0, quiet = 0, previous_burst = 0, transitions = 0;
    bool varied = false;
    const uint32_t start = UINT32_MAX - 5000u;
    bool previous = false;
    for (unsigned elapsed = 0; elapsed < 180000u; elapsed += 50u) {
        const unsigned strength = lw_v52_gust_step(&gust, start + elapsed, false);
        const bool blowing = strength != 0;
        if (blowing && !previous) {
            expect(quiet >= (transitions ? 10200u : 2400u),
                   "wind waits through a real calm period, even across timer rollover");
            quiet = 0;
        }
        if (!blowing && previous) {
            expect(burst >= 1450u && burst <= 3450u, "gust has bounded duration");
            varied |= previous_burst != 0 && previous_burst != burst;
            previous_burst = burst;
            burst = 0;
            ++transitions;
        }
        if (blowing) burst += 50u;
        else quiet += 50u;
        previous = blowing;
    }
    expect(varied && transitions >= 5 && transitions <= 14, "gusts vary but are not continuous");
    lw_v52_gust_reset(&gust, 200000);
    expect(!lw_v52_gust_step(&gust, 200050, true), "after reset a gust does not replay immediately");
}

static void check_blank_weather(void)
{
    swipe(980, 10, 0, 115);
    expect(lw_v51_controls_active(), "storm room opens controls without covering its motion timer");
    const uint32_t active_tick = lw_v52_effects_sample().updated;
    v5_host_test_advance(550);
    expect(lw_v52_effects_sample().updated != active_tick,
           "weather still animates beneath translucent controls");
    tap(870, 397);
    const uint32_t blank_tick = lw_v52_effects_sample().updated;
    const unsigned blank_steps = lw_v52_effects_glass_steps();
    const uint32_t blank_requests = lw_v52_weather_art_stats().prefetched;
    v5_host_test_advance(4200);
    expect(lw_v52_effects_sample().updated == blank_tick && lw_v52_effects_glass_steps() == blank_steps,
           "actual screen blank stops the storm room effect timer and authored frames");
    expect(lw_v52_weather_art_stats().prefetched == blank_requests,
           "the blank storm room queues no new weather asset reads");
    tap(501, 338);
    expect(lw_v52_effects_sample().updated != blank_tick &&
           (!blank_steps || (lw_v52_effects_glass_steps() >= blank_steps &&
                             lw_v52_effects_glass_steps() <= blank_steps + 3)),
           "room resumes without replaying the time spent blank");
}

static bool wait_yard_weather(lw_env_art_t art, bool night, bool *saw_approach,
                             bool *effects_agree)
{
    for (unsigned i = 0; i < 100; ++i) {
        v5_host_test_advance(100);
        wait_for_asset_worker(12);
        const lw_v52_effects_sample_t frame = lw_v52_effects_sample();
        if (lw_v51_courtyard_approaching_shelter()) {
            if (saw_approach) *saw_approach = true;
            *effects_agree &= frame.art < LW_ENV_ART_RAIN && frame.drops == 0 && !frame.flash;
        }
        if (frame.art != LW_ENV_ART_STORM) *effects_agree &= !frame.flash;
        if (frame.art < LW_ENV_ART_RAIN)
            *effects_agree &= frame.drops == 0 && frame.umbrella_drips == 0 && frame.ripples == 0;
        if (frame.active && frame.art == art && frame.night == night) return true;
    }
    return false;
}

static void check_live_courtyard_weather(const char *root, const char *out)
{
    if (!has_card_file(root, "weather/courtyard-rain-day.lwr") ||
        !has_card_file(root, "weather/courtyard-storm-day.lwr") ||
        !has_card_file(root, "weather/courtyard-storm-night.lwr")) return;
    lw_weather_snapshot_t observation = {
        .valid = true, .online = true, .status = LW_WEATHER_READY,
        .temperature_c = 12, .wind_direction_deg = 190, .wind_gust_kmh = -1,
        .city = "Xiangtan"
    };
    v5_host_test_weather(observation);
    set_home_time(10, 30);
    lw_v5_show(LW_V5_COURTYARD);
    bool agree = true, approach = false;
    expect(wait_yard_weather(LW_ENV_ART_CLEAR, false, NULL, &agree),
           "automatically observed clear courtyard begins on the actual clear plate");
    if (getenv("LW_WEATHER_MOTION_PREVIEW")) motion_capture(out, 285);
    /* Give waiting-room actors time to mount so the shelter lead-in is tested. */
    for (unsigned i = 0; i < 12; ++i) {
        v5_host_test_advance(100);
        wait_for_asset_worker(9);
    }
    observation.weather_code = 63;
    observation.precipitation_mm = 2;
    v5_host_test_weather(observation);
    expect(wait_yard_weather(LW_ENV_ART_RAIN, false, &approach, &agree) && approach,
           "live rain lets the pets approach before publishing the rain painting");
    const unsigned rain_at_start = lw_v52_effects_sample().rain_ticks;
    bool saw_bead = false, saw_ripple = false;
    for (unsigned i = 0; i < 38; ++i) {
        v5_host_test_advance(72);
        wait_for_asset_worker(2);
        const lw_v52_effects_sample_t water = lw_v52_effects_sample();
        saw_bead |= water.umbrella_drips != 0;
        saw_ripple |= water.ripples != 0;
    }
    expect(lw_v52_effects_sample().rain_ticks > rain_at_start + 20,
           "outdoor rain streaks keep falling on the committed rain plate");
    if (has_card_file(root, "weather/wet-layout.bin"))
        expect(saw_bead && saw_ripple,
               "aligned wet overlay shows independent moving umbrella drips and expanding puddle rings");
    screenshot(out, "weather-live-yard-rain");
    if (getenv("LW_WEATHER_MOTION_PREVIEW")) motion_capture(out, 170);
    observation.weather_code = 95;
    v5_host_test_weather(observation);
    expect(wait_yard_weather(LW_ENV_ART_STORM, false, NULL, &agree),
           "a live storm replaces the current rainy plate");
    tap(785, 60);
    expect(wait_yard_weather(LW_ENV_ART_STORM, true, NULL, &agree),
           "the night lantern switches to the actual night storm plate");
    screenshot(out, "weather-live-yard-storm-night");
    if (getenv("LW_WEATHER_MOTION_PREVIEW")) motion_capture(out, 130);
    observation.weather_code = 0;
    observation.precipitation_mm = 0;
    v5_host_test_weather(observation);
    expect(wait_yard_weather(LW_ENV_ART_CLEAR, true, NULL, &agree) && agree,
           "clearing the sky removes rain and flash; no dry frame showed a rain or thunder preview");
    screenshot(out, "weather-live-yard-clear-night");
    tap_scene_nav();
}

static void check_room_weather_replacement(const char *root, const char *out)
{
    if (!has_card_file(root, "weather/room-storm-night.lwr") ||
        !has_card_file(root, "weather/room-rain-night.lwr") ||
        !has_card_file(root, "weather/room-clear-night-curtain.lwfa")) return;
    set_home_time(22, 30);
    const struct { lw_v5_control_t control; lw_env_art_t art; } cases[] = {
        {LW_V5_WEATHER_CLEAR, LW_ENV_ART_CLEAR},
        {LW_V5_WEATHER_RAIN, LW_ENV_ART_RAIN},
        {LW_V5_WEATHER_CLEAR, LW_ENV_ART_CLEAR},
        {LW_V5_WEATHER_STORM, LW_ENV_ART_STORM},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        lw_v5_show(LW_V5_SETTINGS);
        control(LW_V5_SET_WEATHER);
        control(cases[i].control);
        control(LW_V5_CANCEL);
        lw_v5_show(LW_V5_NIGHT);
        bool settled = false;
        for (unsigned poll = 0; poll < 260; ++poll) {
            wait_for_asset_worker(5);
            v5_host_test_advance(35);
            const lw_v52_effects_sample_t sample = lw_v52_effects_sample();
            if (sample.active && sample.night && sample.art == cases[i].art &&
                (cases[i].art == LW_ENV_ART_CLEAR || lw_v52_effects_glass_steps() >= 2)) {
                settled = true;
                break;
            }
        }
        expect(settled, "night room switches plates and resumes wet glass without restarting");
        expect(!lw_v51_room_has_pair() || lw_v51_room_pair_relit(),
               "the regular seated actors use room lighting in night weather");
        /* Let the clear curtain/vine actively stream before the next switch. */
        for (unsigned warm = 0; warm < 40; ++warm) {
            wait_for_asset_worker(4);
            v5_host_test_advance(35);
        }
    }
    screenshot(out, "weather-room-storm-night-replacement");
}

static void life_preview_frames(const char *out, const char *prefix, unsigned frames)
{
    const char *mode = getenv("LW_NEW_LIFE_CAPTURE");
    if (!mode || (strcmp(mode, "knits") == 0 && strcmp(prefix, "snow-room-clip") != 0)) return;
    for (unsigned i=0;i<frames;++i) {
        char name[60];
        snprintf(name,sizeof(name),"%s-%04u",prefix,i);
        v5_host_test_advance(40);
        screenshot(out,name);
    }
}

static lv_obj_t *life_visible_line(lv_obj_t *object, const char *line)
{
    if (!object || lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN)) return NULL;
    if (lv_obj_check_type(object, &lv_label_class) && strcmp(lv_label_get_text(object), line) == 0)
        return object;
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); ++i) {
        lv_obj_t *found = life_visible_line(lv_obj_get_child(object, (int32_t)i), line);
        if (found) return found;
    }
    return NULL;
}

static int life_speaker_side(lv_obj_t *line, bool yard)
{
    lv_obj_t *panel = lv_obj_get_parent(line);
    lv_obj_update_layout(panel);
    lv_area_t area;
    lv_obj_get_coords(panel, &area);
    const bool compact = lv_obj_get_width(panel) <= 266 && lv_obj_get_height(panel) <= 64 &&
        area.y1 >= 150 && area.y2 <= 244;
    expect(compact, "visible speech stays compact, beside the head instead of over the scene");
    if (!compact) return 0;
    if (area.x2 >= 390 && area.x2 <= (yard ? 428 : 412)) return -1;
    if (area.x1 >= (yard ? 641 : 618) && area.x1 <= 680) return 1;
    return 0;
}

static void check_plain_room_lighting(const char *out)
{
    lw_v5_show(LW_V5_SETTINGS);
    control(LW_V5_SET_WEATHER);
    control(LW_V5_WEATHER_CLEAR);
    control(LW_V5_CANCEL);
    v5_host_test_clock((lw_date_t){2026,11,29},22,10,true);
    lw_v5_show(LW_V5_NIGHT);
    for (unsigned i=0;i<55;++i) {
        wait_for_asset_worker(2);
        v5_host_test_advance(65);
    }
    expect(lw_v51_room_has_pair() && !lw_v51_room_winter_visible() && lw_v51_room_pair_relit(),
           "ordinary clothes use the same fixture lighting without the winter wardrobe");
    screenshot(out,"room-night-default-lit");
    if (getenv("LW_DEFAULT_LIGHT_CAPTURE")) {
        for (unsigned i=0;i<95;++i) {
            char name[52];
            snprintf(name,sizeof(name),"room-night-default-%04u",i);
            wait_for_asset_worker(2);
            v5_host_test_advance(40);
            screenshot(out,name);
        }
    }
    v5_host_test_clock((lw_date_t){2026,11,29},10,30,true);
    lw_v5_show(LW_V5_HOME);
    v5_host_test_advance(400);
    expect(!lw_v51_room_pair_relit() && lw_v51_room_has_pair(),
           "daytime ordinary clothes return to original unlit sprite art");
}

static void check_snow_and_life(const char *root, const char *out)
{
    v5_host_test_clock((lw_date_t){2026, 11, 29}, 10, 30, true);
    lw_v5_show(LW_V5_SETTINGS);
    control(LW_V5_SET_WEATHER);
    expect(has_label(lw_v5_root(), "下雪"), "snow is selectable from the actual weather settings");
    control(LW_V5_WEATHER_SNOW);
    control(LW_V5_CANCEL);
    expect(!lw_weather_is_enabled() && lw_environment_shared()->sky == LW_ENV_SKY_SNOW,
           "manual snow sets the shared snow mode without a network lookup");
    lw_v5_show(LW_V5_HOME);
    bool talked = false, replied = false, filmed = false;
    int talk_side = 0, reply_side = 0;
    unsigned talked_at = 0;
    const bool room_card = has_card_file(root, "weather/room-snow-day.lwr");
    for (unsigned i = 0; i < 230; ++i) {
        v5_host_test_advance(125);
        if (room_card) wait_for_asset_worker(2);
        lv_obj_t *line = life_visible_line(lw_v5_root(), "窗外有雪花。");
        if (!talked && line) {
            talked = true;
            talked_at = i;
            talk_side = life_speaker_side(line, false);
            v5_host_test_advance(150);
            screenshot(out, "resident-speech-room");
        }
        line = life_visible_line(lw_v5_root(), "坐这里也能看见。");
        if (!replied && line) {
            replied = true;
            reply_side = life_speaker_side(line, false);
            v5_host_test_advance(150);
            screenshot(out, "resident-speech-room-reply");
        }
        if (replied && !filmed && getenv("LW_NEW_LIFE_CAPTURE") &&
            strcmp(getenv("LW_NEW_LIFE_CAPTURE"), "knits") != 0) {
            life_preview_frames(out,"duo-talk",205);
            filmed = true;
        }
        if (talked && i >= talked_at + 80u) break;
    }
    expect(talked && replied && talk_side != 0 && talk_side == -reply_side,
           "unprefixed snow dialogue follows both actual speaker heads");
    const lw_v52_effects_sample_t indoor = lw_v52_effects_sample();
    expect(indoor.snow > 0 && indoor.ripples == 0 && indoor.drops == 0 &&
           (!room_card || lw_v51_room_has_weather_scene()),
           "room shows snow through the window and the optional winter plate must load");
    const bool wardrobe = has_card_file(root, "weather/room-wardrobe-winter.lww");
    const bool lounge = has_card_file(root, "weather/room-wardrobe-lounge.lww") &&
                        getenv("LW_LOUNGE_CORRUPT_FIXTURE") == NULL;
    expect(lw_v51_room_outfit() == (wardrobe ? LW_OUTFIT_KNITS :
           lounge ? LW_OUTFIT_LOUNGE : LW_OUTFIT_BASE),
           "manual snow prefers optional knits, then validated warm lounge, then original actors");
    if (wardrobe) {
        const unsigned count = lw_v51_room_winter_frame_count();
        expect(count == 3u || count == 8u || count == 15u || count == 16u,
               "valid winter wardrobe has a bounded frame count");
        unsigned seen = 0;
        for (unsigned i = 0; i < 170; ++i) {
            v5_host_test_advance(25);
            if (count >= 15u) wait_for_asset_worker(3);
            seen |= 1u << lw_v51_room_winter_frame();
        }
        expect(seen == ((1u << count) - 1u) && lw_v51_room_has_pair(),
               "the visible winter actors play the complete authored sequence");
        lw_v51_room_life_react();
        v5_host_test_advance(1000);
        expect(lw_v51_room_winter_visible(), "offline reactions preserve the active wardrobe");
        const bool eye_card = count == 3u && has_card_file(root, "weather/room-wardrobe-blink.lwb");
        unsigned lids[2] = {0};
        bool independent = false;
        for (unsigned i = 0; i < 295; ++i) {
            v5_host_test_advance(25);
            const unsigned left = lw_v51_room_winter_blink(0), right = lw_v51_room_winter_blink(1);
            lids[0] |= 1u << left;
            lids[1] |= 1u << right;
            independent |= (left == 2u) != (right == 2u);
        }
        expect(eye_card ? (lids[0] == 7u && lids[1] == 7u && independent) :
                          (lids[0] == 1u && lids[1] == 1u),
               "both eyelids use a distinct half and closed pose, with no broken legacy fallback");
    }
    screenshot(out, "snow-room");
    life_preview_frames(out,"snow-room-clip",wardrobe ? 195 : 54);
    if (wardrobe || getenv("LW_ROOM_LIGHT_CAPTURE")) {
        v5_host_test_clock((lw_date_t){2026, 11, 29}, 22, 10, true);
        lw_v5_show(LW_V5_NIGHT);
        for (unsigned i = 0; i < 60; ++i) {
            wait_for_asset_worker(3);
            v5_host_test_advance(75);
        }
        expect(lw_v51_room_winter_visible() && lw_v51_room_pair_relit(),
               "the actual winter sprite is lit in the snow-night room without changing the clip");
        for (unsigned i = 0; getenv("LW_ROOM_LIGHT_CAPTURE") && i < 78; ++i) {
            char name[48];
            snprintf(name, sizeof(name), "room-night-light-%04u", i);
            wait_for_asset_worker(2);
            v5_host_test_advance(40);
            screenshot(out, name);
        }
        v5_host_test_clock((lw_date_t){2026, 11, 29}, 10, 30, true);
        lw_v5_show(LW_V5_HOME);
        v5_host_test_advance(75);
        expect(!lw_v51_room_pair_relit(),"returning to day restores the untouched source colors");
    }
    expect(lw_v5_control(LW_V5_LIFE_DIARY) == NULL, "the closed room has no floating diary control");
    swipe(512, 587, 0, -100);
    v5_host_test_advance(350);
    expect(lw_v51_room_dock_visible() && has_label(lw_v5_root(), "日记") &&
           has_label(lw_v5_root(), "相册") && has_label(lw_v5_root(), "回忆录") &&
           has_label(lw_v5_root(), "情书") && has_label(lw_v5_root(), "待办") &&
           has_label(lw_v5_root(), "设置"), "the room dock shows all six destinations");
    screenshot(out, "room-dock-diary");
    control(LW_V5_LIFE_DIARY);
    expect(has_label(lw_v5_root(), "角色日记") &&
           (has_label(lw_v5_root(), "在窗边看见了雪花。") ||
            has_label(lw_v5_root(), "今天隔着窗陪对方看了一会雪。")),
           "a completed local snow conversation reaches the real diary UI");
    screenshot(out, "character-diary");
    life_preview_frames(out,"duo-diary",66);
    control(LW_V5_CANCEL);
    v5_host_test_advance(420);
    expect(lw_v5_page() == LW_V5_HOME && !has_label(lw_v5_root(), "角色日记") &&
           !lw_v51_room_dock_visible(), "closing the diary returns directly to the room");
    if (has_card_file(root, "courtyard-day.lwr")) {
        lw_v5_show(LW_V5_COURTYARD);
        expect(lw_v5_control(LW_V5_LIFE_DIARY) == NULL && !has_label(lw_v5_root(), "日记"),
               "the courtyard has no duplicate diary control");
        const bool art = has_card_file(root, "weather/courtyard-snow-day.lwr");
        bool snowy = false;
        int yard_side = 0;
        for (unsigned i = 0; i < 260; ++i) {
            v5_host_test_advance(90);
            wait_for_asset_worker(art ? 6 : 3);
            lv_obj_t *line = life_visible_line(lw_v5_root(), "雪落到石板上了。");
            if (!yard_side && line) {
                yard_side = life_speaker_side(line, true);
                v5_host_test_advance(150);
                screenshot(out, "resident-speech-courtyard");
            }
            const lw_v52_effects_sample_t yard = lw_v52_effects_sample();
            if (yard.snow > 0 && yard.breaths > 0 && (!art || yard.art == LW_ENV_ART_OVERCAST)) {
                snowy = true;
                if (yard.breaths > 1 && yard_side) break;
            }
        }
        expect(yard_side != 0, "courtyard speech is likewise placed beside the speaker's head");
        expect(snowy && lw_v52_effects_sample().drops == 0,
               "outdoor snow and cold breath run without liquid rain, including winter art when installed");
        int first=lw_v51_courtyard_winter_breath_level(0), second=lw_v51_courtyard_winter_breath_level(1);
        bool moved=false, separated=false;
        for (unsigned i=0;i<24;++i) {
            v5_host_test_advance(125);
            const int a=lw_v51_courtyard_winter_breath_level(0);
            const int b=lw_v51_courtyard_winter_breath_level(1);
            moved |= a>=0 && b>=0 && (first!=a || second!=b);
            separated |= a>=0 && b>=0 && a!=b;
        }
        if (art && has_card_file(root,"weather/courtyard-snow-idle-day.lwy")) {
            unsigned seen=0;
            for (unsigned i=0;i<125;++i) {
                wait_for_asset_worker(3);
                v5_host_test_advance(40);
                const int frame=lw_v51_courtyard_winter_idle_frame();
                if (frame>=0) seen |= 1u<<(unsigned)frame;
            }
            expect(seen==0xffffu && lw_v51_courtyard_winter_breath_level(0)<0,
                   "the reviewed Meowa winter idle plays all 16 frames without the fallback layer");
        } else {
            expect(art ? moved && separated : lw_v51_courtyard_winter_breath_level(0)<0,
                   "only the matched winter artwork has independent jacket breathing");
        }
        if (getenv("LW_YARD_BREATH_CAPTURE")) {
            for (unsigned i=0;i<148;++i) {
                char name[48];
                snprintf(name,sizeof(name),"yard-breath-%04u",i);
                v5_host_test_advance(40);
                screenshot(out,name);
            }
        }
        screenshot(out, "snow-courtyard");
        life_preview_frames(out,"snow-yard-clip",165);
        if (getenv("LW_SNOW_CAPTURE") != NULL) motion_capture(out, 240);
        if (art && has_card_file(root,"weather/courtyard-snow-idle-night.lwy")) {
            tap(785,60);
            unsigned seen=0;
            for (unsigned i=0;i<145;++i) {
                wait_for_asset_worker(3);
                v5_host_test_advance(45);
                const int frame=lw_v51_courtyard_winter_idle_frame();
                if (frame>=0 && lw_v52_effects_sample().night) seen |= 1u<<(unsigned)frame;
            }
            expect(seen==0xffffu,"the night Meowa idle plays a full cycle with the actual night plate");
            if (getenv("LW_YARD_BREATH_CAPTURE")) {
                for (unsigned i=0;i<78;++i) {
                    char name[48];
                    snprintf(name,sizeof(name),"yard-breath-night-%04u",i);
                    v5_host_test_advance(40);
                    screenshot(out,name);
                }
            }
            tap(785,60);
        }
    }
    if (wardrobe) {
        lw_v5_show(LW_V5_SETTINGS);
        control(LW_V5_SET_WEATHER);
        control(LW_V5_WEATHER_AUTO);
        control(LW_V5_CANCEL);
        lw_weather_snapshot_t reading = {.valid=true, .online=true, .status=LW_WEATHER_READY,
            .weather_code=0, .temperature_c=7, .wind_gust_kmh=-1, .city="Xiangtan"};
        v5_host_test_weather(reading);
        lw_v5_show(LW_V5_HOME);
        for (unsigned i = 0; i < 160 && !lw_v51_room_winter_visible(); ++i) {
            v5_host_test_advance(100);
            wait_for_asset_worker(4);
        }
        expect(lw_v51_room_winter_visible(), "fresh automatic cold sunny weather also selects knits");
        reading.temperature_c = 18;
        v5_host_test_weather(reading);
        v5_host_test_advance(2400);
        expect(!lw_v51_room_winter_visible() && lw_v51_room_has_pair(),
               "fresh mild temperature restores normal actors");
    }
}

static void check_lounge_wardrobe(const char *root, const char *out)
{
    if (!has_card_file(root, "weather/room-wardrobe-lounge.lww")) return;
    const bool film = getenv("LW_LOUNGE_CAPTURE") != NULL;
    const bool malformed = getenv("LW_LOUNGE_CORRUPT_FIXTURE") != NULL;
    lw_v5_show(LW_V5_SETTINGS);
    control(LW_V5_SET_WEATHER);
    control(LW_V5_WEATHER_AUTO);
    control(LW_V5_CANCEL);
    lw_weather_snapshot_t reading = {.valid=true, .online=true, .status=LW_WEATHER_READY,
        .weather_code=0, .temperature_c=12, .wind_gust_kmh=-1, .city="Xiangtan"};
    v5_host_test_weather(reading);
    set_home_time(10, 30);
    lw_v5_show(LW_V5_HOME);
    unsigned seen = 0, count = 0;
    for (unsigned i=0, shots=0; i<200u; ++i) {
        wait_for_asset_worker(4);
        v5_host_test_advance(40);
        if (lw_v51_room_outfit() != LW_OUTFIT_LOUNGE) continue;
        count = lw_v51_room_winter_frame_count();
        seen |= 1u << lw_v51_room_winter_frame();
        if (film && shots<83u) {
            char name[48];
            snprintf(name, sizeof(name), "lounge-room-%04u", shots++);
            screenshot(out, name);
        }
        if ((!film || shots==83u) && seen == ((1u << count) - 1u)) break;
    }
    if (malformed) {
        expect(seen==0u && lw_v51_room_has_pair(), "invalid optional lounge never hides the valid pair");
        return;
    }
    expect((count==15u || count==16u) && seen==((1u << count)-1u) &&
           lw_v51_room_has_pair(), "cool live weather selects the complete paired lounge animation");
    screenshot(out, "lounge-room");
    v5_host_test_clock((lw_date_t){2026,11,29},22,10,true);
    lw_v5_show(LW_V5_NIGHT);
    for (unsigned i=0; i<150u; ++i) {
        wait_for_asset_worker(4);
        v5_host_test_advance(40);
        if (lw_v51_room_outfit()==LW_OUTFIT_LOUNGE && lw_v51_room_pair_relit()) break;
    }
    expect(lw_v51_room_outfit()==LW_OUTFIT_LOUNGE && lw_v51_room_pair_relit(),
           "lounge pair is relit in the real night room");
    if (film) for (unsigned i=0; i<58u; ++i) {
        char name[48];
        snprintf(name, sizeof(name), "lounge-room-night-%04u", i);
        wait_for_asset_worker(4);
        v5_host_test_advance(40);
        screenshot(out, name);
    }
    screenshot(out, "lounge-room-night");
    reading.temperature_c = 26;
    v5_host_test_weather(reading);
    v5_host_test_advance(2400);
    expect(lw_v51_room_outfit()==LW_OUTFIT_BASE && lw_v51_room_has_pair(),
           "hot weather restores the complete original pair rather than leaving duplicate actors");
}

int v52_host_weather_test(const char *root, const char *out)
{
    check_weather_effect_clock();
    check_gust_clock();
    expect(glyphs_available(&lw_font_device_22, "天气设置：晴天多云阴天雨天雷雨，TF 卡 Wi-Fi 备份") &&
           glyphs_available(&lw_font_device_18, "已开启 · 已保存 · 无记录 · 保存失败 · 无 TF 卡") &&
           glyphs_available(&lw_font_device_18, "自动模式会使用公网 IP 确定大致位置，获取 Open-Meteo 天气。"),
           "device fonts cover CJK labels and ASCII via base font fallback");
    if (lw_v51_gift_active()) {
        tap(935, 51);
        v5_host_test_advance(500);
    }
    set_home_time(10, 30);
    lw_env_state_t *world = lw_environment_shared();
    lw_v5_show(LW_V5_SETTINGS);
    if (getenv("LW_UI_MOTION_CAPTURE") != NULL) {
        motion_capture(out, 8);
        motion_capture_tap(out, LW_V5_SET_WEATHER);
        motion_capture_tap(out, LW_V5_WEATHER_RAIN);
        motion_capture_tap(out, LW_V5_WEATHER_STORM);
        motion_capture_tap(out, LW_V5_WEATHER_CLEAR);
        motion_capture_tap(out, LW_V5_CANCEL);
    }
    expect(lw_v5_control(LW_V5_SET_WEATHER) != NULL, "settings exposes weather");
    expect(!lw_weather_is_enabled(), "no IP lookup before opting in");
    control(LW_V5_SET_WEATHER);
    expect(has_label(lw_v5_root(), "自动天气") && has_label(lw_v5_root(), "雷雨"),
           "weather dialog renders automatic and fixed choices");
    const void *icons[6] = {0};
    for (unsigned i = 0; i < 6; ++i) {
        lv_obj_t *card = lw_v5_control(LW_V5_WEATHER_AUTO + i);
        lv_obj_t *icon = card ? lv_obj_get_child(card, 2) : NULL;
        icons[i] = icon && lv_obj_check_type(icon, &lv_image_class) ? lv_image_get_src(icon) : NULL;
        bool distinct = icons[i] != NULL;
        for (unsigned j = 0; j < i; ++j) distinct &= icons[i] != icons[j];
        expect(distinct, "every weather card renders a unique image");
        expect(card && lv_obj_has_state(card, LV_STATE_CHECKED) == (i == 1), "only fixed sunny is selected at startup");
    }
    v5_host_test_advance(180);
    screenshot(out, "weather-settings");
    control(LW_V5_WEATHER_CLOUDY);
    lv_obj_t *cloudy = lw_v5_control(LW_V5_WEATHER_CLOUDY);
    lv_obj_t *cloud = lv_obj_get_child(cloudy, 2);
    expect(lv_obj_has_state(cloudy, LV_STATE_CHECKED) &&
           !lv_obj_has_state(lw_v5_control(LW_V5_WEATHER_CLEAR), LV_STATE_CHECKED) &&
           lv_obj_get_style_translate_y(cloud, 0) < 0, "selection stays in the sheet and the icon has live motion");
    (void)lv_obj_send_event(lw_v5_control(LW_V5_WEATHER_AUTO), LV_EVENT_CLICKED, NULL);
    expect(lv_obj_get_style_translate_y(cloud, 0) == 0 &&
           !lv_anim_get(cloud, NULL), "rapid reselection cancels the old icon animation");
    v5_host_test_advance(180);
    screenshot(out, "weather-settings-auto");
    control(LW_V5_CANCEL);
    v5_host_test_weather((lw_weather_snapshot_t){.status = LW_WEATHER_WAIT_NETWORK});
    v5_host_test_advance(1100);
    expect(lw_weather_is_enabled() && world->sky == LW_ENV_SKY_UNKNOWN &&
           world->art == LW_ENV_ART_OVERCAST && has_label(lw_v5_root(), "自动：请连接 Wi-Fi"),
           "opted-in automatic weather waits for Wi-Fi without inventing real data");

    lw_weather_snapshot_t observation = {.valid=true, .online=true, .status=LW_WEATHER_READY,
        .weather_code=63, .temperature_c=12, .wind_direction_deg=190, .wind_gust_kmh=-1,
        .precipitation_mm=2, .city="Xiangtan"};
    v5_host_test_weather(observation);
    v5_host_test_advance(1100);
    expect(world->art == LW_ENV_ART_RAIN && world->wind_dir_deg == 190 &&
           has_label(lw_v5_root(), "Xiangtan · 雨天  12 C"), "fresh observation becomes shared weather");

    expect(glyphs_available(&lw_font_device_22, "温度单位音乐自动播放庭院音效天气动画完整轻量开启关闭") &&
           glyphs_available(&lw_font_device_18, "风动、雨和天气细节风声、雨声和雷声不影响手动播放用于自动天气"),
           "more settings labels have actual CJK glyphs");
    screenshot(out, "settings-with-icons");
    control(LW_V5_SET_MORE);
    v5_host_test_advance(200);
    expect(has_label(lw_v5_root(), "更多设置") && has_label(lw_v5_root(), "完整"),
           "more settings displays the unchanged full-quality defaults");
    control(LW_V5_MORE_EFFECTS);
    control(LW_V5_MORE_AMBIENCE);
    control(LW_V5_MORE_MUSIC);
    control(LW_V5_MORE_TEMPERATURE);
    expect(world->quality == LW_ENV_QUALITY_REDUCED && has_label(lw_v5_root(), "轻量") &&
           has_label(lw_v5_root(), "Xiangtan · 雨天  54 F"),
           "weather detail and displayed Fahrenheit apply without changing the weather");
    const lw_v5_control_t more_ids[] = {LW_V5_MORE_EFFECTS, LW_V5_MORE_AMBIENCE, LW_V5_MORE_MUSIC,
                                       LW_V5_MORE_TEMPERATURE};
    for (unsigned i = 0; i < sizeof(more_ids) / sizeof(more_ids[0]); ++i)
        expect(lv_obj_has_state(lw_v5_control(more_ids[i]), LV_STATE_CHECKED), "additional option is active");
    screenshot(out, "more-settings");
    expect(v5_host_restart(root), "restart with optional settings saved");
    lw_v5_show(LW_V5_SETTINGS);
    control(LW_V5_SET_MORE);
    expect(world->quality == LW_ENV_QUALITY_REDUCED && has_label(lw_v5_root(), "轻量"),
           "rendering detail survives restart");
    for (unsigned i = 0; i < sizeof(more_ids) / sizeof(more_ids[0]); ++i) {
        expect(lv_obj_has_state(lw_v5_control(more_ids[i]), LV_STATE_CHECKED), "extra preference survives restart");
        control(more_ids[i]);
    }
    control(LW_V5_CANCEL);
    expect(world->quality == LW_ENV_QUALITY_FULL &&
           has_label(lw_v5_root(), "Xiangtan · 雨天  12 C"),
           "default visual detail and Celsius can be restored");

    control(LW_V5_SET_WEATHER);
    control(LW_V5_WEATHER_STORM);
    control(LW_V5_CANCEL);
    observation.weather_code = 0;
    v5_host_test_weather(observation);
    v5_host_test_advance(1200);
    expect(!lw_weather_is_enabled() && world->art == LW_ENV_ART_STORM &&
           world->wind_dir_deg == LW_ENV_DIR_UNKNOWN, "fixed weather ignores a later observation");
    expect(v5_host_restart(root) && !lw_weather_is_enabled() && world->art == LW_ENV_ART_STORM,
           "fixed weather survives a restart");

    if (root != NULL) {
        set_home_time(10, 30);
        if (has_card_file(root, "weather/room-storm-day.lwr")) {
            for (unsigned i = 0; i < 40 && lw_v52_effects_sample().art != LW_ENV_ART_STORM; ++i) {
                v5_host_test_advance(300);
                wait_for_asset_worker(15);
            }
            expect(lw_v5_page() == LW_V5_HOME && lw_v51_room_has_weather_scene(),
                   "room replaces the daylight fallback with an asynchronously loaded storm plate");
            if (has_card_file(root, "weather/room-glass-rain.lwfa")) {
                for (unsigned i = 0; i < 50 && lw_v52_effects_glass_steps() < 2; ++i) {
                    v5_host_test_advance(120);
                    wait_for_asset_worker(20);
                }
                expect(lw_v52_effects_glass_steps() >= 2,
                       "weather room advances the independent physical glass-water model");
            }
            const unsigned initial_steps = lw_v52_effects_glass_steps();
            bool trails = false;
            for (unsigned i = 0; i < 90; ++i) {
                v5_host_test_advance(40);
                trails |= lw_v52_effects_glass_sample().trails > 0;
            }
            const lw_v52_glass_sample_t physical = lw_v52_effects_glass_sample();
            expect(lw_v52_effects_glass_steps() > initial_steps + 45 &&
                   physical.beads > 4 && physical.right > 0 && physical.merges > 0 &&
                   physical.glides > 20 && trails && lw_v52_effects_loop_count() == 0,
                   "rain coalesces, slides, and leaves trails without a canned glass clip");
            screenshot(out, "weather-room-storm");
            if (getenv("LW_GLASS_PHYSICS_CAPTURE")) motion_capture(out, 185);
            tap(161, 102);
            v5_host_test_advance(500);
            const lw_v52_glass_sample_t opened = lw_v52_effects_glass_sample();
            expect(lw_v51_room_window_fraction() == 1024 && opened.right == 0 && opened.beads > 0,
                   "the open right sash sheds glass beads while the fixed left glass remains wet");
            if (getenv("LW_GLASS_PHYSICS_CAPTURE")) motion_capture(out, 100);
            tap(161, 102);
            v5_host_test_advance(520);
        }
    }
    const bool full_storm = has_card_file(root, "weather/room-storm-day.lwr");
    const lw_v52_effects_sample_t room_fx = lw_v52_effects_sample();
    expect((!full_storm || room_fx.active) && room_fx.art == (full_storm ? LW_ENV_ART_STORM : LW_ENV_ART_CLEAR),
           "room effects name the committed storm or legacy clear plate, not the requested artwork");
    if (!full_storm)
        expect(room_fx.drops == 0 && !room_fx.flash, "a legacy clear room does not render phantom storm effects");
    check_blank_weather();
    if (root != NULL && has_card_file(root, "courtyard-day.lwr")) {
        const bool yard_has_storm = has_card_file(root, "weather/courtyard-storm-day.lwr");
        lw_v5_show(LW_V5_COURTYARD);
        expect(has_label(lw_v5_root(), "正在加载"), "a storm visit begins under the loader");
        expect(v5_host_wait_for_courtyard(), "storm visit reaches the first visible frame");
        expect(lw_v5_page() == LW_V5_COURTYARD && lw_v51_courtyard_sheltered() == yard_has_storm,
               "the first visible storm frame already shelters pets on the loaded wet painting");
        const lw_v52_effects_sample_t yard_fx = lw_v52_effects_sample();
        expect(yard_fx.active && yard_fx.art == (yard_has_storm ? LW_ENV_ART_STORM : LW_ENV_ART_CLEAR) &&
               (yard_has_storm || (yard_fx.drops == 0 && !yard_fx.flash)),
               "the displayed yard, rain particles and flash agree even on a legacy card");
        if (yard_has_storm && has_card_file(root, "weather/rain.lwfa")) {
            unsigned head_mask = 0;
            for (unsigned i = 0; i < 100 && head_mask != 3u; ++i) {
                v5_host_test_advance(100);
                wait_for_asset_worker(3);
                head_mask |= lw_v51_courtyard_rain_head_mask();
            }
            expect(head_mask == 3u, "both authored umbrella faces animate on the exact storm backdrop");
        }
        screenshot(out, "weather-courtyard-storm");
        tap(82, 567);

        if (has_card_file(root, "weather/shelter-day.lwfa")) {
            lw_v5_show(LW_V5_SETTINGS);
            control(LW_V5_SET_WEATHER);
            control(LW_V5_WEATHER_RAIN);
            control(LW_V5_CANCEL);
            lw_v5_show(LW_V5_HOME);
            lw_v5_show(LW_V5_COURTYARD);
            bool approaching = false;
            for (unsigned i = 0; i < 120 && lw_v51_courtyard_shelter_frames() < 3u; ++i) {
                v5_host_test_advance(100);
                wait_for_asset_worker(14);
                approaching |= lw_v51_courtyard_approaching_shelter();
            }
            expect(!approaching && lw_v51_courtyard_sheltered(),
                   "an already rainy yard opens on the pets under shelter, not a sunny scene");
            expect(lw_v51_courtyard_shelter_frames() >= 3u && lw_v51_courtyard_rain_head_mask() == 0u,
                   "the baked day-rain plate uses the real Meowa shelter loop without mismatching face overlays");
            screenshot(out, "weather-courtyard-shelter-day");
            tap(82, 567);
        }
    }
    lw_v5_show(LW_V5_SETTINGS);
    control(LW_V5_SET_WEATHER);
    control(LW_V5_WEATHER_AUTO);
    control(LW_V5_CANCEL);
    observation.weather_code = 73;
    v5_host_test_weather(observation);
    v5_host_test_advance(1100);
    expect(world->sky == LW_ENV_SKY_SNOW && world->art == LW_ENV_ART_OVERCAST &&
           has_label(lw_v5_root(), "Xiangtan · 下雪  12 C"), "snow is named without inventing snow artwork");
    observation.stale = true;
    v5_host_test_weather(observation);
    v5_host_test_advance(1200);
    expect(world->sky == LW_ENV_SKY_UNKNOWN && world->art == LW_ENV_ART_OVERCAST,
           "expired observations fall back to a neutral scene");
    expect(v5_host_restart(root) && lw_weather_is_enabled(), "automatic opt-in survives a restart");
    check_live_courtyard_weather(root, out);

    lw_v5_show(LW_V5_SETTINGS);
    lv_obj_t *backup_switch = lw_v5_control(LW_V5_WIFI_BACKUP_SWITCH);
    const unsigned requests = v5_host_test_backup_requests();
    expect(backup_switch && !lv_obj_has_state(backup_switch, LV_STATE_CHECKED) &&
           has_label(lw_v5_root(), "未开启"), "TF switch defaults to off on the settings page");
    screenshot(out, "wifi-backup-settings-off");

    control(LW_V5_WIFI_BACKUP);
    expect(has_label(lw_v5_root(), "密码以明文储存，拿到卡的人可以查看。") &&
           lw_v5_control(LW_V5_WIFI_BACKUP_TOGGLE) == NULL,
           "the separate details entry explains plaintext without initiating consent");
    control(LW_V5_CANCEL);

    control(LW_V5_WIFI_BACKUP_SWITCH);
    expect(has_label(lw_v5_root(), "密码以明文储存，拿到卡的人可以查看。") &&
           !lv_obj_has_state(backup_switch, LV_STATE_CHECKED) &&
           requests == v5_host_test_backup_requests(), "opening the consent sheet does not opt in");
    control(LW_V5_CANCEL);
    expect(requests == v5_host_test_backup_requests(), "cancel does not queue a password write");

    control(LW_V5_WIFI_BACKUP_SWITCH);
    v5_host_test_backup_next(LW_PERSIST_PENDING);
    control(LW_V5_WIFI_BACKUP_TOGGLE);
    expect(has_label(lw_v5_root(), "机身：已保存    TF 卡：保存中") &&
           lv_obj_has_state(backup_switch, LV_STATE_DISABLED) &&
           !lv_obj_has_state(backup_switch, LV_STATE_CHECKED) &&
           lv_obj_has_state(lw_v5_control(LW_V5_WIFI_BACKUP_TOGGLE), LV_STATE_DISABLED) &&
           requests + 1 == v5_host_test_backup_requests(),
           "queued card write locks both controls without claiming success");
    control(LW_V5_CANCEL);
    control(LW_V5_WIFI_BACKUP_SWITCH);
    expect(requests + 1 == v5_host_test_backup_requests() &&
           has_label(lw_v5_root(), "保存中"), "pending row ignores a second tap after the sheet closes");

    v5_host_test_backup_result(LW_PERSIST_NO_CARD);
    v5_host_test_advance(1100);
    expect(has_label(lw_v5_root(), "无 TF 卡") &&
           !lv_obj_has_state(backup_switch, LV_STATE_CHECKED), "missing card is visible directly on the row");
    v5_host_test_backup_result(LW_PERSIST_FAILED);
    v5_host_test_advance(1100);
    expect(has_label(lw_v5_root(), "保存失败") &&
           !lv_obj_has_state(backup_switch, LV_STATE_CHECKED), "failed opt-in does not move the switch");
    control(LW_V5_WIFI_BACKUP);
    expect(has_label(lw_v5_root(), "机身：已保存    TF 卡：保存失败"),
           "card failure does not masquerade as a successful backup or an NVS failure");
    control(LW_V5_CANCEL);

    v5_host_test_backup_result(LW_PERSIST_EMPTY);
    v5_host_test_advance(1100);
    control(LW_V5_WIFI_BACKUP_SWITCH);
    control(LW_V5_WIFI_BACKUP_TOGGLE);
    expect(lv_obj_has_state(backup_switch, LV_STATE_CHECKED) &&
           has_label(lw_v5_root(), "备份已开启") &&
           has_label(lw_v5_root(), "机身：已保存    TF 卡：已保存"),
           "confirmed option displays the active switch and a successful card write separately");
    control(LW_V5_CANCEL);
    v5_host_test_advance(250);
    screenshot(out, "wifi-backup-settings-on");
    v5_host_test_backup_next(LW_PERSIST_FAILED);
    control(LW_V5_WIFI_BACKUP_SWITCH);
    expect(lv_obj_has_state(backup_switch, LV_STATE_CHECKED) &&
           has_label(lw_v5_root(), "保存失败"), "failed disable retains the active switch and surfaces the error");
    v5_host_test_backup_result(LW_PERSIST_EMPTY);
    control(LW_V5_WIFI_BACKUP_SWITCH);
    expect(!lv_obj_has_state(backup_switch, LV_STATE_CHECKED) &&
           has_label(lw_v5_root(), "未开启") &&
           lw_v5_control(LW_V5_CANCEL) == NULL, "settings switch disables backup directly");
    check_moving_lamps(root, out);
    check_cat_bed_state(root, out);
    check_room_weather_replacement(root, out);
    check_snow_and_life(root, out);
    check_lounge_wardrobe(root, out);
    check_plain_room_lighting(out);
    printf("V5.2 native weather: %u checks, %u failures\n", s_checks, s_failures);
    return s_failures ? 1 : 0;
}
