/* Native room controls on the same system facade as the historical OS. SPDX-License-Identifier: MIT */
#include "lw_v51_controls.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lw_ui_clock.h"

LV_FONT_DECLARE(lw_font_18);
LV_FONT_DECLARE(lw_font_22);
LV_FONT_DECLARE(lw_font_28);

enum { PAPER = 0xfff8ef, SOFT = 0xece0d3, INK = 0x382b25, MUTED = 0x68594f, AMBER = 0x9a5842 };
typedef enum { VIEW_CONTROLS, VIEW_WIFI, VIEW_PASSWORD } view_t;
typedef enum {
    CLOSE, OPEN_WIFI, BACK_WIFI, BACK_CONTROLS, WIFI_SWITCH, SCAN,
    DISCONNECT, CONNECT, MUTE, NIGHT, TIME, BLANK, MUSIC, SYNC, AP_FIRST = 32
} command_t;

static struct {
    lv_obj_t *overlay, *panel, *note, *summary, *password, *slider_label[2];
    lw_system_t *system;
    const lw_v51_control_hooks_t *hooks;
    view_t view;
    uint32_t revision;
    char selected[sizeof(((lw_network_t *)0)->ssid)];
} c;

static void render(view_t view);
static void command(lv_event_t *event);

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_radius(obj, radius, 0);
    return obj;
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                       int x, int y, int w, uint32_t color)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_width(obj, w);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    lv_label_set_text(obj, text);
    return obj;
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, int x, int y, int w, int h,
                        command_t id, bool selected)
{
    lv_obj_t *obj = box(parent, x, y, w, h, selected ? AMBER : SOFT, 12);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(obj, LV_OPA_80, LV_STATE_PRESSED);
    lv_obj_t *caption = label(obj, text, &lw_font_18, 0, 0, w - 10, selected ? PAPER : INK);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(caption);
    lv_obj_add_event_cb(obj, command, LV_EVENT_CLICKED, (void *)(intptr_t)id);
    return obj;
}

static void wifi_status(char *text, size_t capacity)
{
    const lw_system_t *s = c.system;
    const char *plain = "";
    switch (s->wifi) {
    case LW_WIFI_UNSUPPORTED: plain = s->backend.wifi_wake ? "点按扫描以启动无线" : "离线构建"; break;
    case LW_WIFI_OFF: plain = "无线已关闭"; break;
    case LW_WIFI_IDLE: plain = "等待连接"; break;
    case LW_WIFI_SCANNING: plain = "正在扫描附近网络"; break;
    case LW_WIFI_CONNECTING: plain = "正在连接"; break;
    case LW_WIFI_FAILED: plain = "连接失败，请检查密码"; break;
    case LW_WIFI_CONNECTED:
        snprintf(text, capacity, "已连接 · %s%s%s", s->ssid, s->ip[0] ? "  " : "", s->ip);
        return;
    }
    snprintf(text, capacity, "%s", plain);
}

static void note(const char *text)
{
    if (c.note) lv_label_set_text(c.note, text);
}

static void slider_change(lv_event_t *event)
{
    const unsigned volume = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    if (lv_event_get_code(event) == LV_EVENT_RELEASED) {
        if (!lw_system_save(c.system)) note("设置未能保存");
        return;
    }
    int32_t value = lv_slider_get_value(lv_event_get_target_obj(event));
    const bool applied = volume ? lw_system_volume(c.system, value) : lw_system_brightness(c.system, value);
    if (applied) {
        char percent[12];
        snprintf(percent, sizeof(percent), "%ld%%", (long)value);
        lv_label_set_text(c.slider_label[volume], percent);
    } else {
        note("此项当前不可用");
    }
}

