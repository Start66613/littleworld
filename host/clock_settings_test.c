/* Headless interaction checks for the offline date editor. SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include "host_display.h"
#include "lw_clock_settings.h"
#include "lw_os.h"
#include "lw_ui_clock.h"
#include "lw/lw_platform.h"

static lw_day_t s_clock;
static uint32_t s_now;
static bool s_reject_time;
static unsigned s_writes;
static size_t s_draft_length;
static uint8_t s_draft[16];

static uint32_t now_ms(void)
{
    return s_now;
}

static bool set_manual(lw_date_t date, unsigned hour, unsigned minute)
{
    return !s_reject_time &&
           lw_day_set_manual(&s_clock, date.year, date.month, date.day,
                             (int)hour, (int)minute, 480, now_ms());
}

static bool read_draft(const char *key, void *buffer, size_t *length)
{
    if (strcmp(key, "lwclockdraft") != 0 || s_draft_length == 0 || *length < s_draft_length) {
        return false;
    }
    memcpy(buffer, s_draft, s_draft_length);
    *length = s_draft_length;
    return true;
}

static bool write_draft(const char *key, const void *buffer, size_t length)
{
    if (strcmp(key, "lwclockdraft") != 0 || length > sizeof(s_draft)) {
        return false;
    }
    memcpy(s_draft, buffer, length);
    s_draft_length = length;
    ++s_writes;
    return true;
}

static lv_obj_t *find_label(lv_obj_t *root, const char *text)
{
    if (lv_obj_check_type(root, &lv_label_class) && strcmp(lv_label_get_text(root), text) == 0) {
        return root;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i) {
        lv_obj_t *match = find_label(lv_obj_get_child(root, (int32_t)i), text);
        if (match != NULL) return match;
    }
    return NULL;
}

static bool tap_label(lv_obj_t *root, const char *text)
{
    lv_obj_t *label = find_label(root, text);
    lv_indev_t *input = lv_indev_get_next(NULL);
    if (label == NULL || input == NULL) return false;
    lv_obj_update_layout(root);
    lv_area_t area;
    lv_obj_get_coords(lv_obj_get_parent(label), &area);
    lw_host_pointer_t *pointer = lw_host_pointer();
    pointer->x = (area.x1 + area.x2) / 2;
    pointer->y = (area.y1 + area.y2) / 2;
    pointer->pressed = 1;
    lv_indev_read(input);
    pointer->pressed = 0;
    lv_indev_read(input);
    return true;
}

unsigned lw_clock_settings_host_test(const char *out)
{
    unsigned checks = 0;
    unsigned failures = 0;
#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "Clock editor check failed: %s\n", #condition); \
        ++failures; \
    } \
} while (0)
    const lw_platform_t *previous_platform = lw_platform_get();
    const lw_platform_t platform = {.storage_read = read_draft, .storage_write = write_draft};
    lw_platform_set(&platform);
    s_writes = 0;
    s_draft_length = 0;
    s_now = 100;
    s_reject_time = false;

    lv_obj_t *panel = lv_obj_create(lw_os_root());
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, LW_HOST_WIDTH, LW_HOST_HEIGHT);
    lw_ui_clock_attach(NULL);
    lw_clock_settings_open(panel);
    CHECK(!lw_clock_settings_available() && !lw_clock_settings_active());

    lw_day_init(&s_clock, NULL);
    CHECK(set_manual((lw_date_t){2028, 2, 29}, 23, 59));
    lw_ui_clock_attach(&s_clock);
    lw_ui_clock_attach_editor(set_manual, now_ms);
    lw_clock_settings_open(panel);
    CHECK(lw_clock_settings_available() && lw_clock_settings_active());
    CHECK(find_label(panel, "2028") != NULL && find_label(panel, "29") != NULL);
    lw_clock_settings_open(panel);
    CHECK(lv_obj_get_child_count(panel) == 1);
    if (out != NULL) {
        char path[600];
        int length = snprintf(path, sizeof(path), "%s/v425-manual-clock.bmp", out);
        lv_refr_now(NULL);
        CHECK(length > 0 && (size_t)length < sizeof(path) && lw_host_screenshot_bmp(path) == 0);
    }

    CHECK(tap_label(panel, "+"));
    CHECK(find_label(panel, "2029") != NULL && find_label(panel, "28") != NULL);
    s_reject_time = true;
    CHECK(tap_label(panel, "确认时间"));
    CHECK(lw_clock_settings_active() && find_label(panel, "设置未成功，请重试。") != NULL && s_writes == 0);
    s_reject_time = false;
    CHECK(tap_label(panel, "确认时间"));
    CHECK(!lw_clock_settings_active() && s_writes == 1);
    lw_ui_clock_t clock;
    CHECK(lw_ui_clock_read(&clock) && clock.manual && clock.year == 2029 && clock.day == 28);
    s_now += 61000;
    CHECK(lw_ui_clock_read(&clock) && clock.year == 2029 && clock.month == 3 &&
          clock.day == 1 && clock.hour == 0 && clock.minute == 0);

    lw_day_init(&s_clock, NULL);
    lw_day_use_demo(&s_clock);
    lw_clock_settings_open(panel);
    CHECK(lw_ui_clock_read(&clock) && clock.source == LW_DAY_SOURCE_DEMO);
    CHECK(find_label(panel, "2029") != NULL && find_label(panel, "28") != NULL);
    CHECK(tap_label(panel, "取消"));
    CHECK(!lw_clock_settings_active() && s_writes == 1);

    lw_clock_settings_open(panel);
    CHECK(lw_clock_settings_active());
    lv_obj_delete(panel);
    CHECK(!lw_clock_settings_active());
    lw_ui_clock_attach(NULL);
    lw_platform_set(previous_platform);
    printf("Clock editor: %u checks, %u failures.\n", checks, failures);
#undef CHECK
    return failures;
}
