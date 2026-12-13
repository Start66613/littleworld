/* Device-native stove and table controls, vessels and food. SPDX-License-Identifier: MIT */
#include "lw_v6_rooms_fixtures.h"

#include <string.h>

LV_FONT_DECLARE(lw_v6_rooms_font);

typedef struct {
    lw_v6_kitchen_command_t command;
    lw_v6_kitchen_recipe_t recipe;
} menu_action_t;

static struct {
    const lw_v6_kitchen_t *state;
    lw_v6_room_kitchen_cb_t command;
    void *user;
} kitchen;

static struct {
    lv_obj_t *panel, *caption, *button[2], *button_label[2], *steam[3];
    lv_obj_t *bowl[2], *rim[2], *inside[2], *food[2], *garnish[2];
    lv_obj_t *ingredients[2];
    lv_timer_t *steam_timer;
    menu_action_t action[2];
    lw_v6_room_target_t target;
    lw_v6_room_lighting_t light;
    uint32_t last_render;
    unsigned steam_phase;
    bool menu_active;
} fixtures;

static lv_obj_t *shape(lv_obj_t *parent, int x, int y, int w, int h,
                       uint32_t color, lv_opa_t opacity, int radius)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, w, h);
    lv_obj_set_style_bg_color(object, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(object, opacity, LV_PART_MAIN);
    lv_obj_set_style_radius(object, radius, LV_PART_MAIN);
    return object;
}