static void slider(int y, unsigned volume)
{
    label(c.panel, volume ? "音量" : "亮度", &lw_font_22, 38, y, 130, INK);
    unsigned value = volume ? c.system->prefs.volume : c.system->prefs.brightness;
    char percent[12];
    snprintf(percent, sizeof(percent), "%u%%", value);
    c.slider_label[volume] = label(c.panel, percent, &lw_font_18, 466, y + 4, 62, MUTED);
    lv_obj_t *obj = lv_slider_create(c.panel);
    lv_obj_set_pos(obj, 153, y + 11);
    lv_obj_set_size(obj, 289, 10);
    lv_obj_set_ext_click_area(obj, 16);
    lv_slider_set_range(obj, volume ? 0 : 10, 100);
    lv_slider_set_value(obj, (int32_t)value, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(obj, lv_color_hex(SOFT), LV_PART_MAIN);
    lv_obj_set_style_bg_color(obj, lv_color_hex(AMBER), LV_PART_KNOB);
    lv_obj_set_style_bg_color(obj, lv_color_hex(AMBER), LV_PART_INDICATOR);
    if (volume ? c.system->backend.volume == NULL : c.system->backend.brightness == NULL) {
        lv_obj_add_state(obj, LV_STATE_DISABLED);
    }
    lv_obj_add_event_cb(obj, slider_change, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)volume);
    lv_obj_add_event_cb(obj, slider_change, LV_EVENT_RELEASED, (void *)(uintptr_t)volume);
}

static void draw_controls(void)
{
    label(c.panel, "控制中心", &lw_font_28, 34, 25, 356, INK);
    button(c.panel, "关闭", 438, 18, 92, 48, CLOSE, false);
    button(c.panel, "Wi-Fi", 34, 87, 130, 57, OPEN_WIFI, true);
    char status[80];
    wifi_status(status, sizeof(status));
    c.summary = label(c.panel, status, &lw_font_18, 187, 104, 325, MUTED);
    slider(184, 0);
    slider(250, 1);
    button(c.panel, c.system->prefs.muted ? "取消静音" : "静音", 34, 322, 150, 55, MUTE, false);
    button(c.panel, "切换夜间", 204, 322, 150, 55, NIGHT, false);
    button(c.panel, "关闭屏幕", 374, 322, 154, 55, BLANK, false);
    button(c.panel, "设置时间", 34, 393, 150, 55, TIME, false);
    if (c.hooks->music_available && c.hooks->music_available()) {
        button(c.panel, c.hooks->music_playing() ? "暂停音乐" : "播放音乐", 204, 393, 150, 55, MUSIC, false);
    }
    if (c.system->backend.simulated) {
        label(c.panel, "模拟设备", &lw_font_18, 396, 411, 130, MUTED);
    }
    c.note = label(c.panel, "", &lw_font_18, 36, 461, 486, AMBER);
}

static void draw_wifi(void)
{
    button(c.panel, "返回", 26, 18, 88, 48, BACK_CONTROLS, false);
    label(c.panel, "Wi-Fi", &lw_font_28, 136, 27, 254, INK);
    button(c.panel, "关闭", 438, 18, 92, 48, CLOSE, false);
    char status[80];
    wifi_status(status, sizeof(status));
    c.summary = label(c.panel, status, &lw_font_18, 32, 86, 499, MUTED);
    label(c.panel, c.system->backend.simulated ? "模拟网络" : "附近的网络", &lw_font_18, 32, 122, 294, MUTED);
    button(c.panel, c.system->wifi_enabled ? "关闭无线" : "开启无线", 398, 113, 129, 46, WIFI_SWITCH, false);
    lv_obj_t *rows = box(c.panel, 28, 172, 506, 222, PAPER, 4);
    lv_obj_add_flag(rows, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(rows, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(rows, LV_SCROLLBAR_MODE_AUTO);
    if (c.system->wifi_enabled) {
        for (unsigned i = 0; i < c.system->network_count; ++i) {
            const lw_network_t *ap = &c.system->networks[i];
            lv_obj_t *row = button(rows, ap->ssid, 4, (int)i * 55, 306, 48, (command_t)(AP_FIRST + i), false);
            lv_obj_t *name = lv_obj_get_child(row, 0);
            lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, 0);
            lv_obj_align(name, LV_ALIGN_LEFT_MID, 12, 0);
            lv_obj_set_width(name, 286);
            char detail[48];
            snprintf(detail, sizeof(detail), "%s  %d dBm", ap->secured ? "加密" : "开放", (int)ap->rssi);
            label(rows, detail, &lw_font_18, 352, (int)i * 55 + 12, 146, MUTED);
        }
    }
    button(c.panel, "重新扫描", 34, 411, 150, 51, SCAN, true);
    if (c.system->wifi == LW_WIFI_CONNECTED) {
        button(c.panel, "断开", 204, 411, 150, 51, DISCONNECT, false);
        if (c.hooks->sync_time != NULL) button(c.panel, "网络校时", 374, 411, 154, 51, SYNC, false);
    }
    c.note = label(c.panel, "", &lw_font_18, 36, 468, 488, AMBER);
}

static unsigned selected_network(void)
{
    for (unsigned i = 0; i < c.system->network_count; ++i) {
        if (!strcmp(c.selected, c.system->networks[i].ssid)) return i;
    }
    return c.system->network_count;
}

static void keyboard(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_READY) {
        unsigned index = selected_network();
        if (index < c.system->network_count &&
            lw_system_wifi_connect(c.system, index, lv_textarea_get_text(c.password))) {
            lv_textarea_set_text(c.password, "");
            render(VIEW_WIFI);
        } else {
            note("密码至少 8 位，或重新选择网络");
        }
    } else if (code == LV_EVENT_CANCEL) {
        lv_textarea_set_text(c.password, "");
        render(VIEW_WIFI);
    }
}

