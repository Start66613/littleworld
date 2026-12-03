/* Reminder presentation for Little World Anniversary Edition. SPDX-License-Identifier: MIT */
#include "lw_v5_reminders_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lw_content.h"
#include "lw_ui_clock.h"
#include "lw_v5.h"
#include "lw_v5_reminders.h"
#include "lw_v51_motion.h"

#define PAPER 0xF7F2E9
#define SHEET 0xFFFAF1
#define LINE 0xDDD3C5
#define INK 0x302923
#define SOFT_INK 0x6F5F53
#define ROSE 0x90584A
#define WHITE 0xFFF8EE

LV_FONT_DECLARE(lw_font_18);
LV_FONT_DECLARE(lw_font_22);
LV_FONT_DECLARE(lw_font_28);
LV_FONT_DECLARE(lw_font_44);

enum { YEAR, MONTH, DAY, HOUR, MINUTE, FIELD_COUNT };

typedef struct {
    uint32_t id;
    lw_date_t date;
    unsigned hour;
    unsigned minute;
    bool daily;
    bool undated;
    bool confirm_delete;
    char title[LW_V5_REMINDER_TITLE_BYTES];
    lv_obj_t *heading;
    lv_obj_t *title_label;
    lv_obj_t *keys_title;
    lv_obj_t *values[FIELD_COUNT];
    lv_obj_t *time_fields;
    lv_obj_t *repeat;
    lv_obj_t *schedule;
    lv_obj_t *save_label;
    lv_obj_t *untimed_note;
    lv_obj_t *repeat_label;
    lv_obj_t *status;
} reminder_editor_t;

static lw_v5_reminders_t s_reminders;
static reminder_editor_t s_fields;
static lv_obj_t *s_root;
static lv_obj_t *s_page;
static lv_obj_t *s_list;
static lv_obj_t *s_list_status[LW_V5_REMINDER_MAX];
static lv_obj_t *s_list_complete[LW_V5_REMINDER_MAX];
static lv_obj_t *s_clock_note;
static lv_obj_t *s_editor;
static lv_obj_t *s_keyboard;
static lv_obj_t *s_alert;
static lv_obj_t *s_alert_note;
static uint32_t s_alert_id;
static lv_timer_t *s_timer;
static void (*s_chime)(void);

static const char *const templates[] = {"喝水", "吃药", "休息", "起床", "出门", "取快递"};

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, w, h);
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(object, radius, 0);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    return object;
}

static lv_obj_t *label(lv_obj_t *parent, const char *value, int x, int y, int w,
                       const lv_font_t *font, uint32_t color)
{
    lv_obj_t *object = lv_label_create(parent);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_width(object, w);
    lv_obj_set_style_text_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(object, font, 0);
    lv_label_set_text(object, value);
    return object;
}

static lv_obj_t *button(lv_obj_t *parent, const char *value, int x, int y, int w, int h,
                        const lv_font_t *font, bool emphasis, lv_event_cb_t callback, void *data)
{
    lv_obj_t *object = box(parent, x, y, w, h, emphasis ? ROSE : SHEET, 9);
    lv_obj_add_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(object, lv_color_hex(emphasis ? 0x774638 : 0xE9DFD1), LV_STATE_PRESSED);
    lw_v51_motion_press(object);
    lv_obj_t *caption = label(object, value, 0, 0, w, font, emphasis ? WHITE : INK);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(caption);
    if (callback != NULL) lv_obj_add_event_cb(object, callback, LV_EVENT_CLICKED, data);
    return object;
}

static void dismiss(lv_event_t *event)
{
    lv_obj_t **object = lv_event_get_user_data(event);
    if (*object != NULL) lv_obj_delete(*object);
}

static void reset_pointer(lv_event_t *event)
{
    lv_obj_t **object = lv_event_get_user_data(event);
    if (*object == lv_event_get_target_obj(event)) *object = NULL;
}

static void track(lv_obj_t **pointer, lv_obj_t *object)
{
    *pointer = object;
    lv_obj_add_event_cb(object, reset_pointer, LV_EVENT_DELETE, pointer);
}

