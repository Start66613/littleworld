/* Real LVGL windowless pointer tests and native framebuffer evidence. SPDX-License-Identifier: MIT */
#include "v5_host_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_display.h"
#include "host_runtime.h"
#include "lw_assets.h"
#include "lw_content.h"
#include "lw_ui_clock.h"
#include "lw_v5.h"
#include "lw_v51_controls.h"
#include "lw_v51_courtyard.h"
#include "lw_v51_gift.h"
#include "lw_v51_motion.h"
#include "lw_v51_room.h"
#include "lw_v5_reminders_ui.h"
#include "lw_v51_ime.h"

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

static void check_courtyard(const char *out)
{
    if (lw_v5_control(LW_V5_OPEN_COURTYARD) == NULL) {
        tap(132, 98);
        expect(lw_v5_page() == LW_V5_HOME, "older cards leave the room open at the window");
        return;
    }

    control(LW_V5_OPEN_COURTYARD);
    expect(lw_v5_page() == LW_V5_COURTYARD && lw_v51_courtyard_ready() &&
           !lw_v51_courtyard_is_night(), "room window opens the daytime courtyard");
    screenshot(out, "18-courtyard-day");

    tap(785, 78);
    expect(lw_v51_courtyard_is_night(), "wall lantern switches the courtyard to night");
    screenshot(out, "19-courtyard-night");
    tap(785, 78);
    expect(!lw_v51_courtyard_is_night(), "wall lantern restores daylight");

    tap(286, 416);
    screenshot(out, "20-courtyard-puppy");
    v5_host_test_advance(720);
    tap(965, 245);
    expect(lw_v51_courtyard_dragon_visible(), "gate calls the dragon");
    v5_host_test_advance(4200);
    screenshot(out, "21-courtyard-dragon");
    v5_host_test_advance(15000);
    expect(!lw_v51_courtyard_dragon_visible(), "dragon leaves after crossing the courtyard");

    tap(150, 100);
    expect(lw_v5_page() == LW_V5_HOME && !lw_v51_courtyard_ready(),
           "courtyard window returns to the room and releases outdoor assets");

    tap(788, 242);
    control(LW_V5_OPEN_COURTYARD);
    expect(lw_v5_page() == LW_V5_COURTYARD && lw_v51_courtyard_is_night(),
           "courtyard enters at night from the dark room");
    tap(82, 567);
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
    lw_v51_motion_enter(obj, LW_V51_MOTION_Y, 10, 120);
    lw_v51_motion_enter(obj, LW_V51_MOTION_Y, 0, 0);
    expect(lv_obj_get_style_translate_y(obj, 0) == 0 && lv_anim_get(obj, NULL) == NULL,
           "hidden or interrupted controls can reset their position immediately");
    lw_v51_motion_enter(obj, LW_V51_MOTION_Y, 10, 120);
    lv_obj_delete(obj);
    v5_host_test_advance(140);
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
    check_courtyard(out);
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

    if (root != NULL && data->photo_count > 0) {
        tap(508, 140);
        expect(lw_v5_page() == LW_V5_ALBUM, "wall frame opens real album");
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
