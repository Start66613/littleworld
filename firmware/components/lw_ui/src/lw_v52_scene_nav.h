/* The room and courtyard share one visible, tangible scene exit. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"
#include "lw_v51_motion.h"
#include "lw_v52_thresholds.inc"

LV_FONT_DECLARE(lw_font_device_18);

enum { LW_SCENE_NAV_X = 32, LW_SCENE_NAV_Y = 530, LW_SCENE_NAV_W = 140, LW_SCENE_NAV_H = 50 };

static inline lv_obj_t *lw_scene_nav_create(lv_obj_t *parent, bool returning, lv_event_cb_t click)
{
    lv_obj_t *button = lv_obj_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_set_pos(button, LW_SCENE_NAV_X, LW_SCENE_NAV_Y);
    lv_obj_set_size(button, LW_SCENE_NAV_W, LW_SCENE_NAV_H);

    /* A lit doorway set into a quiet slate sign. Keep its silhouette
     * stationary; only the existing arrow and caption dip on press. */
    lv_obj_set_style_bg_color(button, lv_color_hex(0x283746), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(button, 11, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(0xd9ad7d), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_opa(button, LV_OPA_80, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x425e71), LV_STATE_PRESSED);
    lv_obj_set_style_border_opa(button, LV_OPA_COVER, LV_STATE_PRESSED);

    lv_obj_t *threshold = lv_image_create(button);
    lv_obj_remove_flag(threshold, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_image_set_src(threshold, returning ? &lw_threshold_home : &lw_threshold_garden);
    lv_image_set_pivot(threshold, 0, 0);
    lv_image_set_antialias(threshold, false);
    /* Native-size art keeps narrow, partially clipped rain/snow redraws phase-stable. */
    lv_obj_set_pos(threshold, 9, 4);

    static const lv_point_precise_t right[] = {{2, 8}, {15, 8}, {10, 3}, {15, 8}, {10, 13}};
    static const lv_point_precise_t left[] = {{15, 8}, {2, 8}, {7, 3}, {2, 8}, {7, 13}};
    lv_obj_t *arrow = lv_line_create(button);
    lv_obj_remove_flag(arrow, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_line_set_points(arrow, returning ? left : right, 5);
    lv_obj_set_pos(arrow, 17, 16);
    lv_obj_set_style_line_width(arrow, 2, 0);
    lv_obj_set_style_line_rounded(arrow, true, 0);
    lv_obj_set_style_line_color(arrow, lv_color_hex(0xffd28b), 0);

    lv_obj_t *caption = lv_label_create(button);
    lv_obj_remove_flag(caption, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_font(caption, &lw_font_device_18, 0);
    lv_obj_set_style_text_color(caption, lv_color_hex(0xfff5df), 0);
    lv_label_set_text(caption, returning ? "返回小家" : "去庭院");
    /* Keep the original left anchor. Local centering leaves air between
     * the door posts and either the three- or four-character label. */
    lv_obj_set_width(caption, 86);
    lv_obj_set_style_text_align(caption, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(caption, LV_ALIGN_LEFT_MID, 42, 0);
    lw_v51_motion_press(button);
    lv_obj_add_event_cb(button, click, LV_EVENT_CLICKED, NULL);
    return button;
}