static void poll_clock(void)
{
    lw_ui_clock_t clock;
    if (!lw_ui_clock_read(&clock) || !clock.trusted ||
        (clock.source != LW_DAY_SOURCE_REAL && clock.source != LW_DAY_SOURCE_MANUAL)) {
        lw_v5_reminders_poll(&s_reminders, LW_V5_REMINDER_NONE, 0);
        return;
    }
    lw_date_t date = {clock.year, (int)clock.month, (int)clock.day};
    lw_v5_reminders_poll(&s_reminders, lw_v5_reminder_minute(date, clock.hour, clock.minute), clock.second);
}

static bool timed_items_pending(void)
{
    for (unsigned i = 0; i < s_reminders.count; ++i) {
        const lw_v5_reminder_t *item = &s_reminders.items[i];
        if (!item->spec.undated &&
            (item->spec.daily || item->handled_at == LW_V5_REMINDER_NONE ||
             item->snoozed_until != LW_V5_REMINDER_NONE)) return true;
    }
    return false;
}

static void format_time(char *text, size_t capacity, uint32_t at, bool daily)
{
    lw_date_t date;
    unsigned hour, minute;
    if (!lw_v5_reminder_split(at, &date, &hour, &minute)) {
        if (capacity > 0) text[0] = '\0';
        return;
    }
    if (daily) snprintf(text, capacity, "每天 %02u:%02u", hour, minute);
    else snprintf(text, capacity, "%d-%02d-%02d  %02u:%02u", date.year, date.month, date.day, hour, minute);
}

bool lw_v5_reminders_summary(char *buffer, size_t capacity)
{
    if (buffer == NULL || capacity == 0) return false;
    const char *prefix = "暂无提醒";
    const char *suffix = "";
    bool has_status = true;
    char time[24];
    uint32_t at;
    const lw_v5_reminder_t *next = lw_v5_reminders_next(&s_reminders, &at);
    if (!s_reminders.writable && s_root != NULL) prefix = "提醒存储不可用";
    else if (s_reminders.now == LW_V5_REMINDER_NONE && timed_items_pending()) prefix = "校时后启用提醒";
    else if (next != NULL) {
        const unsigned hour = at % 1440u / 60u;
        const unsigned minute = at % 60u;
        const unsigned day = at / 1440u;
        const unsigned today = s_reminders.now / 1440u;
        if (at <= s_reminders.now) snprintf(time, sizeof(time), "现在  ");
        else if (day == today) snprintf(time, sizeof(time), "%02u:%02u  ", hour, minute);
        else if (day == today + 1u) snprintf(time, sizeof(time), "明天 %02u:%02u  ", hour, minute);
        else {
            lw_date_t date;
            lw_civil_from_days((int)day, &date);
            snprintf(time, sizeof(time), "%02d-%02d %02u:%02u  ", date.month, date.day, hour, minute);
        }
        prefix = time;
        suffix = next->spec.title;
    } else has_status = false;
    int length = snprintf(buffer, capacity, "%s%s", prefix, suffix);
    if (length >= 0 && (size_t)length >= capacity) {
        size_t tail = capacity - 1u;
        while (tail && !lw_content_utf8_valid(buffer, tail)) --tail;
        buffer[tail] = '\0';
    }
    return has_status;
}

static void open_editor(lv_event_t *event);
static void show_editor(uint32_t id);
static void sync_alert(void);

static void format_short_time(char *text, size_t capacity, uint32_t at)
{
    lw_date_t date;
    unsigned hour, minute;
    if (!lw_v5_reminder_split(at, &date, &hour, &minute)) {
        if (capacity > 0) text[0] = 0;
        return;
    }
    const uint32_t day = at / 1440u;
    const uint32_t today = s_reminders.now / 1440u;
    if (day <= today) snprintf(text, capacity, "%02u:%02u", hour, minute);
    else if (day == today + 1u) snprintf(text, capacity, "明天 %02u:%02u", hour, minute);
    else snprintf(text, capacity, "%02d/%02d %02u:%02u", date.month, date.day, hour, minute);
}

