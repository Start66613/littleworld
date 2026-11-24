/* Local date and time editor for an offline device. SPDX-License-Identifier: MIT */
#include "lw_clock_settings.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lw/lw_platform.h"
#include "lw_app_state.h"
#include "lw_os_design.h"
#include "lw_theme.h"
#include "lw_ui_clock.h"

#define DRAFT_KEY "lwclockdraft"
#define DRAFT_VERSION 1u
#define DRAFT_BYTES 7u
/* Whole calendar years representable by the legacy uint32_t save clock. */
#define MIN_YEAR 1970
#define MAX_YEAR 2105

enum { FIELD_YEAR, FIELD_MONTH, FIELD_DAY, FIELD_HOUR, FIELD_MINUTE, FIELD_COUNT };

typedef struct {
    lw_date_t date;
    int hour;
    int minute;
} clock_fields_t;

typedef struct {
    clock_fields_t fields;
    lv_obj_t *overlay;
    lv_obj_t *values[FIELD_COUNT];
    lv_obj_t *status;
} clock_editor_t;

static lv_obj_t *s_editor;

bool lw_clock_settings_available(void)
{
    return lw_ui_clock_can_set_manual();
}

bool lw_clock_settings_active(void)
{
    return s_editor != NULL;
}

static bool fields_valid(clock_fields_t fields)
{
    return fields.date.year >= MIN_YEAR && fields.date.year <= MAX_YEAR &&
           lw_date_valid(fields.date) && fields.hour >= 0 && fields.hour < 24 &&
           fields.minute >= 0 && fields.minute < 60;
}

static bool read_draft(clock_fields_t *out)
{
    const lw_platform_t *platform = lw_platform_get();
    uint8_t bytes[DRAFT_BYTES];
    size_t length = sizeof(bytes);
    if (platform == NULL || platform->storage_read == NULL ||
        !platform->storage_read(DRAFT_KEY, bytes, &length) ||
        length != sizeof(bytes) || bytes[0] != DRAFT_VERSION) {
        return false;
    }
    clock_fields_t draft = {{bytes[1] | (bytes[2] << 8), bytes[3], bytes[4]}, bytes[5], bytes[6]};
    if (!fields_valid(draft)) {
        return false;
    }
    *out = draft;
    return true;
}

static void write_draft(clock_fields_t fields)
{
    const lw_platform_t *platform = lw_platform_get();
    if (platform == NULL || platform->storage_write == NULL) {
        return;
    }
    const uint8_t bytes[DRAFT_BYTES] = {
        DRAFT_VERSION, (uint8_t)fields.date.year, (uint8_t)(fields.date.year >> 8),
        (uint8_t)fields.date.month, (uint8_t)fields.date.day,
        (uint8_t)fields.hour, (uint8_t)fields.minute,
    };
    (void)platform->storage_write(DRAFT_KEY, bytes, sizeof(bytes));
}

static clock_fields_t initial_fields(void)
{
    lw_ui_clock_t clock;
    if (lw_ui_clock_read(&clock) && clock.source != LW_DAY_SOURCE_DEMO) {
        clock_fields_t current = {
            {clock.year, (int)clock.month, (int)clock.day}, (int)clock.hour, (int)clock.minute
        };
        if (fields_valid(current)) {
            return current;
        }
    }
    clock_fields_t draft;
    if (read_draft(&draft)) {
        return draft;
    }
    uint32_t now = lw_now();
    lw_civil_from_days((int)(now / 86400u), &draft.date);
    draft.hour = (int)(now / 3600u % 24u);
    draft.minute = (int)(now / 60u % 60u);
    if (draft.date.year > MAX_YEAR) {
        draft.date = (lw_date_t){MAX_YEAR, 12, 31};
    }
    return draft;
}

static void update_values(clock_editor_t *editor)
{
    const clock_fields_t *fields = &editor->fields;
    const int values[FIELD_COUNT] = {
        fields->date.year, fields->date.month, fields->date.day, fields->hour, fields->minute
    };
    for (int i = 0; i < FIELD_COUNT; ++i) {
        char value[16];
        snprintf(value, sizeof(value), "%0*d", i == FIELD_YEAR ? 4 : 2, values[i]);
        if (strcmp(lv_label_get_text(editor->values[i]), value) != 0) {
            lv_label_set_text(editor->values[i], value);
        }
    }
}

static int wrapped(int value, int min, int max)
{
    if (value > max) return min;
    if (value < min) return max;
    return value;
}

static void adjust(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_target_obj(event);
    clock_editor_t *editor = lv_obj_get_user_data(lv_obj_get_parent(button));
    const intptr_t action = (intptr_t)lv_event_get_user_data(event);
    const int delta = action < 0 ? -1 : 1;
    clock_fields_t *fields = &editor->fields;
    switch (action * delta - 1) {
    case FIELD_YEAR:
        fields->date.year = wrapped(fields->date.year + delta, MIN_YEAR, MAX_YEAR);
        break;
    case FIELD_MONTH:
        fields->date.month = wrapped(fields->date.month + delta, 1, 12);
        break;
    case FIELD_DAY:
        fields->date.day = wrapped(fields->date.day + delta, 1,
                                   lw_days_in_month(fields->date.year, fields->date.month));
        break;
    case FIELD_HOUR:
        fields->hour = wrapped(fields->hour + delta, 0, 23);
        break;
    case FIELD_MINUTE:
        fields->minute = wrapped(fields->minute + delta, 0, 59);
        break;
    }
    int last_day = lw_days_in_month(fields->date.year, fields->date.month);
    if (fields->date.day > last_day) fields->date.day = last_day;
    update_values(editor);
}