static lv_obj_t *caption(lv_obj_t *parent, const char *text, uint32_t color)
{
    lv_obj_t *object = lv_label_create(parent);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_color(object, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_text_font(object, &lw_v6_rooms_font, LV_PART_MAIN);
    lv_label_set_text(object, text);
    return object;
}

static void set_visible(lv_obj_t *object, bool visible)
{
    if (visible) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

static const char *meal_name(const lw_v6_kitchen_t *state)
{
    return state->recipe == LW_V6_KITCHEN_MILLET ? "小米粥" : "蔬菜汤";
}

static void action_slot(unsigned slot, const char *label, lw_v6_kitchen_command_t command,
                        lw_v6_kitchen_recipe_t recipe)
{
    fixtures.action[slot] = (menu_action_t){command, recipe};
    lv_label_set_text(fixtures.button_label[slot], label);
    lv_obj_center(fixtures.button_label[slot]);
    set_visible(fixtures.button[slot], true);
}

static void paint_menu(void)
{
    if (!fixtures.menu_active || kitchen.state == NULL) return;
    const lw_v6_kitchen_t *state = kitchen.state;
    set_visible(fixtures.button[0], false);
    set_visible(fixtures.button[1], false);
    const bool fridge = fixtures.target == LW_V6_ROOM_FRIDGE || fixtures.target == LW_V6_ROOM_COUNTER;
    const bool stove = fixtures.target == LW_V6_ROOM_STOVE;
    const bool sink = fixtures.target == LW_V6_ROOM_SINK;
    const bool selectable = kitchen.command != NULL;
    const char *heading;

    switch (state->phase) {
    case LW_V6_KITCHEN_EMPTY:
        heading = fridge ? "选食材" : stove ? "灶台 · 请先备料" : sink ? "水槽" : "两人餐桌";
        if (fridge && selectable) {
            action_slot(0, "小米粥", LW_V6_KITCHEN_PREPARE, LW_V6_KITCHEN_MILLET);
            action_slot(1, "蔬菜汤", LW_V6_KITCHEN_PREPARE, LW_V6_KITCHEN_SOUP);
        }
        break;
    case LW_V6_KITCHEN_PREPARED:
        heading = "已备好食材";
        if (stove && selectable) action_slot(0, "开始加热", LW_V6_KITCHEN_HEAT, LW_V6_KITCHEN_NO_RECIPE);
        else if (fridge && selectable) action_slot(0, "取消备料", LW_V6_KITCHEN_CANCEL_PREP, LW_V6_KITCHEN_NO_RECIPE);
        break;
    case LW_V6_KITCHEN_HEATING:
        heading = "正在加热";
        break;
    case LW_V6_KITCHEN_READY:
        heading = "已煮好";
        if (!sink && !fridge && selectable) action_slot(0, "上桌", LW_V6_KITCHEN_SERVE, LW_V6_KITCHEN_NO_RECIPE);
        break;
    case LW_V6_KITCHEN_SERVED:
        heading = meal_name(state);
        if (sink && selectable &&
            (state->seated == 0 || (state->bites[0] == 0 && state->bites[1] == 0)))
            action_slot(0, "收拾餐桌", LW_V6_KITCHEN_CLEAR, LW_V6_KITCHEN_NO_RECIPE);
        break;
    default:
        heading = "灶台";
        break;
    }
    lv_label_set_text(fixtures.caption, heading);
}

static void close_panel(lv_event_t *event)
{
    (void)event;
    fixtures.menu_active = false;
    set_visible(fixtures.panel, false);
}

static void switch_menu(lv_event_t *event)
{
    const unsigned slot = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    if (slot >= 2 || !fixtures.menu_active || kitchen.command == NULL) return;
    const menu_action_t action = fixtures.action[slot];
    if (kitchen.command(action.command, action.recipe, kitchen.user)) {
        if (fixtures.panel != NULL) {
            fixtures.menu_active = false;
            set_visible(fixtures.panel, false);
            lw_v6_rooms_fixtures_tick(&fixtures.light);
        }
    } else if (fixtures.caption != NULL) {
        lv_label_set_text(fixtures.caption, "请等一会儿");
    }
}

static void panel_create(lv_obj_t *parent)
{
    fixtures.panel = shape(parent, 27, 25, 255, 99, 0xecd6b6, 242, 9);
    lv_obj_set_style_border_color(fixtures.panel, lv_color_hex(0x876146), LV_PART_MAIN);
    lv_obj_set_style_border_width(fixtures.panel, 1, LV_PART_MAIN);
    fixtures.caption = caption(fixtures.panel, "", 0x412d26);
    lv_obj_set_pos(fixtures.caption, 14, 11);

    lv_obj_t *close = shape(fixtures.panel, 218, 5, 30, 29, 0x684534, LV_OPA_COVER, 6);
    lv_obj_add_flag(close, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(close, close_panel, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t *close_label = caption(close, "X", 0xffe8c8);
    lv_obj_center(close_label);
    for (unsigned index = 0; index < 2; ++index) {
        lv_obj_t *button = shape(fixtures.panel, 13 + (int)index * 118, 48, 109, 39,
                                 0x684534, LV_OPA_COVER, 7);
        fixtures.button[index] = button;
        fixtures.button_label[index] = caption(button, "", 0xffe8c8);
        lv_obj_set_style_bg_color(button, lv_color_hex(0x8e674d), LV_STATE_PRESSED);
        lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(button, switch_menu, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)index);
    }
    set_visible(fixtures.panel, false);
}

#include "lw_v6_food_art.inc"
#include "lw_v6_food_motion.inc"

static void steam_wave(lv_timer_t *timer)
{
    (void)timer;
    static const lv_opa_t strength[] = {28, 55, 91, 112, 97, 74, 48, 33};
    ++fixtures.steam_phase;
    if (table_art.pixels) {
        meal_steam(fixtures.steam_phase, &fixtures.light);
        return;
    }
    for (unsigned index = 0; index < 3; ++index)
        lv_obj_set_style_line_opa(fixtures.steam[index], strength[(fixtures.steam_phase + 2u * index) % 8u],
                                  LV_PART_MAIN);
}

static void props_create(lv_obj_t *parent)
{
    if (meal_art_mount(parent)) return;
    static const lv_point_precise_t curl[] = {{3, 16}, {1, 12}, {1, 9}, {4, 5}, {4, 1}};
    for (unsigned index = 0; index < 3; ++index) {
        lv_obj_t *steam = lv_line_create(parent);
        fixtures.steam[index] = steam;
        lv_obj_remove_flag(steam, LV_OBJ_FLAG_CLICKABLE);
        lv_line_set_points(steam, curl, sizeof(curl) / sizeof(curl[0]));
        lv_obj_set_pos(steam, 209 + (int)index * 6, 261 - (int)index * 5);
        lv_obj_set_style_line_color(steam, lv_color_hex(0xffe7cb), LV_PART_MAIN);
        lv_obj_set_style_line_width(steam, 2, LV_PART_MAIN);
        lv_obj_set_style_line_rounded(steam, true, LV_PART_MAIN);
        set_visible(steam, false);
    }
    for (unsigned index = 0; index < 2; ++index) {
        const int x = index == 0 ? 624 : 735;
        lv_obj_t *bowl = shape(parent, x, 451, 39, 21, 0, LV_OPA_TRANSP, 0);
        fixtures.bowl[index] = bowl;
        (void)shape(bowl, 2, 11, 36, 9, 0x6f3e21, 89, LV_RADIUS_CIRCLE);
        (void)shape(bowl, 3, 5, 32, 12, 0x9f6640, LV_OPA_COVER, LV_RADIUS_CIRCLE);
        fixtures.rim[index] = shape(bowl, 1, 2, 36, 13, 0xe6c799, LV_OPA_COVER, LV_RADIUS_CIRCLE);
        fixtures.inside[index] = shape(bowl, 4, 4, 30, 8, 0xa88462, LV_OPA_COVER, LV_RADIUS_CIRCLE);
        fixtures.food[index] = shape(bowl, 5, 5, 28, 7, 0xc29c57, LV_OPA_COVER, LV_RADIUS_CIRCLE);
        fixtures.garnish[index] = shape(bowl, 15, 5, 6, 3, 0x758449, LV_OPA_COVER, LV_RADIUS_CIRCLE);
        set_visible(bowl, false);
    }
    fixtures.ingredients[0] = shape(parent, 517, 308, 22, 8, 0xcfa57b, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    fixtures.ingredients[1] = shape(parent, 520, 307, 16, 4, 0xd8a353, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    set_visible(fixtures.ingredients[0], false);
    set_visible(fixtures.ingredients[1], false);
}

static lv_color_t tint(uint32_t original, const lw_v6_room_lighting_t *light)
{
    const unsigned gain = light->lamp_on ? 184u + (unsigned)light->daylight * 71u / 255u
                                          : 111u + (unsigned)light->daylight * 122u / 255u;
    const unsigned r = (original >> 16) * gain / 255u;
    const unsigned g = ((original >> 8) & 255u) * gain / 255u;
    const unsigned b = (original & 255u) * gain / 255u;
    return lv_color_hex((r << 16) | (g << 8) | b);
}

void lw_v6_rooms_fixtures_tick(const lw_v6_room_lighting_t *light)
{
    if (fixtures.panel == NULL || light == NULL) return;
    fixtures.light = *light;
    const lw_v6_kitchen_t *state = kitchen.state;
    const bool valid = lw_v6_kitchen_valid(state);
    const uint32_t effect = !valid ? 0u : (uint32_t)(state->phase | (state->recipe << 3) |
                                         (state->bites[0] << 5) | (state->bites[1] << 7) |
                                         (state->seated << 9));
    const uint32_t key = effect | ((uint32_t)(light->daylight >> 3) << 11) |
                         (light->lamp_on ? (1u << 16) : 0u) | (1u << 17);
    if (fixtures.last_render == key) {
        tray_contact_tick(valid ? state : NULL, false);
        return;
    }
    fixtures.last_render = key;
    const bool heat = valid && state->phase == LW_V6_KITCHEN_HEATING;
    if (table_art.pixels) {
        set_visible(table_art.slot[1].image, false);
        if (!heat) set_visible(table_art.slot[0].image, false);
        else if (fixtures.steam_timer != NULL) meal_steam(fixtures.steam_phase, light);
    } else {
        for (unsigned index = 0; index < 3; ++index) set_visible(fixtures.steam[index], heat);
    }
    if (heat && fixtures.steam_timer == NULL) {
        steam_wave(NULL);
        fixtures.steam_timer = lv_timer_create(steam_wave, 120, NULL);
    }
    if (!heat && fixtures.steam_timer != NULL) {
        lv_timer_delete(fixtures.steam_timer);
        fixtures.steam_timer = NULL;
    }

    const bool prepared = valid && state->phase == LW_V6_KITCHEN_PREPARED;
    const bool served = valid && state->phase == LW_V6_KITCHEN_SERVED;
    const bool soup = valid && state->recipe == LW_V6_KITCHEN_SOUP;
    if (table_art.pixels) {
        if (prepared) meal_draw(false, soup, 0, 0, light);
        if (served) {
            for (unsigned index = 0; index < 2; ++index)
                meal_draw(true, soup, index, state->bites[index], light);
        }
        tray_receive(valid ? state : NULL);
        tray_contact_tick(valid ? state : NULL, true);
    } else {
        for (unsigned index = 0; index < 2; ++index) {
            set_visible(fixtures.ingredients[index], prepared);
            set_visible(fixtures.bowl[index], served);
            if (!served) continue;
            const unsigned remaining = state->bites[index];
            lv_obj_set_style_bg_color(fixtures.rim[index], tint(0xe6c799, light), LV_PART_MAIN);
            lv_obj_set_style_bg_color(fixtures.inside[index], tint(0xa88462, light), LV_PART_MAIN);
            set_visible(fixtures.food[index], remaining != 0);
            set_visible(fixtures.garnish[index], remaining >= 2 && soup);
            if (remaining != 0) {
                const int width = 5 + 7 * (int)remaining;
                lv_obj_set_width(fixtures.food[index], width);
                lv_obj_set_x(fixtures.food[index], (38 - width) / 2);
                lv_obj_set_style_bg_color(fixtures.food[index], tint(soup ? 0xbd743e : 0xd2a952, light), LV_PART_MAIN);
            }
        }
    }
    if (valid && fixtures.menu_active) paint_menu();
}

void lw_v6_rooms_set_kitchen(const lw_v6_kitchen_t *state, lw_v6_room_kitchen_cb_t command, void *user)
{
    kitchen.state = state;
    kitchen.command = command;
    kitchen.user = user;
    fixtures.last_render = 0;
    if (state == NULL && fixtures.menu_active) close_panel(NULL);
    lw_v6_rooms_fixtures_tick(&fixtures.light);
}

void lw_v6_rooms_fixtures_mount(lv_obj_t *props, lv_obj_t *controls)
{
    props_create(props);
    panel_create(controls);
}

void lw_v6_rooms_fixtures_unmount(void)
{
    if (fixtures.steam_timer != NULL) lv_timer_delete(fixtures.steam_timer);
    tray_dispose();
    meal_art_unmount();
    memset(&fixtures, 0, sizeof(fixtures));
}

bool lw_v6_rooms_fixtures_interact(lw_v6_room_target_t target)
{
    if (fixtures.panel == NULL || !lw_v6_kitchen_valid(kitchen.state)) return false;
    if (target != LW_V6_ROOM_FRIDGE && target != LW_V6_ROOM_COUNTER && target != LW_V6_ROOM_STOVE &&
        target != LW_V6_ROOM_TABLE && target != LW_V6_ROOM_SINK) return false;

    if (fixtures.menu_active && fixtures.target == target) {
        close_panel(NULL);
    } else {
        fixtures.target = target;
        fixtures.menu_active = true;
        paint_menu();
        lv_obj_move_foreground(fixtures.panel);
        set_visible(fixtures.panel, true);
    }
    return true;
}

lv_obj_t *lw_v6_rooms_kitchen_button(unsigned slot)
{
    if (slot >= 2 || !fixtures.menu_active || lv_obj_has_flag(fixtures.button[slot], LV_OBJ_FLAG_HIDDEN))
        return NULL;
    return fixtures.button[slot];
}