unsigned lw_v5_reminders_room(lw_v5_reminder_room_row_t *rows, unsigned capacity)
{
    if (s_root == NULL || rows == NULL || capacity == 0) return 0;
    unsigned indices[LW_V5_REMINDER_MAX];
    uint32_t times[LW_V5_REMINDER_MAX];
    unsigned pending = 0;
    for (unsigned i = 0; i < s_reminders.count; ++i) {
        uint32_t due;
        if (!lw_v5_reminder_pending(&s_reminders, &s_reminders.items[i], &due)) continue;
        unsigned index = pending++;
        while (index > 0 && (times[index - 1] > due ||
               (due == LW_V5_REMINDER_NONE && times[index - 1] == due))) {
            times[index] = times[index - 1];
            indices[index] = indices[index - 1];
            --index;
        }
        times[index] = due;
        indices[index] = i;
    }
    const unsigned count = pending < capacity ? pending : capacity;
    for (unsigned i = 0; i < count; ++i) {
        const lw_v5_reminder_t *item = &s_reminders.items[indices[i]];
        rows[i] = (lw_v5_reminder_room_row_t){.id = item->id};
        memcpy(rows[i].title, item->spec.title, sizeof(rows[i].title));
        if (!item->spec.undated) format_short_time(rows[i].time, sizeof(rows[i].time), times[i]);
    }
    return count;
}

static void list_complete(lv_event_t *event)
{
    const uint32_t id = (uint32_t)(uintptr_t)lv_event_get_user_data(event);
    if (!lw_v5_reminders_room_complete(id) && s_clock_note != NULL) {
        lv_label_set_text(s_clock_note, "保存失败，请重试");
    }
}


static const char *row_status(const lw_v5_reminder_t *item)
{
    if (item->spec.undated) return item->handled_at == LW_V5_REMINDER_NONE ? "待完成" : "已完成";
    const uint32_t now = s_reminders.now;
    if (now != LW_V5_REMINDER_NONE && item->alert_at <= now) return "待确认";
    if (item->snoozed_until != LW_V5_REMINDER_NONE && (now == LW_V5_REMINDER_NONE ||
        item->snoozed_until >= now || now - item->snoozed_until <= LW_V5_REMINDER_GRACE_MINUTES)) return "已延后";
    if (!item->spec.daily && item->snoozed_until != LW_V5_REMINDER_NONE) return "已错过";
    if (!item->spec.daily && item->handled_at != LW_V5_REMINDER_NONE) return "已确认";
    if (!item->spec.daily && now != LW_V5_REMINDER_NONE && item->spec.starts_at < now &&
        now - item->spec.starts_at > LW_V5_REMINDER_GRACE_MINUTES) return "已错过";
    return "编辑";
}

