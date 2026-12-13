/* Native room controls on the same system facade as the historical OS. SPDX-License-Identifier: MIT */
#include "lw_v51_controls.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lw_content.h"
#include "lw_sfx.h"
#include "lw_v51_motion.h"
#include "lw_v5_menu.h"

LV_FONT_DECLARE(lw_font_18);
LV_FONT_DECLARE(lw_font_22);
LV_FONT_DECLARE(lw_font_28);
LV_FONT_DECLARE(lw_font_device_18);

enum { PAPER = MENU_SHEET, SOFT = MENU_KEY, INK = MENU_INK, MUTED = MENU_MUTED, AMBER = MENU_GOLD };
typedef enum { VIEW_CONTROLS, VIEW_WIFI, VIEW_PASSWORD } view_t;
typedef enum {
    CLOSE, OPEN_WIFI, BACK_WIFI, BACK_CONTROLS, WIFI_SWITCH, SCAN,
    DISCONNECT, CONNECT, SHOW_PASSWORD, MUTE, NIGHT, TIME, BLANK, MUSIC, SYNC, FORGET, AP_FIRST = 32
} command_t;

static struct {
    lv_obj_t *overlay, *panel, *heading, *note, *summary, *password, *slider_label[2];
    lv_obj_t *wifi_toggle, *scan_button, *disconnect_button, *forget_button, *sync_button, *password_toggle;
    lv_obj_t *list_title, *rows;
    lw_network_t drawn_networks[8];
    unsigned drawn_count;
    char drawn_network[33];
    lw_system_t *system;
    const lw_v51_control_hooks_t *hooks;
    view_t view;
    uint32_t revision;
    lw_wifi_status_t drawn_wifi;
    lw_persist_result_t drawn_nvs, drawn_forget;
    bool drawn_enabled;
    char selected[sizeof(((lw_network_t *)0)->ssid)];
} c;