static void draw_password(void)
{
    button(c.panel, "返回", 26, 18, 88, 48, BACK_WIFI, false);
    label(c.panel, c.selected, &lw_font_28, 136, 27, 286, INK);
    button(c.panel, "关闭", 438, 18, 92, 48, CLOSE, false);
    c.password = lv_textarea_create(c.panel);
    lv_obj_set_pos(c.password, 29, 86);
    lv_obj_set_size(c.password, 502, 55);
    lv_textarea_set_one_line(c.password, true);
    lv_textarea_set_password_mode(c.password, true);
    lv_textarea_set_max_length(c.password, 63);
    lv_textarea_set_placeholder_text(c.password, "输入密码");
    lv_obj_set_style_text_font(c.password, &lw_font_22, 0);
    lv_obj_set_style_bg_color(c.password, lv_color_hex(PAPER), 0);
    button(c.panel, "连接", 399, 154, 130, 48, CONNECT, true);
    c.note = label(c.panel, "网络密码仅用于当前连接", &lw_font_18, 30, 168, 351, MUTED);
    lv_obj_t *keypad = lv_keyboard_create(c.panel);
    lv_obj_set_align(keypad, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(keypad, 25, 231);
    lv_obj_set_size(keypad, 512, 246);
    lv_keyboard_set_textarea(keypad, c.password);
    lv_obj_set_style_text_font(keypad, &lv_font_montserrat_20, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keypad, lv_color_hex(SOFT), 0);
    lv_obj_add_event_cb(keypad, keyboard, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(keypad, keyboard, LV_EVENT_CANCEL, NULL);
}

static void render(view_t view)
{
    if (c.password) lv_textarea_set_text(c.password, "");
    lv_obj_clean(c.panel);
    c.note = c.summary = c.password = NULL;
    c.view = view;
    c.revision = c.system->revision;
    if (view == VIEW_CONTROLS) draw_controls();
    if (view == VIEW_WIFI) draw_wifi();
    if (view == VIEW_PASSWORD) draw_password();
}

static void command(lv_event_t *event)
{
    const command_t id = (command_t)(intptr_t)lv_event_get_user_data(event);
    if (id >= AP_FIRST) {
        const unsigned index = (unsigned)(id - AP_FIRST);
        if (index >= c.system->network_count) return;
        const lw_network_t *ap = &c.system->networks[index];
        if (ap->secured) {
            snprintf(c.selected, sizeof(c.selected), "%s", ap->ssid);
            render(VIEW_PASSWORD);
        } else if (!lw_system_wifi_connect(c.system, index, "")) {
            note("连接暂不可用");
        } else {
            render(VIEW_WIFI);
        }
        return;
    }
    switch (id) {
    case CLOSE: lw_v51_controls_close(); break;
    case OPEN_WIFI:
        render(VIEW_WIFI);
        if (c.system->backend.simulated && c.system->wifi == LW_WIFI_IDLE && !c.system->network_count) {
            (void)lw_system_wifi_scan(c.system);
            render(VIEW_WIFI);
        }
        break;
    case BACK_WIFI: render(VIEW_WIFI); break;
    case BACK_CONTROLS: render(VIEW_CONTROLS); break;
    case WIFI_SWITCH:
        lw_system_wifi_enable(c.system, !c.system->wifi_enabled);
        if (c.system->wifi_enabled) (void)lw_system_wifi_scan(c.system);
        render(VIEW_WIFI);
        break;
    case SCAN: {
        const bool ok = lw_system_wifi_scan(c.system);
        render(VIEW_WIFI);
        if (!ok) note("无线当前不可用");
        break;
    }
    case DISCONNECT:
        lw_system_wifi_disconnect(c.system, false);
        render(VIEW_WIFI);
        break;
    case CONNECT: {
        unsigned index = selected_network();
        if (index < c.system->network_count &&
            lw_system_wifi_connect(c.system, index, lv_textarea_get_text(c.password))) {
            render(VIEW_WIFI);
        } else {
            note("密码至少 8 位，或重新选择网络");
        }
        break;
    }
    case MUTE: {
        const bool ok = lw_system_mute(c.system, !c.system->prefs.muted);
        if (ok) (void)lw_system_save(c.system);
        render(VIEW_CONTROLS);
        if (!ok) note("声音当前不可用");
        break;
    }
    case MUSIC:
        c.hooks->action(LW_V51_CONTROL_MUSIC);
        render(VIEW_CONTROLS);
        break;
    case SYNC:
        note(c.hooks->sync_time != NULL && c.hooks->sync_time() ? "正在校时" : "校时暂不可用");
        break;
    case NIGHT:
    case TIME:
    case BLANK: {
        void (*action)(lw_v51_control_action_t) = c.hooks->action;
        lw_v51_controls_close();
        action(id == NIGHT ? LW_V51_CONTROL_NIGHT : id == TIME ? LW_V51_CONTROL_TIME : LW_V51_CONTROL_BLANK);
        break;
    }
    default: break;
    }
}

static void dismiss_outside(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) == c.overlay) lw_v51_controls_close();
}