static void destroyed(lv_event_t *event)
{
    clock_editor_t *editor = lv_event_get_user_data(event);
    if (s_editor == lv_event_get_target_obj(event)) s_editor = NULL;
    lv_free(editor);
}

static void cancel(lv_event_t *event)
{
    clock_editor_t *editor = lv_event_get_user_data(event);
    lv_obj_delete(editor->overlay);
}

static void apply(lv_event_t *event)
{
    clock_editor_t *editor = lv_event_get_user_data(event);
    const clock_fields_t fields = editor->fields;
    if (!lw_ui_clock_set_manual(fields.date, (unsigned)fields.hour, (unsigned)fields.minute)) {
        lv_label_set_text(editor->status, "设置未成功，请重试。");
        return;
    }
    write_draft(fields);
    lv_obj_delete(editor->overlay);
}

static lv_obj_t *centered_label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                               int x, int y, int width, uint32_t color)
{
    lv_obj_t *label = lw_os_label(parent, text, font, x, y, width, color);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    return label;
}

static lv_obj_t *editor_button(lv_obj_t *parent, const char *text, int x, int y, int width,
                               const lv_font_t *font, bool primary)
{
    const lw_palette_t *palette = lw_palette();
    lv_obj_t *button = lw_os_box(parent, x, y, width, 54,
                                 primary ? palette->accent_deep : palette->card_soft, 10, LV_OPA_COVER);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(button, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_t *label = centered_label(button, text, font, 0, 0, width,
                                     primary ? palette->on_accent : palette->text);
    lv_obj_center(label);
    return button;
}

void lw_clock_settings_open(lv_obj_t *parent)
{
    if (parent == NULL || s_editor != NULL || !lw_clock_settings_available()) {
        return;
    }
    clock_editor_t *editor = lv_malloc_zeroed(sizeof(*editor));
    if (editor == NULL) {
        return;
    }
    editor->fields = initial_fields();

    const lw_palette_t *palette = lw_palette();
    lv_obj_t *overlay = lw_os_box(parent, 0, 0, LW_SCREEN_W, LW_SCREEN_H, palette->bg_top, 0, LV_OPA_COVER);
    s_editor = editor->overlay = overlay;
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(overlay, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(overlay, destroyed, LV_EVENT_DELETE, editor);
    lv_obj_t *sheet = lw_os_box(overlay, 112, 58, 800, 484, palette->card, 20, LV_OPA_COVER);
    lv_obj_set_user_data(sheet, editor);
    lv_obj_set_style_border_width(sheet, 1, 0);
    lv_obj_set_style_border_color(sheet, lv_color_hex(palette->line), 0);

    lw_os_label(sheet, "设置本地时间", &lw_font_28, 42, 32, 690, palette->text);
    lw_os_label(sheet, "关机后请重新设置时间。", &lw_font_18,
                42, 82, 704, palette->dim);
    lw_os_box(sheet, 42, 126, 716, 1, palette->line, 0, LV_OPA_COVER);

    static const char *const names[FIELD_COUNT] = {"年", "月", "日", "时", "分"};
    static const int x[FIELD_COUNT] = {42, 190, 338, 494, 642};
    for (int i = 0; i < FIELD_COUNT; ++i) {
        centered_label(sheet, names[i], &lw_font_18, x[i], 150, 116, palette->dim);
        editor->values[i] = centered_label(sheet, "", &lw_font_44, x[i], 234, 116, palette->text);
        lv_obj_t *plus = editor_button(sheet, "+", x[i], 175, 116, &lw_font_28, false);
        lv_obj_t *minus = editor_button(sheet, "-", x[i], 292, 116, &lw_font_28, false);
        lv_obj_add_event_cb(plus, adjust, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)(i + 1));
        lv_obj_add_event_cb(plus, adjust, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)(i + 1));
        lv_obj_add_event_cb(minus, adjust, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)(-i - 1));
        lv_obj_add_event_cb(minus, adjust, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)(-i - 1));
    }
    update_values(editor);
    editor->status = lw_os_label(sheet, "", &lw_font_18, 42, 416, 348, palette->accent_deep);
    lv_obj_t *back = editor_button(sheet, "取消", 408, 401, 150, &lw_font_22, false);
    lv_obj_t *ok = editor_button(sheet, "确认时间", 578, 401, 180, &lw_font_22, true);
    lv_obj_add_event_cb(back, cancel, LV_EVENT_CLICKED, editor);
    lv_obj_add_event_cb(ok, apply, LV_EVENT_CLICKED, editor);
}