static void fill_list(void)
{
    if (s_list == NULL) return;
    const int position = lv_obj_get_scroll_y(s_list);
    lv_obj_clean(s_list);
    for (unsigned i = 0; i < s_reminders.count; ++i) {
        const lw_v5_reminder_t *item = &s_reminders.items[i];
        const int y = (int)i * 82;
        lv_obj_t *row = box(s_list, 0, y, 860, 80, PAPER, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(row, lv_color_hex(SHEET), LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, open_editor, LV_EVENT_CLICKED, (void *)(uintptr_t)item->id);
        lv_obj_t *title = label(row, item->spec.title, 0, 11, 500, lw_v5_body_font(), INK);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        char time[32];
        if (item->spec.undated) snprintf(time, sizeof(time), "%s", "普通待办");
        else format_time(time, sizeof(time), item->spec.starts_at, item->spec.daily);
        label(row, time, 0, 45, 450, &lw_font_18, SOFT_INK);
        s_list_complete[i] = button(row, "完成", 601, 18, 96, 44, &lw_font_18, false,
                                    list_complete, (void *)(uintptr_t)item->id);
        uint32_t due;
        if (!lw_v5_reminder_pending(&s_reminders, item, &due)) {
            lv_obj_add_flag(s_list_complete[i], LV_OBJ_FLAG_HIDDEN);
        }
        s_list_status[i] = label(row, row_status(item), 721, 26, 118, &lw_font_18, ROSE);
        lv_obj_set_style_text_align(s_list_status[i], LV_TEXT_ALIGN_RIGHT, 0);
        box(row, 0, 79, 844, 1, LINE, 0);
    }
    if (s_reminders.count == 0) label(s_list, "还没有待办或提醒", 0, 22, 720, &lw_font_22, SOFT_INK);
    lv_obj_scroll_to_y(s_list, position, LV_ANIM_OFF);
}

static void refresh_list_status(void)
{
    if (s_list == NULL) return;
    for (unsigned i = 0; i < s_reminders.count; ++i) {
        const char *status = row_status(&s_reminders.items[i]);
        uint32_t due;
        if (lw_v5_reminder_pending(&s_reminders, &s_reminders.items[i], &due)) {
            lv_obj_remove_flag(s_list_complete[i], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_list_complete[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (strcmp(lv_label_get_text(s_list_status[i]), status) != 0) {
            lv_label_set_text(s_list_status[i], status);
        }
    }
    const char *note = !s_reminders.writable ? "提醒存储不可用" :
                        s_reminders.now == LW_V5_REMINDER_NONE && timed_items_pending() ? "校时后启用提醒" : "";
    if (strcmp(lv_label_get_text(s_clock_note), note) != 0) lv_label_set_text(s_clock_note, note);
}

bool lw_v5_reminders_room_complete(uint32_t id)
{
    if (s_root == NULL) return false;
    poll_clock();
    const bool saved = lw_v5_reminders_complete(&s_reminders, id);
    if (saved) refresh_list_status();
    sync_alert();
    return saved;
}

void lw_v5_reminders_open(void)
{
    if (s_root == NULL || s_page != NULL) return;
    track(&s_page, box(s_root, 0, 0, 1024, 600, PAPER, 0));
    lv_obj_add_flag(s_page, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *heading = label(s_page, "提醒事项", 82, 53, 440, &lw_font_28, INK);
    lw_v51_motion_enter(heading, LW_V51_MOTION_X, 16, 140);
    button(s_page, "返回", 826, 43, 116, 48, &lw_font_18, false, dismiss, &s_page);
    box(s_page, 82, 111, 860, 1, LINE, 0);
    lv_obj_t *list = box(s_page, 82, 120, 860, 362, PAPER, 0);
    track(&s_list, list);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_ACTIVE);
    fill_list();
    s_clock_note = label(s_page, "", 82, 523, 600, &lw_font_18, SOFT_INK);
    refresh_list_status();
    button(s_page, "新建提醒", 780, 507, 162, 56, &lw_font_22, true, open_editor, NULL);
}

void lw_v5_reminders_open_new(void)
{
    lw_v5_reminders_open();
    show_editor(0);
}

static void update_title(void)
{
    lv_label_set_text(s_fields.title_label, s_fields.title[0] != '\0' ? s_fields.title : "选择常用标题，或自定义");
    if (s_keyboard != NULL) lv_label_set_text(s_fields.keys_title, s_fields.title);
}

static void choose_title(lv_event_t *event)
{
    const char *title = lv_event_get_user_data(event);
    snprintf(s_fields.title, sizeof(s_fields.title), "%s", title);
    update_title();
    lv_label_set_text(s_fields.status, "");
}

static void key_input(lv_event_t *event)
{
    const char *character = lv_event_get_user_data(event);
    size_t length = strlen(s_fields.title);
    if (character == NULL) {
        if (length != 0) {
            do {
                --length;
            } while (length && ((uint8_t)s_fields.title[length] & 0xc0u) == 0x80u);
            s_fields.title[length] = '\0';
        }
    } else {
        size_t extra = strlen(character);
        if (length + extra < sizeof(s_fields.title)) memcpy(s_fields.title + length, character, extra + 1u);
    }
    update_title();
    lv_label_set_text(s_fields.status, "");
}

static void clear_title(lv_event_t *event)
{
    (void)event;
    s_fields.title[0] = '\0';
    update_title();
}

static void open_keyboard(lv_event_t *event)
{
    (void)event;
    if (s_keyboard != NULL) return;
    static const char *const keys[] = {
        "日", "常", "工", "作", "学", "习", "休", "息", "吃", "饭", "喝", "水",
        "起", "床", "睡", "觉", "服", "药", "运", "动", "散", "步", "打", "电",
        "话", "买", "菜", "交", "费", "预", "约", "会", "议", "课", "程", "出",
        "门", "回", "家", "带", "伞", "还", "书", "听", "取", "快", "递", "送",
        "生", "纪", "念", "看", "影", "倒", "垃", "圾", "浇", "花", "记", "得",
        "早", "中", "晚", "上", "下", "好", "加", "油", "别", "忘", "拿", "给",
    };
    track(&s_keyboard, box(s_editor, 0, 0, 1024, 600, PAPER, 0));
    lv_obj_add_flag(s_keyboard, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *heading = label(s_keyboard, "自定义标题", 72, 41, 430, &lw_font_28, INK);
    lw_v51_motion_enter(heading, LW_V51_MOTION_X, 13, 115);
    s_fields.keys_title = label(s_keyboard, s_fields.title, 72, 99, 860, lw_v5_body_font(), INK);
    lv_label_set_long_mode(s_fields.keys_title, LV_LABEL_LONG_DOT);
    box(s_keyboard, 72, 142, 880, 1, LINE, 0);
    for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        button(s_keyboard, keys[i], 72 + (int)(i % 12u) * 74, 159 + (int)(i / 12u) * 54,
               64, 47, &lw_font_22, false, key_input, (void *)keys[i]);
    }
    button(s_keyboard, "清空", 72, 514, 106, 49, &lw_font_18, false, clear_title, NULL);
    button(s_keyboard, "退格", 190, 514, 106, 49, &lw_font_18, false, key_input, NULL);
    button(s_keyboard, "完成", 828, 514, 124, 49, &lw_font_22, true, dismiss, &s_keyboard);
}

static void update_values(void)
{
    const int values[] = {s_fields.date.year, s_fields.date.month, s_fields.date.day,
                          (int)s_fields.hour, (int)s_fields.minute};
    for (int i = 0; i < FIELD_COUNT; ++i) {
        char value[16];
        snprintf(value, sizeof(value), "%0*d", i == YEAR ? 4 : 2, values[i]);
        lv_label_set_text(s_fields.values[i], value);
    }
    const char *heading = s_fields.undated ?
                          (s_fields.id ? "编辑待办" : "新建待办") :
                          (s_fields.id ? "编辑提醒" : "新建提醒");
    lv_label_set_text(s_fields.heading, heading);
    lv_label_set_text(s_fields.repeat_label, s_fields.daily ? "每天重复" : "单次提醒");
    lv_label_set_text(s_fields.schedule, s_fields.undated ? "设定提醒时间" : "设为普通待办");
    lv_obj_t *schedule = lv_obj_get_parent(s_fields.schedule);
    const int schedule_width = s_fields.undated ? 142 : 170;
    lv_obj_set_x(schedule, s_fields.undated ? 82 : 354);
    lv_obj_set_width(schedule, schedule_width);
    lv_obj_set_width(s_fields.schedule, schedule_width);
    lv_label_set_text(s_fields.save_label, s_fields.undated ? "保存待办" : "保存提醒");
    if (s_fields.undated) {
        lv_obj_add_flag(s_fields.time_fields, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_fields.repeat, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_fields.untimed_note, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_remove_flag(s_fields.time_fields, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(s_fields.repeat, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(s_fields.untimed_note, LV_OBJ_FLAG_HIDDEN);
    }
}

static int cycle(int value, int min, int max)
{
    if (value < min) return max;
    if (value > max) return min;
    return value;
}

static void adjust(lv_event_t *event)
{
    const intptr_t step = (intptr_t)lv_event_get_user_data(event);
    const int delta = step < 0 ? -1 : 1;
    switch (delta * step - 1) {
    case YEAR: s_fields.date.year = cycle(s_fields.date.year + delta, 1970, 2200); break;
    case MONTH: s_fields.date.month = cycle(s_fields.date.month + delta, 1, 12); break;
    case DAY: s_fields.date.day = cycle(s_fields.date.day + delta, 1,
                                  lw_days_in_month(s_fields.date.year, s_fields.date.month)); break;
    case HOUR: s_fields.hour = (unsigned)cycle((int)s_fields.hour + delta, 0, 23); break;
    case MINUTE: s_fields.minute = (unsigned)cycle((int)s_fields.minute + delta, 0, 59); break;
    }
    const int days = lw_days_in_month(s_fields.date.year, s_fields.date.month);
    if (s_fields.date.day > days) s_fields.date.day = days;
    update_values();
    lv_label_set_text(s_fields.status, "");
}

static void toggle_repeat(lv_event_t *event)
{
    (void)event;
    s_fields.daily = !s_fields.daily;
    update_values();
    lv_label_set_text(s_fields.status, "");
}

static void toggle_schedule(lv_event_t *event)
{
    (void)event;
    s_fields.undated = !s_fields.undated;
    update_values();
    lv_label_set_text(s_fields.status, !s_fields.undated && s_reminders.now == LW_V5_REMINDER_NONE ?
                      "校时后启用提醒" : "");
}

static void save_entry(lv_event_t *event)
{
    (void)event;
    if (s_fields.title[0] == '\0') {
        lv_label_set_text(s_fields.status, "请填写标题");
        return;
    }
    lw_v5_reminder_spec_t spec = {
        .starts_at = s_fields.undated ? 0 : lw_v5_reminder_minute(s_fields.date, s_fields.hour, s_fields.minute),
        .daily = !s_fields.undated && s_fields.daily,
        .undated = s_fields.undated,
    };
    snprintf(spec.title, sizeof(spec.title), "%s", s_fields.title);
    if (!s_fields.id && !spec.undated && !spec.daily && s_reminders.now != LW_V5_REMINDER_NONE && spec.starts_at < s_reminders.now) {
        lv_label_set_text(s_fields.status, "请选择未来的时间");
        return;
    }
    if (!lw_v5_reminders_save(&s_reminders, s_fields.id, &spec)) {
        lv_label_set_text(s_fields.status, s_reminders.count >= LW_V5_REMINDER_MAX && !s_fields.id ?
                          "提醒已满，请先删除一条" : "保存失败，请重试");
        return;
    }
    lv_obj_delete(s_editor);
    fill_list();
    sync_alert();
}

static void remove_entry(lv_event_t *event)
{
    (void)event;
    if (!s_fields.confirm_delete) {
        s_fields.confirm_delete = true;
        lv_label_set_text(s_fields.status, "再次点击删除以确认");
        return;
    }
    if (!lw_v5_reminders_remove(&s_reminders, s_fields.id)) {
        lv_label_set_text(s_fields.status, "删除失败，请重试");
        return;
    }
    lv_obj_delete(s_editor);
    fill_list();
    sync_alert();
}

static void open_editor(lv_event_t *event)
{
    show_editor((uint32_t)(uintptr_t)lv_event_get_user_data(event));
}

static void show_editor(uint32_t id)
{
    if (s_page == NULL || s_editor != NULL) return;
    memset(&s_fields, 0, sizeof(s_fields));
    s_fields.id = id;
    uint32_t starts = s_reminders.now + LW_V5_REMINDER_SNOOZE_MINUTES;
    if (s_reminders.now == LW_V5_REMINDER_NONE) starts = LW_V5_REMINDER_NONE;
    if (id != 0) {
        const lw_v5_reminder_t *item = NULL;
        for (unsigned i = 0; i < s_reminders.count; ++i) {
            if (s_reminders.items[i].id == id) item = &s_reminders.items[i];
        }
        if (item == NULL) return;
        if (!item->spec.undated) starts = item->spec.starts_at;
        s_fields.daily = item->spec.daily;
        s_fields.undated = item->spec.undated;
        snprintf(s_fields.title, sizeof(s_fields.title), "%s", item->spec.title);
    }
    if (!lw_v5_reminder_split(starts, &s_fields.date, &s_fields.hour, &s_fields.minute)) {
        s_fields.date = (lw_date_t){2026, 1, 1};
        s_fields.hour = 8;
    }
    track(&s_editor, box(s_page, 0, 0, 1024, 600, PAPER, 0));
    lv_obj_add_flag(s_editor, LV_OBJ_FLAG_CLICKABLE);
    s_fields.heading = label(s_editor, "", 82, 45, 520, &lw_font_28, INK);
    lw_v51_motion_enter(s_fields.heading, LW_V51_MOTION_X, 16, 135);
    button(s_editor, "取消", 826, 37, 116, 48, &lw_font_18, false, dismiss, &s_editor);
    box(s_editor, 82, 102, 860, 1, LINE, 0);
    s_fields.title_label = label(s_editor, "", 82, 121, 700, lw_v5_body_font(), INK);
    lv_label_set_long_mode(s_fields.title_label, LV_LABEL_LONG_DOT);
    update_title();
    for (unsigned i = 0; i < sizeof(templates) / sizeof(templates[0]); ++i) {
        button(s_editor, templates[i], 82 + (int)i * 119, 170, 105, 48, &lw_font_18, false,
               choose_title, (void *)templates[i]);
    }
    button(s_editor, "自定义", 796, 170, 146, 48, &lw_font_18, false, open_keyboard, NULL);
    box(s_editor, 82, 244, 860, 1, LINE, 0);
    s_fields.time_fields = box(s_editor, 0, 252, 1024, 214, PAPER, 0);
    s_fields.untimed_note = label(s_editor, "普通待办 · 完成后勾选", 82, 309, 860, &lw_font_22, SOFT_INK);
    static const char *const names[] = {"年", "月", "日", "时", "分"};
    static const int positions[] = {82, 251, 420, 609, 796};
    for (int i = 0; i < FIELD_COUNT; ++i) {
        const int x = positions[i];
        lv_obj_t *name = label(s_fields.time_fields, names[i], x, 16, 146, &lw_font_18, SOFT_INK);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        const intptr_t step = i + 1;
        lv_obj_t *plus = button(s_fields.time_fields, "+", x, 46, 146, 46, &lw_font_22, false, NULL, NULL);
        lv_obj_add_event_cb(plus, adjust, LV_EVENT_SHORT_CLICKED, (void *)step);
        lv_obj_add_event_cb(plus, adjust, LV_EVENT_LONG_PRESSED_REPEAT, (void *)step);
        s_fields.values[i] = label(s_fields.time_fields, "", x, 97, 146, &lw_font_44, INK);
        lv_obj_set_style_text_align(s_fields.values[i], LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *minus = button(s_fields.time_fields, "-", x, 153, 146, 46, &lw_font_22, false, NULL, NULL);
        lv_obj_add_event_cb(minus, adjust, LV_EVENT_SHORT_CLICKED, (void *)-step);
        lv_obj_add_event_cb(minus, adjust, LV_EVENT_LONG_PRESSED_REPEAT, (void *)-step);
    }
    s_fields.repeat = button(s_editor, "", 82, 493, 142, 54, &lw_font_18, false, toggle_repeat, NULL);
    s_fields.repeat_label = lv_obj_get_child(s_fields.repeat, 0);
    lv_obj_t *schedule = button(s_editor, "", 354, 493, 170, 54, &lw_font_18, false, toggle_schedule, NULL);
    s_fields.schedule = lv_obj_get_child(schedule, 0);
    if (id) button(s_editor, "删除", 236, 493, 105, 54, &lw_font_18, false, remove_entry, NULL);
    s_fields.status = label(s_editor, !s_fields.undated && s_reminders.now == LW_V5_REMINDER_NONE ?
                            "校时后启用提醒" : "", 82, 557, 700, &lw_font_18, ROSE);
    lv_obj_t *save = button(s_editor, "", 792, 493, 150, 54, &lw_font_22, true, save_entry, NULL);
    s_fields.save_label = lv_obj_get_child(save, 0);
    update_values();
}

static void resolve_alert(lv_event_t *event)
{
    const bool snooze = lv_event_get_user_data(event) != NULL;
    poll_clock();
    if (!lw_v5_reminders_resolve(&s_reminders, s_alert_id, snooze)) {
        if (s_reminders.now == LW_V5_REMINDER_NONE) sync_alert();
        else lv_label_set_text(s_alert_note, "保存失败，请重试");
        return;
    }
    lv_obj_delete(s_alert);
    refresh_list_status();
    sync_alert();
}

static void sync_alert(void)
{
    const lw_v5_reminder_t *active = lw_v5_reminders_active(&s_reminders);
    if (active == NULL) {
        if (s_alert != NULL) lv_obj_delete(s_alert);
        return;
    }
    if (s_alert != NULL && active->id == s_alert_id) return;
    if (s_alert != NULL) lv_obj_delete(s_alert);
    s_alert_id = active->id;
    track(&s_alert, box(lv_layer_top(), 0, 0, 1024, 600, INK, 0));
    lv_obj_add_flag(s_alert, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(s_alert, LV_OPA_60, 0);
    lv_obj_t *sheet = box(s_alert, 212, 142, 600, 316, SHEET, 16);
    lw_v51_motion_enter(sheet, LW_V51_MOTION_Y, 12, 130);
    label(sheet, "提醒", 43, 35, 514, &lw_font_22, ROSE);
    lv_obj_t *title = label(sheet, active->spec.title, 43, 82, 514, lw_v5_body_font(), INK);
    lv_obj_set_height(title, 70);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    char time[24];
    format_time(time, sizeof(time), active->alert_at, false);
    s_alert_note = label(sheet, time, 43, 162, 514, &lw_font_18, SOFT_INK);
    box(sheet, 43, 204, 514, 1, LINE, 0);
    lv_obj_t *later = button(sheet, "延后 5 分钟", 260, 230, 146, 50, &lw_font_18, false, resolve_alert, &s_alert_id);
    lv_obj_set_style_bg_color(later, lv_color_hex(PAPER), 0);
    button(sheet, "确认完成", 418, 230, 139, 50, &lw_font_22, true, resolve_alert, NULL);
    if (s_chime != NULL) s_chime();
}

static void poll(lv_timer_t *timer)
{
    (void)timer;
    const uint32_t before = s_reminders.now;
    poll_clock();
    sync_alert();
    if (s_reminders.now != before) refresh_list_status();
}

void lw_v5_reminders_set_chime(void (*callback)(void))
{
    s_chime = callback;
}

static void root_deleted(lv_event_t *event)
{
    if (s_root != lv_event_get_target_obj(event)) return;
    s_root = NULL;
    if (s_timer != NULL) lv_timer_delete(s_timer);
    s_timer = NULL;
    if (s_alert != NULL) lv_obj_delete(s_alert);
}

void lw_v5_reminders_start(lv_obj_t *root)
{
    if (root == NULL || s_root != NULL) return;
    s_root = root;
    lv_obj_add_event_cb(root, root_deleted, LV_EVENT_DELETE, NULL);
    lw_v5_reminders_load(&s_reminders);
    const lw_content_t *content = lw_content_get();
    if (!s_reminders.stored && content->reminder_count > 0 && content->reminder_count <= LW_V5_REMINDER_MAX) {
        lw_v5_reminder_spec_t *defaults = calloc(content->reminder_count, sizeof(*defaults));
        if (defaults != NULL) {
            for (unsigned i = 0; i < content->reminder_count; ++i) {
                const lw_content_reminder_t *item = &content->reminders[i];
                defaults[i].starts_at = item->undated ? 0 : lw_v5_reminder_minute(item->date, item->hour, item->minute);
                defaults[i].daily = item->daily;
                defaults[i].undated = item->undated;
                snprintf(defaults[i].title, sizeof(defaults[i].title), "%s", item->title);
            }
            (void)lw_v5_reminders_seed(&s_reminders, defaults, content->reminder_count);
            free(defaults);
        }
    }
    s_timer = lv_timer_create(poll, 1000, NULL);
    poll(NULL);
}

void lw_v5_reminders_stop(void)
{
    if (s_root == NULL) return;
    lv_obj_remove_event_cb(s_root, root_deleted);
    s_root = NULL;
    if (s_timer != NULL) lv_timer_delete(s_timer);
    s_timer = NULL;
    if (s_alert != NULL) lv_obj_delete(s_alert);
    if (s_page != NULL) lv_obj_delete(s_page);
}
