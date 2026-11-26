/* Little World - native LVGL lakeside journal. SPDX-License-Identifier: MIT */
#include "lw_almanac_view.h"

#include "lw_almanac_art.h"
#include "lw_app_state.h"
#include "lw_os_design.h"
#include "lw_theme.h"
#include "lw_ui_clock.h"

#define INK 0x24383d
#define MUTED 0x56686a
#define PAPER 0xf7f0e2
#define LINE 0xc8c8b8
#define PINE 0x385e59
#define MILK 0xfff9ed
#define GOLD 0xd6a25e
#define HISTORY_PAGE_SIZE 5u

static const char *const seasons[] = {"春", "夏", "秋", "冬"};
static const char *const weathers[] = {"晴", "多云", "细雨", "薄雾", "落雪"};
static const char *const trails[] = {"湖边", "松林", "桥头"};
static const char *const keepsakes[] = {
    "青柳叶", "新芽", "纸风车",
    "湖光石", "蝉蜕", "玻璃珠",
    "芦苇穗", "松果", "红叶",
    "霜纹石", "冬青枝", "星星纸"
};
static const char *const moments[LW_ALMANAC_TRAILS][4] = {
    {"两只水鸟游过，湖上留下两行波纹。", "你们坐在湖边，等水面慢慢安静。",
     "风把一小片云吹到湖心，又吹散了。", "湖水轻拍石阶，一声比一声轻。"},
    {"光从松针间落下，照亮一小段路。", "松林深处有脚步声。停下，只有风。",
     "树影挨在一起，你们沿着它走。", "小松鼠在路边停住，回头看了你们一眼。"},
    {"木桥轻轻响了两声，像在打招呼。", "从桥上望过去，远处的小屋亮着灯。",
     "桥边有个旧记号，你们并肩看了一会儿。", "桥下的水带着一片叶子，走得很慢。"}
};

static lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                       int x, int y, int width, uint32_t color)
{
    lv_obj_t *object = lw_os_label(parent, text, font, x, y, width, color);
    lv_label_set_long_mode(object, LV_LABEL_LONG_WRAP);
    return object;
}

static lv_obj_t *action(lv_obj_t *parent, const char *title, int x, int y, int width,
                        int height, bool filled, lv_event_cb_t callback, lw_almanac_view_t *view)
{
    lv_obj_t *button = lw_os_box(parent, x, y, width, height, filled ? PINE : PAPER, 5, LV_OPA_COVER);
    lv_obj_set_style_bg_color(button, lv_color_hex(filled ? INK : 0xe3e3d6), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(filled ? PINE : LINE), 0);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, view);
    lv_obj_t *title_label = label(button, title, &lw_font_18, 0, 0, width, filled ? MILK : INK);
    lv_obj_set_style_text_align(title_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(title_label);
    return button;
}

static void line(lv_obj_t *parent, int x, int y, int width)
{
    lw_os_box(parent, x, y, width, 1, LINE, 0, LV_OPA_COVER);
}

lw_date_t lw_almanac_view_today(void)
{
    lw_ui_clock_t clock;
    if (lw_ui_clock_read(&clock) && clock.source != LW_DAY_SOURCE_DEMO) {
        return (lw_date_t){clock.year, (int)clock.month, (int)clock.day};
    }
    return lw_today();
}