static void render(view_t view);
static void command(lv_event_t *event);
static void dismiss(void);
static lv_obj_t *s_retiring, *s_retiring_heading;
static const lv_point_t control_origin = {.x = 22, .y = -27};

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
    lv_obj_set_height(obj, lv_font_get_line_height(font) + 4);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    lv_label_set_text(obj, text);
    return obj;
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, int x, int y, int w, int h,
                        command_t id, bool selected)
{
    lv_obj_t *obj = box(parent, x, y, w, h, selected ? AMBER : SOFT, 15);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(obj, lv_color_hex(selected ? MENU_SUNSET : MENU_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(obj, lv_color_hex(selected ? MENU_MUTED : MENU_ROW), LV_STATE_DISABLED);
    lv_obj_t *caption = label(obj, text, &lw_font_18, 0, 0, w - 10, selected ? PAPER : INK);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    /* The existing command ID still owns the entire hit area, including the glyph. */
    lw_menu_art_t glyph = MENU_COUNT;
    switch (id) {
    case OPEN_WIFI: glyph = MENU_WIFI; break;
    case MUTE: glyph = c.system->prefs.muted ? MENU_SPEAKER : MENU_MUTE; break;
    case NIGHT: glyph = MENU_MOON; break;
    case BLANK: glyph = MENU_SLEEP; break;
    case TIME: glyph = MENU_CLOCK; break;
    case MUSIC: glyph = MENU_MUSIC; break;
    default: break;
    }
    if (glyph != MENU_COUNT) {
        lw_menu_icon(obj, glyph, 12, (h - 32) / 2);
        lv_obj_set_width(caption, w - 50);
        lv_obj_align(caption, LV_ALIGN_CENTER, 17, 0);
    } else lv_obj_center(caption);
    lv_obj_add_event_cb(obj, command, LV_EVENT_CLICKED, (void *)(intptr_t)id);
    lw_v51_motion_press(obj);
    return obj;
}

static void set_text(lv_obj_t *caption, const char *value)
{
    if (strcmp(lv_label_get_text(caption), value) != 0) lv_label_set_text(caption, value);
}

static void set_button(lv_obj_t *button_object, const char *value, bool enabled, bool visible)
{
    lv_obj_t *text = lv_obj_get_child(button_object, 0);
    set_text(text, value);
    if (button_object != c.scan_button)
        lv_obj_set_style_text_color(text, lv_color_hex(enabled ? MENU_INK : 0x9daeb8), 0);
    if (enabled) lv_obj_remove_state(button_object, LV_STATE_DISABLED);
    else lv_obj_add_state(button_object, LV_STATE_DISABLED);
    if (visible) lv_obj_remove_flag(button_object, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(button_object, LV_OBJ_FLAG_HIDDEN);
}

static void display_ssid(char text[33], const char *ssid)
{
    const bool utf8 = lw_content_utf8_valid(ssid, strlen(ssid));
    unsigned i = 0;
    for (; i < 32 && ssid[i]; ++i) {
        const uint8_t byte = (uint8_t)ssid[i];
        text[i] = byte < 32 || byte == 127 || (!utf8 && byte >= 128) ? '?' : (char)byte;
    }
    text[i] = 0;
}

static const char *issue_text(lw_wifi_issue_t issue)
{
    switch (issue) {
    case LW_WIFI_ISSUE_START: return "无线启动失败，可重新开启";
    case LW_WIFI_ISSUE_SCAN: return "扫描失败，可重新扫描";
    case LW_WIFI_ISSUE_AUTH: return "密码有误，请重试";
    case LW_WIFI_ISSUE_NO_AP: return "找不到该网络，请重新扫描";
    case LW_WIFI_ISSUE_TIMEOUT: return "连接超时，请靠近路由器";
    case LW_WIFI_ISSUE_LOST: return "连接中断";
    case LW_WIFI_ISSUE_CONNECTION: return "无法连接，请重新选择网络";
    default: return "";
    }
}

static void wifi_status(char *text, size_t capacity)
{
    const lw_system_t *s = c.system;
    const char *plain = "";
    char name[33];
    display_ssid(name, s->ssid);
    switch (s->wifi) {
    case LW_WIFI_UNSUPPORTED: plain = "离线构建"; break;
    case LW_WIFI_STARTING: plain = "正在启动无线"; break;
    case LW_WIFI_OFF: plain = "无线已关闭"; break;
    case LW_WIFI_IDLE: plain = "等待连接"; break;
    case LW_WIFI_SCANNING: plain = "正在扫描附近网络"; break;
    case LW_WIFI_CONNECTING:
        snprintf(text, capacity, "正在连接 · %s", name);
        return;
    case LW_WIFI_FAILED:
        plain = s->wifi_issue ? issue_text(s->wifi_issue) : "连接失败";
        break;
    case LW_WIFI_CONNECTED:
        snprintf(text, capacity, "%s · %s", name, s->ip[0] ? s->ip : "正在获取地址");
        return;
    }
    snprintf(text, capacity, "%s", plain);
}

static void note(const char *text)
{
    if (c.note) set_text(c.note, text);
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
        if (volume) lw_sfx_set_enabled(!c.system->prefs.muted && c.system->prefs.volume != 0);
        char percent[12];
        snprintf(percent, sizeof(percent), "%ld%%", (long)value);
        lv_label_set_text(c.slider_label[volume], percent);
    } else {
        note("此项当前不可用");
    }
}

static void slider(int y, unsigned volume)
{
    lw_menu_icon(c.panel, volume ? MENU_SPEAKER : MENU_SUN, 34, y);
    label(c.panel, volume ? "音量" : "亮度", &lw_font_22, 79, y + 2, 70, INK);
    unsigned value = volume ? c.system->prefs.volume : c.system->prefs.brightness;
    char percent[12];
    snprintf(percent, sizeof(percent), "%u%%", value);
    c.slider_label[volume] = label(c.panel, percent, &lw_font_18, 466, y + 4, 62, AMBER);
    lv_obj_set_style_text_align(c.slider_label[volume], LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_t *obj = lv_slider_create(c.panel);
    lv_obj_set_pos(obj, 153, y + 11);
    lv_obj_set_size(obj, 289, 10);
    lv_obj_set_ext_click_area(obj, 17);
    lv_slider_set_range(obj, volume ? 0 : 10, 100);
    lv_slider_set_value(obj, (int32_t)value, LV_ANIM_OFF);
    lw_menu_slider_skin(obj);
    if (volume ? c.system->backend.volume == NULL : c.system->backend.brightness == NULL) {
        lv_obj_add_state(obj, LV_STATE_DISABLED);
    }
    lv_obj_add_event_cb(obj, slider_change, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)volume);
    lv_obj_add_event_cb(obj, slider_change, LV_EVENT_RELEASED, (void *)(uintptr_t)volume);
}

static void draw_controls(void)
{
    lw_menu_icon(c.panel, MENU_MORE, 34, 24);
    c.heading = label(c.panel, "控制中心", &lw_font_28, 79, 25, 310, INK);
    button(c.panel, "关闭", 438, 18, 92, 48, CLOSE, false);
    button(c.panel, "Wi-Fi", 34, 87, 130, 57, OPEN_WIFI, false);
    char status[80];
    wifi_status(status, sizeof(status));
    c.summary = label(c.panel, status, &lw_font_18, 187, 104, 325, MUTED);
    box(c.panel, 34, 163, 494, 1, MENU_LINE, 0);
    slider(184, 0);
    slider(250, 1);
    box(c.panel, 34, 300, 494, 1, MENU_LINE, 0);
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

static bool update_network_rows(void)
{
    const lw_system_t *system = c.system;
    const bool usable = system->wifi_enabled && system->backend.network_available;
    const unsigned count = usable ? system->network_count : 0;
    const bool busy = system->wifi == LW_WIFI_SCANNING || system->wifi == LW_WIFI_CONNECTING;
    bool update = c.drawn_count != count || c.drawn_enabled != system->wifi_enabled ||
                  c.drawn_wifi != system->wifi || strcmp(c.drawn_network, system->ssid) != 0;
    for (unsigned i = 0; i < count && !update; ++i) {
        const lw_network_t *left = &c.drawn_networks[i], *right = &system->networks[i];
        update = strcmp(left->ssid, right->ssid) != 0 || left->rssi != right->rssi ||
                 left->secured != right->secured;
    }
    if (!update) return false;
    const int32_t position = lv_obj_get_scroll_y(c.rows);
    lv_obj_clean(c.rows);
    c.drawn_count = count;
    c.drawn_enabled = system->wifi_enabled;
    c.drawn_wifi = system->wifi;
    strcpy(c.drawn_network, system->ssid);
    for (unsigned i = 0; i < count; ++i) {
        const lw_network_t *ap = &system->networks[i];
        c.drawn_networks[i] = *ap;
        char name[33], detail[48];
        display_ssid(name, ap->ssid);
        const bool current = system->ip[0] && !strcmp(ap->ssid, system->ssid);
        lv_obj_t *row = button(c.rows, name, 4, (int)i * 55, 488, 48,
                               (command_t)(AP_FIRST + i), false);
        lv_obj_t *caption = lv_obj_get_child(row, 0);
        lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_align(caption, LV_ALIGN_LEFT_MID, 12, 0);
        lv_obj_set_width(caption, 288);
        snprintf(detail, sizeof(detail), "%s  %d dBm", current ? "已连接" : ap->secured ? "加密" : "开放",
                 (int)ap->rssi);
        label(row, detail, &lw_font_18, 312, 13, 166, current ? AMBER : MUTED);
        if (busy || current) lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    }
    if (count == 0) {
        const char *help = !usable ? (system->wifi_enabled ? "无线准备中" :
                           system->backend.wifi_enable != NULL ? "开启无线后可查找网络" : "此固件没有无线功能")
                           : busy ? "正在查找网络"
                           : "未发现网络，可重新扫描";
        lv_obj_t *message = label(c.rows, help, &lw_font_22, 16, 85, 474, MUTED);
        lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
    }
    lv_obj_update_layout(c.rows);
    lv_obj_scroll_to_y(c.rows, position, LV_ANIM_OFF);
    return true;
}

static const char *clock_status(void)
{
    switch (c.system->wifi_clock) {
    case LW_WIFI_CLOCK_SYNCING: return "正在向网络校时";
    case LW_WIFI_CLOCK_SYNCED: return "时间已校准";
    case LW_WIFI_CLOCK_STALE: return "时间待校准";
    case LW_WIFI_CLOCK_FAILED: return "网络校时超时，可重试或手动设置";
    default: return "";
    }
}

static void refresh_wifi(void)
{
    char status[112], title[60];
    const lw_system_t *system = c.system;
    const lw_persist_status_t storage = c.hooks->persist_status != NULL ?
        c.hooks->persist_status() : (lw_persist_status_t){0};
    c.drawn_nvs = storage.wifi_nvs;
    c.drawn_forget = storage.wifi_forget;
    const bool supported = system->backend.simulated || system->backend.wifi_enable != NULL;
    const bool busy = system->wifi == LW_WIFI_STARTING || system->wifi == LW_WIFI_SCANNING ||
                      system->wifi == LW_WIFI_CONNECTING;
    wifi_status(status, sizeof(status));
    set_text(c.summary, status);
    update_network_rows();
    snprintf(title, sizeof(title), "%s  %u", system->backend.simulated ? "模拟网络" : "附近的网络",
             c.drawn_count);
    set_text(c.list_title, title);
    set_button(c.wifi_toggle, system->wifi_enabled ? "关闭无线" : "开启无线", supported, true);
    set_button(c.scan_button, system->wifi == LW_WIFI_SCANNING ? "扫描中" : "重新扫描",
               system->wifi_enabled && !busy, true);
    /* The bottom row keeps all four buttons and greys out what cannot be used.
     * A button that appears and disappears drags its neighbours sideways, which
     * reads as a layout glitch rather than as "not available right now". */
    set_button(c.disconnect_button, system->wifi == LW_WIFI_CONNECTING ? "取消连接" : "断开",
               system->wifi == LW_WIFI_CONNECTING || system->ip[0] != '\0', true);
    /* Only meaningful once a join succeeded: that is when the network is
     * written to flash (see lw_wifi_store). Erasing it here keeps the next
     * boot from walking back into a network the user rejected. */
    set_button(c.forget_button, "忘记网络", !busy && storage.wifi_forget != LW_PERSIST_PENDING &&
               (system->wifi_enabled || storage.wifi_forget == LW_PERSIST_FAILED), true);
    set_button(c.sync_button, "网络校时",
               system->wifi_clock != LW_WIFI_CLOCK_SYNCING && system->wifi == LW_WIFI_CONNECTED &&
                   system->ip[0] != '\0' && c.hooks->sync_time != NULL,
               c.hooks->sync_time != NULL);
    if (storage.wifi_forget == LW_PERSIST_PENDING) note("正在清除自动连接记录");
    else if (storage.wifi_forget == LW_PERSIST_FAILED) note("未清除网络记录，请检查原 TF 卡后重试");
    else if (storage.wifi_forget == LW_PERSIST_OK && system->wifi == LW_WIFI_IDLE) note("已清除自动连接记录");
    else if (system->wifi_issue && system->wifi != LW_WIFI_FAILED) note(issue_text(system->wifi_issue));
    else if (system->wifi_issue) note("");
    else if (storage.wifi_nvs == LW_PERSIST_FAILED) note("机身保存失败，可重新连接再试");
    else if (storage.wifi_nvs == LW_PERSIST_PENDING) note("正在保存网络记录");
    else if (system->wifi_clock == LW_WIFI_CLOCK_SYNCING || system->wifi_clock == LW_WIFI_CLOCK_FAILED)
        note(clock_status());
    else if (system->wifi == LW_WIFI_CONNECTED && storage.wifi_nvs == LW_PERSIST_OK)
        note(system->wifi_clock == LW_WIFI_CLOCK_SYNCED ? "机身已保存 · 时间已校准" : "网络已存到机身");
    else note(clock_status());
}

static void draw_wifi(void)
{
    button(c.panel, "返回", 26, 18, 88, 48, BACK_CONTROLS, false);
    lw_menu_icon(c.panel, MENU_WIFI, 136, 25);
    c.heading = label(c.panel, "Wi-Fi", &lw_font_28, 181, 26, 210, INK);
    button(c.panel, "关闭", 438, 18, 92, 48, CLOSE, false);
    c.summary = label(c.panel, "", &lw_font_18, 32, 86, 499, MUTED);
    c.list_title = label(c.panel, "", &lw_font_18, 32, 122, 294, MUTED);
    c.wifi_toggle = button(c.panel, "", 398, 113, 129, 46, WIFI_SWITCH, false);
    c.rows = box(c.panel, 28, 172, 506, 222, PAPER, 4);
    lv_obj_add_flag(c.rows, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(c.rows, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(c.rows, LV_SCROLLBAR_MODE_AUTO);
    c.scan_button = button(c.panel, "", 28, 411, 118, 51, SCAN, true);
    c.disconnect_button = button(c.panel, "", 157, 411, 118, 51, DISCONNECT, false);
    c.forget_button = button(c.panel, "", 286, 411, 118, 51, FORGET, false);
    c.sync_button = button(c.panel, "", 415, 411, 118, 51, SYNC, false);
    c.note = label(c.panel, "", &lw_font_device_18, 36, 468, 488, AMBER);
    c.drawn_count = 9;
    refresh_wifi();
}

static unsigned selected_network(void)
{
    for (unsigned i = 0; i < c.system->network_count; ++i) {
        if (!strcmp(c.selected, c.system->networks[i].ssid)) return i;
    }
    return c.system->network_count;
}

static void connect_password(void)
{
    const unsigned index = selected_network();
    const char *password = lv_textarea_get_text(c.password);
    if (index >= c.system->network_count) {
        note("网络列表已变化，请返回重选");
    } else if (!lw_system_wifi_password_valid(&c.system->networks[index], password)) {
        note("请输入 8 至 63 位密码，或 64 位密钥");
    } else if (!lw_system_wifi_connect(c.system, index, password)) {
        note("暂时无法连接，请稍后重试");
    } else {
        render(VIEW_WIFI);
    }
}

static void keyboard(lv_event_t *event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_READY) connect_password();
    else if (code == LV_EVENT_CANCEL) render(VIEW_WIFI);
}

static void draw_password(void)
{
    button(c.panel, "返回", 26, 18, 88, 48, BACK_WIFI, false);
    char name[33];
    display_ssid(name, c.selected);
    c.heading = label(c.panel, name, &lw_font_28, 136, 27, 286, INK);
    button(c.panel, "关闭", 438, 18, 92, 48, CLOSE, false);
    c.password = lv_textarea_create(c.panel);
    lv_obj_set_pos(c.password, 29, 86);
    lv_obj_set_size(c.password, 399, 55);
    lv_textarea_set_one_line(c.password, true);
    lv_textarea_set_password_mode(c.password, true);
    lv_textarea_set_password_show_time(c.password, 0);
    lv_textarea_set_max_length(c.password, 64);
    c.password_toggle = button(c.panel, "显示", 445, 89, 84, 49, SHOW_PASSWORD, false);
    lv_textarea_set_placeholder_text(c.password, "输入密码");
    lv_obj_set_style_text_font(c.password, &lw_font_22, 0);
    lv_obj_set_style_bg_color(c.password, lv_color_hex(MENU_SKY), 0);
    lv_obj_set_style_text_color(c.password, lv_color_hex(INK), 0);
    lv_obj_set_style_border_color(c.password, lv_color_hex(MENU_OFF), 0);
    lv_obj_set_style_text_color(c.password, lv_color_hex(MUTED), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_bg_color(c.password, lv_color_hex(MENU_GOLD), LV_PART_CURSOR);
    lv_obj_set_style_border_color(c.password, lv_color_hex(MENU_GOLD), LV_PART_CURSOR);
    button(c.panel, "连接", 399, 154, 130, 48, CONNECT, true);
    c.note = label(c.panel, c.system->backend.simulated ? "模拟连接，无需真实密码" : "连接成功后可保存密码",
                   &lw_font_18, 30, 168, 351, MUTED);
    lv_obj_t *keypad = lv_keyboard_create(c.panel);
    lv_obj_set_align(keypad, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(keypad, 25, 231);
    lv_obj_set_size(keypad, 512, 246);
    lv_keyboard_set_textarea(keypad, c.password);
    const lv_style_selector_t checked = (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_CHECKED;
    const lv_style_selector_t pressed = (lv_style_selector_t)LV_PART_ITEMS | (lv_style_selector_t)LV_STATE_PRESSED;
    const lv_style_selector_t checked_pressed = checked | (lv_style_selector_t)LV_STATE_PRESSED;
    lv_obj_set_style_text_font(keypad, &lv_font_montserrat_20, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keypad, lv_color_hex(PAPER), 0);
    lv_obj_set_style_bg_color(keypad, lv_color_hex(SOFT), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keypad, lv_color_hex(MENU_SKY), checked);
    lv_obj_set_style_bg_color(keypad, lv_color_hex(MENU_GOLD), pressed);
    lv_obj_set_style_text_color(keypad, lv_color_hex(INK), LV_PART_ITEMS);
    /* Function keys are checked items, not ordinary letters. Override the
     * default light-theme dark ink for that state as well as its press. */
    lv_obj_set_style_text_color(keypad, lv_color_hex(MENU_GOLD), checked);
    lv_obj_set_style_text_color(keypad, lv_color_hex(MENU_SKY), checked_pressed);
    lv_obj_set_style_bg_color(keypad, lv_color_hex(MENU_GOLD), checked_pressed);
    lv_obj_set_style_text_color(keypad, lv_color_hex(MENU_SKY), pressed);
    lv_obj_add_event_cb(keypad, keyboard, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(keypad, keyboard, LV_EVENT_CANCEL, NULL);
}

static void render(view_t view)
{
    const bool entering = c.heading != NULL && c.view != view;
    const int32_t direction = view > c.view ? 16 : -16;
    if (c.password) lv_textarea_set_text(c.password, "");
    lv_obj_clean(c.panel);
    c.heading = c.note = c.summary = c.password = NULL;
    c.view = view;
    c.revision = c.system->revision;
    if (view == VIEW_CONTROLS) draw_controls();
    if (view == VIEW_WIFI) draw_wifi();
    if (view == VIEW_PASSWORD) draw_password();
    if (entering) lw_v51_motion_enter(c.heading, LW_V51_MOTION_X, direction, 140);
}

static void command(lv_event_t *event)
{
    const command_t id = (command_t)(intptr_t)lv_event_get_user_data(event);
    if (id >= AP_FIRST) {
        const unsigned index = (unsigned)(id - AP_FIRST);
        if (index >= c.system->network_count) return;
        const lw_network_t *ap = &c.system->networks[index];
        if (ap->secured) {
            strcpy(c.selected, ap->ssid);
            render(VIEW_PASSWORD);
        } else {
            bool started = lw_system_wifi_connect(c.system, index, "");
            refresh_wifi();
            if (!started) note("连接暂不可用");
        }
        return;
    }
    switch (id) {
    case CLOSE: dismiss(); break;
    case OPEN_WIFI:
        if (c.system->wifi_enabled && c.system->wifi == LW_WIFI_IDLE && !c.system->network_count) {
            (void)lw_system_wifi_scan(c.system);
        }
        render(VIEW_WIFI);
        break;
    case BACK_WIFI: render(VIEW_WIFI); break;
    case BACK_CONTROLS: render(VIEW_CONTROLS); break;
    case WIFI_SWITCH: {
        const bool was_enabled = c.system->wifi_enabled;
        lw_system_wifi_enable(c.system, !was_enabled);
        if (!was_enabled && c.system->wifi_enabled) (void)lw_system_wifi_scan(c.system);
        refresh_wifi();
        break;
    }
    case SCAN: {
        const bool ok = lw_system_wifi_scan(c.system);
        refresh_wifi();
        if (!ok) note("无线当前不可用");
        break;
    }
    case DISCONNECT:
        lw_system_wifi_disconnect(c.system, false);
        refresh_wifi();
        break;
    case FORGET: {
        const bool ok = lw_system_wifi_disconnect(c.system, true);
        refresh_wifi();
        if (!ok) note("无法清除自动连接记录，请重试");
        else if (c.system->backend.simulated || c.hooks->persist_status == NULL)
            note("已清除自动连接记录");
        break;
    }
    case CONNECT:
        if (c.password != NULL) connect_password();
        break;
    case SHOW_PASSWORD:
        if (c.password != NULL) {
            const bool show = lv_textarea_get_password_mode(c.password);
            lv_textarea_set_password_mode(c.password, !show);
            set_button(c.password_toggle, show ? "隐藏" : "显示", true, true);
        }
        break;
    case MUTE: {
        const bool ok = lw_system_mute(c.system, !c.system->prefs.muted);
        if (ok) {
            lw_sfx_set_enabled(!c.system->prefs.muted && c.system->prefs.volume != 0);
            (void)lw_system_save(c.system);
        }
        render(VIEW_CONTROLS);
        if (!ok) note("声音当前不可用");
        break;
    }
    case MUSIC:
        c.hooks->action(LW_V51_CONTROL_MUSIC);
        render(VIEW_CONTROLS);
        break;
    case SYNC:
        if (c.hooks->sync_time != NULL && c.hooks->sync_time()) {
            note(c.system->backend.simulated ? "模拟时间已校准" : "正在向网络校时");
        } else {
            note("校时暂不可用");
        }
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
    if (lv_event_get_target_obj(event) == c.overlay) dismiss();
}

static void swipe_close(lv_event_t *event)
{
    (void)event;
    lv_indev_t *input = lv_indev_active();
    if (input && lv_indev_get_gesture_dir(input) == LV_DIR_TOP && c.view == VIEW_CONTROLS) {
        lv_indev_wait_release(input);
        dismiss();
    }
}

void lw_v51_controls_open(lv_obj_t *parent, lw_system_t *system, const lw_v51_control_hooks_t *hooks)
{
    if (!parent || c.overlay || !system || !hooks || !hooks->action) return;
    lv_point_t from = control_origin;
    if (s_retiring) {
        if (s_retiring_heading) {
            from.x = lv_obj_get_style_translate_x(s_retiring_heading, 0);
            from.y = lv_obj_get_style_translate_y(s_retiring_heading, 0);
        }
        lv_obj_delete(s_retiring);
    }
    c.system = system;
    c.hooks = hooks;
    c.overlay = box(parent, 0, 0, 1024, 600, MENU_SHADOW, 0);
    lv_obj_set_style_bg_opa(c.overlay, LV_OPA_30, 0);
    lv_obj_add_flag(c.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(c.overlay, dismiss_outside, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(c.overlay, swipe_close, LV_EVENT_GESTURE, NULL);
    c.panel = box(c.overlay, 431, 46, 561, 508, PAPER, 24);
    lw_menu_outline(c.panel);
    lv_obj_add_flag(c.panel, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    render(VIEW_CONTROLS);
    /* The live room shares the display bus. The scrim and frame land once;
     * carry the entry spring on the header instead of repainting 561×508
     * foreground pixels and the room underneath on each step. */
    lw_v51_motion_sheet_open(c.heading, from);
}

void lw_v51_controls_refresh(void)
{
    if (!c.overlay) return;
    const lw_persist_status_t storage = c.hooks->persist_status != NULL ?
        c.hooks->persist_status() : (lw_persist_status_t){0};
    const bool storage_changed = c.view == VIEW_WIFI &&
        (storage.wifi_forget != c.drawn_forget || storage.wifi_nvs != c.drawn_nvs);
    if (c.revision == c.system->revision && !storage_changed) return;
    c.revision = c.system->revision;
    if (c.view == VIEW_WIFI) {
        refresh_wifi();
    } else if (c.view == VIEW_CONTROLS && c.summary) {
        char text[80];
        wifi_status(text, sizeof(text));
        if (strcmp(lv_label_get_text(c.summary), text)) lv_label_set_text(c.summary, text);
    }
}

static void retiring_deleted(lv_event_t *event)
{
    if (lv_event_get_target_obj(event) == s_retiring) s_retiring = s_retiring_heading = NULL;
}

static void dismiss(void)
{
    if (!c.overlay) return;
    if (s_retiring) lv_obj_delete(s_retiring);
    if (c.password) {
        lv_textarea_set_text(c.password, "");
        lv_obj_add_flag(c.password, LV_OBJ_FLAG_HIDDEN);
    }
    s_retiring = c.overlay;
    s_retiring_heading = c.heading;
    lv_obj_add_event_cb(s_retiring, retiring_deleted, LV_EVENT_DELETE, NULL);
    lw_v51_motion_sheet_close(s_retiring, c.heading, control_origin);
    memset(&c, 0, sizeof(c));
}

void lw_v51_controls_close(void)
{
    if (s_retiring) lv_obj_delete(s_retiring);
    if (c.password) lv_textarea_set_text(c.password, "");
    if (c.overlay) lv_obj_delete(c.overlay);
    memset(&c, 0, sizeof(c));
}

bool lw_v51_controls_active(void) { return c.overlay != NULL; }
bool lw_v51_controls_wifi_active(void) { return c.overlay && c.view == VIEW_WIFI; }
