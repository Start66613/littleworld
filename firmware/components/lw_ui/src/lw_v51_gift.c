/* First-opening gift and scrapbook. SPDX-License-Identifier: MIT */
#include "lw_v51_gift.h"

#include <stdio.h>
#include <string.h>

#include "lw/lw_platform.h"
#include "lw/lw_state.h"
#include "lw_content.h"
#include "lw_ui_clock.h"
#include "lw_v5.h"
#include "lw_v5_photo.h"

#define WIDTH 1024
#define HEIGHT 600
#define PAPER 0xf5eee1u
#define SHEET 0xfff9edu
#define LINE 0xd9cbb6u
#define INK 0x392b26u
#define MUTED 0x705d4eu
#define ROSE 0x925a4bu
#define DARK 0x251d28u
#define PALE 0xf9ead4u
#define SAVE_SIZE 16u

LV_FONT_DECLARE(lw_font_18);
LV_FONT_DECLARE(lw_font_22);
LV_FONT_DECLARE(lw_font_28);

typedef enum { WELCOME, PHOTOS, ENVELOPE, LETTER, ENTER, COMPLETE } gift_stage_t;
typedef enum { CLOSED, GIFT, MEMOIR } view_kind_t;

typedef struct {
    gift_stage_t stage;
    unsigned photo;
    uint32_t sequence;
    unsigned slot;
    bool saved;
} gift_progress_t;

static struct {
    lv_obj_t *root;
    lv_obj_t *view;
    lv_obj_t *save_notice;
    lv_obj_t *music_caption;
    lv_image_dsc_t photo;
    gift_progress_t progress;
    unsigned memoir_index;
    view_kind_t view_kind;
    view_kind_t letter_from;
    bool replay;
    bool transitioning;
    bool save_failed;
    void (*toggle_music)(void);
    bool (*music_playing)(void);
    void (*open_letter)(void);
    void (*enter_home)(void);
} ui;

/* Follow the old gift's separate progress-record convention. A unique key
 * and two alternating slots preserve both old saves and the previous step. */
static const char *const progress_keys[] = {"lwgift51_a", "lwgift51_b"};

static uint32_t get_u32(const unsigned char *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void put_u32(unsigned char *data, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) data[i] = (unsigned char)(value >> (8u * i));
}

static void load_progress(void)
{
    const lw_platform_t *platform = lw_platform_get();
    if (platform == NULL || platform->storage_read == NULL) return;
    for (unsigned slot = 0; slot < 2; ++slot) {
        unsigned char bytes[SAVE_SIZE + 1u];
        size_t length = sizeof(bytes);
        if (!platform->storage_read(progress_keys[slot], bytes, &length) || length != SAVE_SIZE ||
            memcmp(bytes, "LWG5", 4) != 0 || bytes[4] != 1 || bytes[5] > COMPLETE ||
            bytes[6] >= LW_CONTENT_MAX_PHOTOS || bytes[7] != 0 ||
            get_u32(bytes + 12) != lw_crc32(bytes, 12)) continue;
        const uint32_t sequence = get_u32(bytes + 8);
        const uint32_t difference = sequence - ui.progress.sequence;
        if (!ui.progress.saved || (difference != 0 && difference < UINT32_C(0x80000000))) {
            ui.progress = (gift_progress_t){(gift_stage_t)bytes[5], bytes[6], sequence, slot, true};
        }
    }
}

static void set_progress(gift_stage_t stage, unsigned photo)
{
    ui.progress.stage = stage;
    ui.progress.photo = photo;
    if (ui.replay) return;
    const lw_platform_t *platform = lw_platform_get();
    const unsigned slot = ui.progress.saved ? 1u - ui.progress.slot : 0;
    const uint32_t sequence = ui.progress.sequence + 1u;
    unsigned char bytes[SAVE_SIZE] = {'L', 'W', 'G', '5', 1, (unsigned char)stage, (unsigned char)photo};
    put_u32(bytes + 8, sequence);
    put_u32(bytes + 12, lw_crc32(bytes, 12));
    ui.save_failed = platform == NULL || platform->storage_write == NULL ||
                     !platform->storage_write(progress_keys[slot], bytes, sizeof(bytes));
    if (!ui.save_failed) {
        ui.progress.saved = true;
        ui.progress.sequence = sequence;
        ui.progress.slot = slot;
    }
}

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int width, int height, uint32_t color, int radius)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(object, radius, 0);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return object;
}

static lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                       int x, int y, int width, uint32_t color)
{
    lv_obj_t *object = lv_label_create(parent);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_width(object, width);
    lv_obj_set_style_text_font(object, font, 0);
    lv_obj_set_style_text_color(object, lv_color_hex(color), 0);
    lv_label_set_text(object, text != NULL ? text : "");
    return object;
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, int x, int y, int width, int height,
                        uint32_t color, uint32_t ink, lv_event_cb_t callback, void *context)
{
    lv_obj_t *object = box(parent, x, y, width, height, color, 8);
    lv_obj_add_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_opa(object, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_t *caption = label(object, text, &lw_font_22, 0, 0, width, ink);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(caption);
    lv_obj_add_event_cb(object, callback, LV_EVENT_CLICKED, context);
    return object;
}

static lv_obj_t *text_area(lv_obj_t *parent, const char *text, int x, int y, int width,
                           int height, uint32_t paper, uint32_t ink, bool centered)
{
    lv_obj_t *area = box(parent, x, y, width, height, paper, 0);
    lv_obj_add_flag(area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(area, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(area, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_t *body = label(area, text, lw_v5_body_font(), 0, 0, width - 12, ink);
    lv_obj_set_style_text_line_space(body, 9, 0);
    if (centered) {
        lv_obj_set_style_text_align(body, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_x(body, 6);
    }
    return area;
}

static void close_view(void)
{
    if (ui.view != NULL) lv_obj_delete(ui.view);
    ui.view = NULL;
    ui.save_notice = NULL;
    ui.music_caption = NULL;
    ui.view_kind = CLOSED;
    ui.transitioning = false;
    lw_v5_photo_dispose(&ui.photo);
}

static lv_obj_t *open_view(view_kind_t kind, uint32_t color)
{
    close_view();
    ui.view = box(ui.root, 0, 0, WIDTH, HEIGHT, color, 0);
    ui.view_kind = kind;
    lv_obj_add_flag(ui.view, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(ui.view, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_move_foreground(ui.view);
    return ui.view;
}

static void fit_photo(lv_obj_t *parent, const char *path, int x, int y, unsigned width, unsigned height)
{
    lv_obj_t *frame = box(parent, x, y, (int)width, (int)height, 0xf0e5d3u, 4);
    if (path != NULL && *path && lw_v5_photo_decode(path, &ui.photo)) {
        const uint32_t horizontal = width * 256u / ui.photo.header.w;
        const uint32_t vertical = height * 256u / ui.photo.header.h;
        uint32_t scale = horizontal < vertical ? horizontal : vertical;
        if (scale > 512u) scale = 512u;
        lv_obj_t *image = lv_image_create(frame);
        lv_image_set_src(image, &ui.photo);
        lv_image_set_scale(image, scale);
        lv_obj_center(image);
    } else if (path != NULL && *path) {
        lv_obj_t *notice = label(frame, "照片暂时无法打开", &lw_font_18, 0, 0, (int)width, MUTED);
        lv_obj_set_style_text_align(notice, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(notice);
    }
}

static void show_date(lv_obj_t *parent, lw_date_t date, int x, int y, int width, uint32_t color)
{
    if (!lw_date_valid(date)) return;
    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%04d.%02d.%02d", date.year, date.month, date.day);
    label(parent, buffer, &lw_font_18, x, y, width, color);
}

static void paint_gift(bool fade);
static void paint_memoir(void);

static void remove_veil(lv_anim_t *animation)
{
    lv_obj_delete(lv_anim_get_user_data(animation));
}

static void animate_veil(void *object, int32_t opacity)
{
    lv_obj_set_style_bg_opa(object, (lv_opa_t)opacity, 0);
}

static void fade_reveal(lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *veil = box(parent, 0, 0, WIDTH, HEIGHT, color, 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, veil);
    lv_anim_set_user_data(&anim, veil);
    lv_anim_set_values(&anim, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_duration(&anim, 380);
    lv_anim_set_exec_cb(&anim, animate_veil);
    lv_anim_set_completed_cb(&anim, remove_veil);
    if (lv_anim_start(&anim) == NULL) lv_obj_delete(veil);
}

static void leave_gift(lv_event_t *event)
{
    if (ui.transitioning) return;
    const bool continue_without_save = lv_event_get_user_data(event) != NULL;
    if (!continue_without_save) {
        const gift_stage_t previous_stage = ui.progress.stage;
        const unsigned previous_photo = ui.progress.photo;
        set_progress(COMPLETE, 0);
        if (ui.save_failed) {
            ui.progress.stage = previous_stage;
            ui.progress.photo = previous_photo;
            if (ui.save_notice != NULL) lv_obj_delete(ui.save_notice);
            const uint32_t paper = previous_stage == WELCOME ? DARK : PAPER;
            const uint32_t ink = previous_stage == WELCOME ? PALE : ROSE;
            ui.save_notice = box(ui.view, 322, 540, 652, 49, paper, 0);
            label(ui.save_notice, "进度暂未保存，可重试", &lw_font_18, 0, 13, 314, ink);
            button(ui.save_notice, "仍然进入小家", 448, 0, 202, 48, paper, ink, leave_gift, &ui);
            return;
        }
    }
    close_view();
    ui.replay = false;
    if (ui.enter_home != NULL) ui.enter_home();
    fade_reveal(ui.root, PAPER);
}

static void enter_letter(void)
{
    ui.letter_from = ui.view_kind;
    close_view();
    if (ui.open_letter != NULL) ui.open_letter();
}

static void move_gift(int direction)
{
    const lw_content_t *data = lw_content_get();
    const unsigned selected_count = data->gift_photo_count;
    switch (ui.progress.stage) {
    case WELCOME:
        if (direction < 0) return;
        set_progress(selected_count > 0 ? PHOTOS : ENVELOPE, 0);
        break;
    case PHOTOS:
        if (direction < 0) {
            if (ui.progress.photo > 0) set_progress(PHOTOS, ui.progress.photo - 1u);
            else set_progress(WELCOME, 0);
        } else if (ui.progress.photo + 1u < selected_count) {
            set_progress(PHOTOS, ui.progress.photo + 1u);
        } else set_progress(ENVELOPE, 0);
        break;
    case ENVELOPE:
        if (selected_count > 0) set_progress(PHOTOS, selected_count - 1u);
        else set_progress(WELCOME, 0);
        break;
    case ENTER:
        if (direction < 0) set_progress(ENVELOPE, 0);
        break;
    case LETTER:
    case COMPLETE:
        return;
    }
    paint_gift(false);
}

static void gift_move(lv_event_t *event)
{
    move_gift((int)(intptr_t)lv_event_get_user_data(event));
}

static void gift_swipe(lv_event_t *event)
{
    (void)event;
    if (ui.progress.stage != PHOTOS || lv_indev_active() == NULL) return;
    const lv_dir_t direction = lv_indev_get_gesture_dir(lv_indev_active());
    if (direction == LV_DIR_LEFT) move_gift(1);
    else if (direction == LV_DIR_RIGHT) move_gift(-1);
}

static void animate_y(void *object, int32_t y)
{
    lv_obj_set_y(object, y);
}

static void letter_ready(lv_anim_t *animation)
{
    (void)animation;
    if (ui.view_kind == GIFT && ui.progress.stage == LETTER) enter_letter();
}

static void unseal(lv_event_t *event)
{
    if (ui.transitioning) return;
    set_progress(LETTER, 0);
    ui.transitioning = true;
    lv_obj_t *paper = lv_event_get_user_data(event);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, paper);
    lv_anim_set_values(&anim, 181, 126);
    lv_anim_set_duration(&anim, 240);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, animate_y);
    lv_anim_set_completed_cb(&anim, letter_ready);
    if (lv_anim_start(&anim) == NULL) enter_letter();
}

static lv_obj_t *make_envelope(lv_obj_t *stage, bool clickable)
{
    const int envelope_x = 326;
    lv_obj_t *paper = box(stage, envelope_x + 34, 181, 304, 176, SHEET, 4);
    for (unsigned i = 0; i < 3; ++i) box(paper, 35, 25 + (int)i * 18, 234, 1, LINE, 0);
    lv_obj_t *face = box(stage, envelope_x, 214, 372, 192, 0xe9d6b9u, 9);
    static const lv_point_precise_t seams[] = {{0, 178}, {184, 62}, {368, 178}};
    static const lv_point_precise_t flap[] = {{0, 5}, {184, 121}, {368, 5}};
    lv_obj_t *line = lv_line_create(face);
    lv_line_set_points(line, seams, sizeof(seams) / sizeof(seams[0]));
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_color(line, lv_color_hex(0xd3b998u), 0);
    line = lv_line_create(face);
    lv_line_set_points(line, flap, sizeof(flap) / sizeof(flap[0]));
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_color(line, lv_color_hex(0xc3a685u), 0);
    lv_obj_t *seal = box(face, 160, 94, 52, 52, ROSE, LV_RADIUS_CIRCLE);
    box(seal, 12, 24, 28, 2, 0xeac1a6u, 0);
    box(seal, 25, 11, 2, 28, 0xeac1a6u, 0);
    if (clickable) {
        lv_obj_add_flag(face, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(face, unseal, LV_EVENT_CLICKED, paper);
    }
    return paper;
}

void lw_v51_gift_audio(void (*toggle)(void), bool (*playing)(void))
{
    ui.toggle_music = toggle;
    ui.music_playing = playing;
}

void lw_v51_gift_audio_refresh(void)
{
    if (ui.music_caption == NULL || ui.music_playing == NULL) return;
    const char *caption = ui.music_playing() ? "关闭音乐" : "播放音乐";
    if (strcmp(caption, lv_label_get_text(ui.music_caption)) != 0) {
        lv_label_set_text(ui.music_caption, caption);
    }
}

static void toggle_gift_music(lv_event_t *event)
{
    (void)event;
    if (ui.toggle_music != NULL) ui.toggle_music();
    lw_v51_gift_audio_refresh();
}

static void paint_gift(bool fade)
{
    const lw_content_t *data = lw_content_get();
    gift_stage_t stage = ui.progress.stage;
    if (stage == PHOTOS && data->gift_photo_count == 0) stage = ENVELOPE;
    if ((stage == ENVELOPE || stage == LETTER) && data->letter_count == 0) stage = ENTER;
    if (stage != ui.progress.stage) set_progress(stage, 0);
    lv_obj_t *view = open_view(GIFT, stage == WELCOME ? DARK : PAPER);
    const uint32_t page_color = stage == WELCOME ? DARK : PAPER;
    const uint32_t action_color = stage == WELCOME ? PALE : MUTED;
    if (stage != ENTER) button(view, "跳过", 883, 27, 104, 48, page_color,
                               action_color, leave_gift, NULL);
    if (stage <= ENVELOPE && data->home.gift_music && ui.toggle_music != NULL && ui.music_playing != NULL) {
        lv_obj_t *music = button(view, "", 742, 27, 128, 48, page_color,
                                 action_color, toggle_gift_music, NULL);
        ui.music_caption = lv_obj_get_child(music, 0);
        lw_v51_gift_audio_refresh();
    }

    if (stage == WELCOME) {
        lv_obj_t *heading = label(view, "我们的小世界", &lw_font_28, 172, 146, 680, PALE);
        lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
        box(view, 469, 205, 86, 1, 0xa48775u, 0);
        const char *welcome = data->welcome != NULL && data->welcome[0] ? data->welcome :
                              "这是一个只属于我们的小世界。";
        text_area(view, welcome, 172, 241, 680, 142, DARK, PALE, true);
        button(view, "打开礼物", 410, 427, 204, 58, ROSE, SHEET, gift_move, (void *)(intptr_t)1);
        if (fade) fade_reveal(view, DARK);
    } else if (stage == PHOTOS) {
        if (ui.progress.photo >= data->gift_photo_count) set_progress(PHOTOS, data->gift_photo_count - 1u);
        const unsigned index = data->gift_photo_indices[ui.progress.photo];
        if (index < data->photo_count) {
            const lw_content_photo_t *photo = &data->photos[index];
            lv_obj_t *mount = box(view, 48, 77, 578, 446, SHEET, 7);
            fit_photo(mount, photo->path, 13, 13, 552, 420);
            label(view, "我们的回忆", &lw_font_18, 659, 115, 311, ROSE);
            show_date(view, photo->date, 659, 157, 310, MUTED);
            lv_obj_t *title = label(view, photo->title, lw_v5_body_font(), 659, 192, 311, INK);
            lv_obj_set_height(title, 68);
            lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
            text_area(view, photo->description, 659, 270, 311, 169, PAPER, MUTED, false);
        }
        char number[24];
        snprintf(number, sizeof(number), "%u / %u", ui.progress.photo + 1u, data->gift_photo_count);
        label(view, number, &lw_font_18, 49, 546, 180, MUTED);
        button(view, "上一张", 659, 465, 132, 55, SHEET, INK, gift_move, (void *)(intptr_t)-1);
        button(view, "继续", 806, 465, 164, 55, ROSE, SHEET, gift_move, (void *)(intptr_t)1);
        lv_obj_add_event_cb(view, gift_swipe, LV_EVENT_GESTURE, NULL);
    } else if (stage == ENVELOPE) {
        lv_obj_t *heading = label(view, "一封信", &lw_font_28, 221, 81, 582, INK);
        lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_t *paper = make_envelope(view, true);
        button(view, "返回", 49, 501, 114, 52, SHEET, INK, gift_move, (void *)(intptr_t)-1);
        button(view, "拆开信封", 415, 459, 194, 57, ROSE, SHEET, unseal, paper);
    } else if (stage == LETTER) {
        enter_letter();
    } else if (stage == ENTER) {
        lv_obj_t *heading = label(view, "我们的小家", &lw_font_28, 172, 197, 680, INK);
        lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);
        box(view, 469, 260, 86, 1, LINE, 0);
        button(view, "进入我们的小家", 385, 334, 254, 60, ROSE, SHEET, leave_gift, NULL);
    }
    if (ui.view != NULL) {
        if (ui.save_failed) {
            label(view, "进度暂未保存", &lw_font_18, 50, 35, 330, stage == WELCOME ? PALE : ROSE);
        }
        lv_obj_update_layout(view);
    }
}

static void dismiss_memoir(lv_event_t *event)
{
    (void)event;
    close_view();
}

static void memoir_move(lv_event_t *event)
{
    const bool backwards = (intptr_t)lv_event_get_user_data(event) < 0;
    if (backwards && ui.memoir_index > 0) --ui.memoir_index;
    else if (!backwards && ui.memoir_index + 1u < lw_content_get()->memory_count) ++ui.memoir_index;
    paint_memoir();
}

static void memoir_letter(lv_event_t *event)
{
    (void)event;
    enter_letter();
}

static void memoir_replay(lv_event_t *event)
{
    (void)event;
    ui.replay = true;
    ui.save_failed = false;
    set_progress(WELCOME, 0);
    paint_gift(true);
}

static void paint_memoir(void)
{
    lv_obj_t *view = open_view(MEMOIR, PAPER);
    const lw_content_t *data = lw_content_get();
    label(view, "回忆录", &lw_font_28, 49, 40, 260, INK);
    button(view, "返回", 862, 29, 114, 50, SHEET, INK, dismiss_memoir, NULL);
    box(view, 48, 96, 928, 1, LINE, 0);

    lw_ui_clock_t clock;
    const lw_date_t anniversary = lw_v5_anniversary_start();
    if (lw_date_valid(anniversary) && lw_ui_clock_read(&clock) && clock.trusted) {
        lw_date_t today = {clock.year, (int)clock.month, (int)clock.day};
        if (lw_date_valid(today)) {
            int between = lw_days_between(anniversary, today);
            char summary[128];
            snprintf(summary, sizeof(summary), "在一起  %d  天   ·   距纪念日  %d  天",
                     between >= 0 ? between : 0, lw_days_until_anniversary(anniversary, today));
            label(view, summary, &lw_font_18, 240, 48, 605, MUTED);
        }
    }

    lv_obj_t *book = box(view, 48, 119, 928, 369, SHEET, 8);
    box(book, 463, 22, 1, 325, LINE, 0);
    if (data->memory_count > 0) {
        if (ui.memoir_index >= data->memory_count) ui.memoir_index = 0;
        const lw_memory_t *entry = &data->memories[ui.memoir_index];
        if (entry->photo != NULL && *entry->photo) fit_photo(book, entry->photo, 20, 24, 425, 321);
        else show_date(book, entry->date, 120, 151, 290, ROSE);
        show_date(book, entry->date, 496, 37, 397, ROSE);
        lv_obj_t *title = label(book, entry->title, lw_v5_body_font(), 496, 81, 398, INK);
        lv_obj_set_height(title, 57);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        box(book, 496, 146, 396, 1, LINE, 0);
        text_area(book, entry->body, 496, 168, 398, 170, SHEET, MUTED, false);
        if (ui.memoir_index > 0) button(view, "上一页", 49, 515, 106, 51, SHEET, INK, memoir_move, (void *)(intptr_t)-1);
        if (ui.memoir_index + 1u < data->memory_count) button(view, "下一页", 169, 515, 106, 51, SHEET, INK, memoir_move, (void *)(intptr_t)1);
    } else {
        lv_obj_t *empty = label(book, "还没有写下回忆", &lw_font_22, 492, 131, 399, MUTED);
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
    }
    if (data->letter_count > 0) button(view, "读一封信", 613, 515, 143, 51, SHEET, INK, memoir_letter, NULL);
    if (data->gift_enabled) button(view, "重温第一次见面", 770, 515, 206, 51, ROSE, SHEET, memoir_replay, NULL);
}

bool lw_v51_gift_start(lv_obj_t *root, const char *resource_root,
                      void (*open_letter)(void), void (*enter_home)(void))
{
    (void)resource_root; /* shared photo decoder already uses the content root */
    if (root == NULL || ui.root != NULL) return false;
    ui.root = root;
    ui.open_letter = open_letter;
    ui.enter_home = enter_home;
    load_progress();
    if (!lw_content_get()->gift_enabled || ui.progress.stage == COMPLETE) return false;
    paint_gift(ui.progress.stage == WELCOME);
    return lw_v51_gift_active();
}

void lw_v51_gift_stop(void)
{
    close_view();
    memset(&ui, 0, sizeof(ui));
}

bool lw_v51_gift_active(void)
{
    return ui.view_kind == GIFT || ui.letter_from == GIFT;
}

bool lw_v51_memoir_active(void)
{
    return ui.view_kind == MEMOIR;
}

bool lw_v51_gift_return_from_letter(void)
{
    const view_kind_t from = ui.letter_from;
    if (from == CLOSED) return false;
    ui.letter_from = CLOSED;
    if (ui.enter_home != NULL) ui.enter_home();
    if (from == GIFT) {
        set_progress(ENTER, 0);
        paint_gift(false);
    } else paint_memoir();
    return true;
}

void lw_v51_memoir_open(void)
{
    if (ui.root == NULL || lw_v51_gift_active() || ui.view_kind != CLOSED) return;
    ui.memoir_index = 0;
    paint_memoir();
}