static bool same_date(lw_date_t a, lw_date_t b)
{
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

static const lv_image_dsc_t *phase_art(lw_day_phase_t phase)
{
    if (phase >= LW_NIGHT) return lw_almanac_art_get(LW_ALMANAC_ART_NIGHT);
    if (phase == LW_DUSK) return lw_almanac_art_get(LW_ALMANAC_ART_DUSK);
    return lw_almanac_art_get(LW_ALMANAC_ART_DAY);
}

static void draw_detail(lw_almanac_view_t *view, const char *message);

static void choose(lv_event_t *event)
{
    lw_almanac_view_t *view = lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_target_obj(event);
    for (unsigned trail = 0; trail < LW_ALMANAC_TRAILS; ++trail) {
        if (view->choices[trail] != target) continue;
        view->trail = trail;
        for (unsigned i = 0; i < LW_ALMANAC_TRAILS; ++i) {
            lv_obj_t *choice = view->choices[i];
            lv_obj_set_style_border_color(choice, lv_color_hex(i == trail ? PINE : LINE), 0);
            lv_obj_set_style_border_width(choice, i == trail ? 2 : 1, 0);
        }
        draw_detail(view, NULL);
        return;
    }
}

static void claim(lv_event_t *event)
{
    lw_almanac_view_t *view = lv_event_get_user_data(event);
    if (!same_date(view->date, lw_almanac_view_today())) {
        lw_almanac_view_refresh(view, view->phase);
        return;
    }
    lw_almanac_result_t result = lw_almanac_claim(&view->journal, view->date, view->trail);
    if (result == LW_ALMANAC_SAVED) draw_detail(view, "已收入收藏页。");
    else if (result == LW_ALMANAC_STORAGE_ERROR) draw_detail(view, "暂时存不下，请再试一次。");
    else draw_detail(view, NULL);
}

static void draw_detail(lw_almanac_view_t *view, const char *message)
{
    lv_obj_clean(view->detail);
    view->claim = NULL;
    int recorded = lw_almanac_claimed(&view->journal, view->date);
    bool available = lw_almanac_available(&view->journal, view->date);
    lw_almanac_day_t day;
    if (!lw_almanac_describe(view->date, &day)) {
        label(view->detail, "请先设置日期。", &lw_font_22, 0, 24, 306, INK);
        return;
    }

    unsigned item = day.keepsake[view->trail];
    label(view->detail, "路上见到的", &lw_font_18, 0, 2, 304, MUTED);
    label(view->detail, keepsakes[item], &lw_font_28, 0, 26, 306, INK);
    label(view->detail, moments[view->trail][day.event[view->trail]], &lw_font_22, 0, 74, 306, INK);
    if (recorded >= 0) {
        lv_obj_t *status = label(view->detail, "", &lw_font_18, 0, 160, 306, PINE);
        lv_label_set_text_fmt(status, "今日留存 · %s", keepsakes[(unsigned)recorded]);
        if (message) label(view->detail, message, &lw_font_18, 0, 192, 306, MUTED);
    } else if (available) {
        view->claim = action(view->detail, "带回这件", 0, 155, 306, 52, true, claim, view);
        label(view->detail, message ? message : "每天可以留下一件。", &lw_font_18, 0, 220, 306, MUTED);
    } else {
        label(view->detail, "日期早于手札的留存范围。", &lw_font_18, 0, 160, 306, MUTED);
    }
}

static void draw_walk(lw_almanac_view_t *view)
{
    lv_obj_t *body = view->body;
    view->image = lv_image_create(body);
    lv_image_set_src(view->image, phase_art(view->phase));
    lv_obj_set_pos(view->image, 0, 0);
    lv_obj_remove_flag(view->image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    label(body, "微光湖", &lw_font_22, 0, 342, 164, INK);
    lv_obj_t *caption = label(body, "", &lw_font_18, 168, 346, 432, MUTED);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_RIGHT, 0);
    lw_almanac_day_t day;
    if (lw_almanac_describe(view->date, &day)) {
        lv_label_set_text_fmt(caption, "%s · %s%s", seasons[day.season], weathers[day.weather],
                              view->anniversary ? " · 今天是纪念日" : "");
    }

    line(body, 630, 0, 306);
    label(body, "今天走哪条路？", &lw_font_22, 630, 14, 306, INK);
    for (unsigned i = 0; i < LW_ALMANAC_TRAILS; ++i) {
        view->choices[i] = action(body, trails[i], 630 + (int)i * 104, 54, 98, 49, false, choose, view);
        if (i == view->trail) {
            lv_obj_set_style_border_color(view->choices[i], lv_color_hex(PINE), 0);
            lv_obj_set_style_border_width(view->choices[i], 2, 0);
        }
    }
    line(body, 630, 122, 306);
    view->detail = lw_os_box(body, 630, 140, 306, 244, PAPER, 0, LV_OPA_COVER);
    draw_detail(view, NULL);
}

static void draw_history(lw_almanac_view_t *view);

static void browse_history(lv_event_t *event)
{
    lw_almanac_view_t *view = lv_event_get_user_data(event);
    if (lv_event_get_target_obj(event) == view->history_nav[1]) ++view->history_page;
    else if (view->history_page) --view->history_page;
    draw_history(view);
}

static void draw_history(lw_almanac_view_t *view)
{
    lv_obj_t *history = view->history;
    lv_obj_clean(history);
    view->history_nav[0] = view->history_nav[1] = NULL;
    label(history, "最近留存", &lw_font_22, 0, 0, 306, INK);
    if (!view->journal.total) {
        line(history, 0, 46, 306);
        label(history, "第一次散步后，从这里翻看带回的纪念物。", &lw_font_22, 0, 70, 306, MUTED);
        return;
    }

    unsigned start = view->history_page * HISTORY_PAGE_SIZE;
    for (unsigned i = 0; i < HISTORY_PAGE_SIZE; ++i) {
        lw_date_t date;
        unsigned item;
        if (!lw_almanac_recent(&view->journal, start + i, &date, &item)) break;
        int y = 46 + (int)i * 51;
        line(history, 0, y, 306);
        lv_obj_t *row = label(history, "", &lw_font_18, 0, y + 14, 146, MUTED);
        lv_label_set_text_fmt(row, "%04d / %02d / %02d", date.year, date.month, date.day);
        label(history, keepsakes[item], &lw_font_22, 150, y + 11, 156, INK);
    }
    if (view->history_page)
        view->history_nav[0] = action(history, "上一页", 0, 317, 108, 46, false, browse_history, view);
    if (lw_almanac_recent(&view->journal, start + HISTORY_PAGE_SIZE, NULL, NULL))
        view->history_nav[1] = action(history, "下一页", 198, 317, 108, 46, false, browse_history, view);
}

static const char *journal_note(uint32_t next_milestone)
{
    switch (next_milestone) {
    case 1: return "湖边有两张椅子，等第一次来散步的你们。";
    case 3: return "来过一次以后，回家的路就有了记号。";
    case 7: return "纸船带不走日子，但带得走一句晚安。";
    case 14: return "屋里那盏灯，是为散步回来的人留的。";
    case 30: return "每次经过木桥，这个世界都多记住你们一点。";
    default: return "你们曾在这里停下。湖水会记得。";
    }
}

static void draw_collection(lw_almanac_view_t *view)
{
    lv_obj_t *body = view->body;
    label(body, "四季收藏", &lw_font_22, 0, 0, 272, INK);
    unsigned known = 0;
    for (unsigned i = 0; i < LW_ALMANAC_KEEPSAKES; ++i) known += (view->journal.collection >> i) & 1u;
    lv_obj_t *count = label(body, "", &lw_font_18, 380, 4, 220, MUTED);
    lv_obj_set_style_text_align(count, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_text_fmt(count, "%u / %u 件", known, LW_ALMANAC_KEEPSAKES);

    for (unsigned season = 0; season < 4; ++season) {
        int y = 46 + (int)season * 61;
        line(body, 0, y, 600);
        label(body, seasons[season], &lw_font_22, 0, y + 20, 68, INK);
        for (unsigned i = 0; i < LW_ALMANAC_TRAILS; ++i) {
            unsigned item = season * LW_ALMANAC_TRAILS + i;
            bool found = (view->journal.collection & (1u << item)) != 0;
            int x = 72 + (int)i * 176;
            if (found) lw_os_icon(body, OS_I_CHECK, x, y + 23, 18, PINE);
            label(body, found ? keepsakes[item] : "待发现", &lw_font_18,
                  x + 26, y + 22, 128, found ? INK : MUTED);
        }
    }
    line(body, 0, 290, 600);
    lv_obj_t *progress = label(body, "", &lw_font_18, 0, 311, 600, PINE);
    uint32_t milestone = lw_almanac_next_milestone(view->journal.total);
    if (milestone) lv_label_set_text_fmt(progress, "已留存 %lu 天 · 下一个印记 %lu 天",
                                         (unsigned long)view->journal.total, (unsigned long)milestone);
    else lv_label_set_text_fmt(progress, "已留存 %lu 天 · 所有印记已点亮", (unsigned long)view->journal.total);

    label(body, journal_note(milestone), &lw_font_18, 0, 346, 600, MUTED);

    view->history = lw_os_box(body, 630, 0, 306, 380, PAPER, 0, LV_OPA_COVER);
    draw_history(view);
}

static void draw_body(lw_almanac_view_t *view)
{
    view->image = view->detail = view->claim = view->history = NULL;
    view->history_nav[0] = view->history_nav[1] = NULL;
    for (unsigned i = 0; i < LW_ALMANAC_TRAILS; ++i) view->choices[i] = NULL;
    lv_obj_clean(view->body);
    for (unsigned i = 0; i < 2; ++i) {
        lv_obj_set_style_border_width(view->tabs[i], ((i != 0) == view->collection) ? 2 : 1, 0);
        lv_obj_set_style_border_color(view->tabs[i],
                                      lv_color_hex(((i != 0) == view->collection) ? PINE : LINE), 0);
    }
    if (view->collection) draw_collection(view);
    else draw_walk(view);
}

static void switch_tab(lv_event_t *event)
{
    lw_almanac_view_t *view = lv_event_get_user_data(event);
    bool collection = lv_event_get_target_obj(event) == view->tabs[1];
    if (collection == view->collection) return;
    view->collection = collection;
    view->history_page = 0;
    draw_body(view);
}

static void update_clock(lw_almanac_view_t *view)
{
    lv_label_set_text_fmt(view->clock_label, "%04d / %02d / %02d",
                          view->date.year, view->date.month, view->date.day);
    view->anniversary = lw_date_valid(view->date) &&
                        lw_days_until_anniversary(lw_app_state()->anniversary, view->date) == 0;
}

void lw_almanac_view_open(lw_almanac_view_t *view, lv_obj_t *parent, lw_day_phase_t phase)
{
    if (!view->loaded) {
        lw_almanac_load(&view->journal);
        view->loaded = true;
    }

    view->date = lw_almanac_view_today();
    view->phase = phase;
    view->root = lw_os_box(parent, 0, 49, 1024, 468, PAPER, 0, LV_OPA_COVER);
    lw_os_box(view->root, 0, 0, 1024, 3, GOLD, 0, LV_OPA_COVER);
    label(view->root, "微光手札", &lw_font_28, 42, 16, 230, INK);
    view->clock_label = label(view->root, "", &lw_font_18, 277, 25, 310, MUTED);
    view->tabs[0] = action(view->root, "今日散步", 698, 12, 136, 44, false, switch_tab, view);
    view->tabs[1] = action(view->root, "收藏页", 846, 12, 132, 44, false, switch_tab, view);
    view->body = lw_os_box(view->root, 42, 72, 936, 388, PAPER, 0, LV_OPA_COVER);
    update_clock(view);
    draw_body(view);
}

void lw_almanac_view_detach(lw_almanac_view_t *view)
{
    view->root = view->body = view->detail = view->image = view->claim = view->clock_label = view->history = NULL;
    view->history_nav[0] = view->history_nav[1] = NULL;
    view->tabs[0] = view->tabs[1] = NULL;
    for (unsigned i = 0; i < LW_ALMANAC_TRAILS; ++i) view->choices[i] = NULL;
}

void lw_almanac_view_refresh(lw_almanac_view_t *view, lw_day_phase_t phase)
{
    if (!view->root) return;
    lw_date_t date = lw_almanac_view_today();
    bool new_day = !same_date(date, view->date);
    bool phase_changed = phase != view->phase;
    lw_day_phase_t prior_phase = view->phase;
    view->phase = phase;
    if (new_day) {
        view->date = date;
        update_clock(view);
    }
    if (new_day && !view->collection) {
        view->trail = 0;
        draw_body(view);
    } else if (phase_changed && view->image && phase_art(prior_phase) != phase_art(phase)) {
        lv_image_set_src(view->image, phase_art(phase));
    }
}

lv_obj_t *lw_almanac_view_control(const lw_almanac_view_t *view, lw_os_control_t control)
{
    if (control == OC_ALMANAC_WALK) return view->tabs[0];
    if (control == OC_ALMANAC_COLLECTION) return view->tabs[1];
    if (control == OC_ALMANAC_CLAIM) return view->claim;
    if (control == OC_ALMANAC_NEWER) return view->history_nav[0];
    if (control == OC_ALMANAC_OLDER) return view->history_nav[1];
    if (control >= OC_ALMANAC_TRAIL0 && control <= OC_ALMANAC_TRAIL2) return view->choices[control - OC_ALMANAC_TRAIL0];
    return NULL;
}