static void swipe_close(lv_event_t *event)
{
    (void)event;
    lv_indev_t *input = lv_indev_active();
    if (input && lv_indev_get_gesture_dir(input) == LV_DIR_TOP && c.view == VIEW_CONTROLS) {
        lv_indev_wait_release(input);
        lw_v51_controls_close();
    }
}

void lw_v51_controls_open(lv_obj_t *parent, lw_system_t *system, const lw_v51_control_hooks_t *hooks)
{
    if (!parent || c.overlay || !system || !hooks || !hooks->action) return;
    c.system = system;
    c.hooks = hooks;
    c.overlay = box(parent, 0, 0, 1024, 600, INK, 0);
    lv_obj_set_style_bg_opa(c.overlay, LV_OPA_30, 0);
    lv_obj_add_flag(c.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c.overlay, dismiss_outside, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(c.overlay, swipe_close, LV_EVENT_GESTURE, NULL);
    c.panel = box(c.overlay, 431, 46, 561, 508, PAPER, 24);
    lv_obj_set_style_bg_opa(c.panel, LV_OPA_90, 0);
    lv_obj_add_flag(c.panel, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    render(VIEW_CONTROLS);
}

void lw_v51_controls_refresh(void)
{
    if (!c.overlay || c.revision == c.system->revision) return;
    c.revision = c.system->revision;
    if (c.view == VIEW_WIFI) {
        render(VIEW_WIFI);
    } else if (c.view == VIEW_CONTROLS && c.summary) {
        char text[80];
        wifi_status(text, sizeof(text));
        if (strcmp(lv_label_get_text(c.summary), text)) lv_label_set_text(c.summary, text);
    }
}

void lw_v51_controls_close(void)
{
    if (c.password) lv_textarea_set_text(c.password, "");
    if (c.overlay) lv_obj_delete(c.overlay);
    memset(&c, 0, sizeof(c));
}

bool lw_v51_controls_active(void) { return c.overlay != NULL; }
bool lw_v51_controls_wifi_active(void) { return c.overlay && c.view == VIEW_WIFI; }
