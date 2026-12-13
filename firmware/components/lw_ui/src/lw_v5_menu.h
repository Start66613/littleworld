/* Lantern shelf · common settings & quick controls. SPDX-License-Identifier: MIT */
#pragma once
#include "lvgl.h"

/* Test after RGB565 truncation, not the design swatch. No translucent text. */
enum {
    MENU_SKY = 0x202b38, MENU_SHEET = 0x283746, MENU_ROW = 0x304252,
    MENU_KEY = 0x405566, MENU_LINE = 0x495d6d, MENU_PRESSED = 0x476177,
    MENU_INK = 0xfff6df, MENU_MUTED = 0xc3d3da, MENU_GOLD = 0xffcf89,
    MENU_SUNSET = 0xf4b56a, MENU_WARM = 0x5e493a, MENU_ALERT = 0xffb29e,
    MENU_SHADOW = 0x0b1521, MENU_OFF = 0x647a89, MENU_ON = 0x428178
};

typedef enum {
    MENU_CLOCK, MENU_HEART, MENU_PHOTOS, MENU_MOON, MENU_SUN, MENU_SPEAKER,
    MENU_FILES, MENU_WEATHER, MENU_CARD, MENU_MORE, MENU_INFO, MENU_EFFECTS,
    MENU_WIND, MENU_MUSIC, MENU_TEMP, MENU_AUTO, MENU_WIFI, MENU_MUTE, MENU_SLEEP,
    MENU_VIEW_CLEAR, MENU_VIEW_CLOUDY, MENU_VIEW_OVERCAST, MENU_VIEW_RAIN,
    MENU_VIEW_STORM, MENU_VIEW_SNOW, MENU_DUSK, MENU_COUNT
} lw_menu_art_t;

extern const lv_image_dsc_t lw_menu_art[MENU_COUNT];

/* The ROM has one logical texel per two panel pixels. LVGL's normal image
 * draw path uses nearest-neighbour 2x, no file I/O or animated transforms.
 * Anchor at the logical top-left: it is also the physical top-left. */
static inline lv_obj_t *lw_menu_icon(lv_obj_t *parent, lw_menu_art_t id, int x, int y)
{
    lv_obj_t *img = lv_image_create(parent);
    lv_image_set_src(img, &lw_menu_art[id]);
    lv_image_set_pivot(img, 0, 0);
    lv_image_set_antialias(img, false);
    lv_image_set_scale(img, 2 * LV_SCALE_NONE);
    lv_obj_set_pos(img, x, y);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return img;
}

static inline void lw_menu_slider_skin(lv_obj_t *slider)
{
    lv_obj_set_style_bg_color(slider, lv_color_hex(MENU_OFF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(slider, lv_color_hex(MENU_SUNSET), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(MENU_INK), LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 7, LV_PART_KNOB);
    lv_obj_set_style_outline_width(slider, 2, LV_PART_KNOB);
    lv_obj_set_style_outline_color(slider, lv_color_hex(MENU_SUNSET), LV_PART_KNOB);
    const lv_style_selector_t held = (lv_style_selector_t)LV_PART_KNOB | (lv_style_selector_t)LV_STATE_PRESSED;
    lv_obj_set_style_outline_color(slider, lv_color_hex(MENU_GOLD), held);
}

static inline void lw_menu_outline(lv_obj_t *obj)
{
    /* An inward outline avoids moving the layout or the hit rectangles. */
    lv_obj_set_style_outline_color(obj, lv_color_hex(MENU_LINE), 0);
    lv_obj_set_style_outline_width(obj, 1, 0);
    lv_obj_set_style_outline_pad(obj, -1, 0);
}
