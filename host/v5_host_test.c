/* Real LVGL windowless pointer tests and native framebuffer evidence. SPDX-License-Identifier: MIT */
#include "v5_host_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_display.h"
#include "host_runtime.h"
#include "lw_content.h"
#include "lw_ui_clock.h"
#include "lw_v5.h"

static unsigned s_checks, s_failures;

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

static void reminder_editor(const char *out, bool sample)
{
    control(LW_V5_OPEN_REMINDERS);
    tap(861, 535);
    expect(has_label(lw_v5_root(), "保存提醒"), "tap opens a new reminder editor");
    tap(863, 195);
    tap(104, 182);
    tap(178, 182);
    tap(890, 538);
    expect(has_label(lw_v5_root(), "日常"), "device keyboard composes a Chinese title");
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
