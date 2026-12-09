/* Short, object-local transitions for Our Little Home. SPDX-License-Identifier: MIT */
#include "lw_v51_motion.h"

static void move_x(void *object, int32_t offset)
{
    if (lv_obj_get_style_translate_x(object, 0) != offset) lv_obj_set_style_translate_x(object, offset, 0);
}

static void move_y(void *object, int32_t offset)
{
    if (lv_obj_get_style_translate_y(object, 0) != offset) lv_obj_set_style_translate_y(object, offset, 0);
}

/* Time-normalized profiles sampled at equal fractions. Integer interpolation
 * keeps the endpoint deterministic at any LVGL refresh rate. The press has
 * one visible pixel of overtravel; large sheets get a much smaller ratio. */
static int32_t settle_value(const lv_anim_t *anim, const uint16_t *samples, unsigned count)
{
    if (anim->act_time <= 0) return anim->start_value;
    if (anim->act_time >= anim->duration) return anim->end_value;
    const uint32_t step = (uint32_t)anim->act_time * (count - 1u) * 256u / (uint32_t)anim->duration;
    const unsigned i = step / 256u, f = step % 256u;
    const int32_t weight = (int32_t)((samples[i] * (256u - f) + samples[i + 1] * f + 128u) / 256u);
    const int32_t p = (anim->end_value - anim->start_value) * weight;
    return anim->start_value + (p + (p < 0 ? -512 : 512)) / 1024;
}

static int32_t sheet_settle(const lv_anim_t *anim)
{
    static const uint16_t samples[] = {0, 375, 672, 872, 1011, 1075, 1070, 1048, 1032, 1024};
    return settle_value(anim, samples, sizeof(samples) / sizeof(samples[0]));
}

static int32_t tap_settle(const lv_anim_t *anim)
{
    static const uint16_t samples[] = {0, 500, 920, 1220, 1270, 1160, 1040, 1024};
    return settle_value(anim, samples, sizeof(samples) / sizeof(samples[0]));
}

static void slide(lv_obj_t *object, lv_anim_exec_xcb_t apply, int32_t from, int32_t to,
                  uint32_t ms, lv_anim_path_cb_t path, lv_anim_completed_cb_t completed)
{
    lv_anim_delete(object, apply);
    apply(object, from);
    if (from != to && ms != 0) {
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, object);
        lv_anim_set_exec_cb(&anim, apply);
        lv_anim_set_values(&anim, from, to);
        lv_anim_set_duration(&anim, ms);
        lv_anim_set_path_cb(&anim, path);
        lv_anim_set_completed_cb(&anim, completed);
        if (lv_anim_start(&anim) != NULL) return;
    }
    if (from != to) apply(object, to);
    if (completed != NULL) {
        lv_anim_t finished;
        lv_anim_init(&finished);
        lv_anim_set_var(&finished, object);
        completed(&finished);
    }
}

void lw_v51_motion_enter(lv_obj_t *object, lw_v51_motion_axis_t axis,
                         int32_t offset, uint32_t duration_ms)
{
    if (!object) return;
    slide(object, axis == LW_V51_MOTION_X ? move_x : move_y, offset, 0, duration_ms,
          lv_anim_path_ease_out, NULL);
}

static void grow_width(void *object, int32_t width)
{
    if (width < 0) width = 0;
    lv_obj_set_width(object, width);
}

void lw_v51_motion_grow(lv_obj_t *object, int32_t to_width, uint32_t duration_ms)
{
    if (object == NULL) return;
    lv_anim_delete(object, grow_width);
    if (to_width <= 0 || duration_ms == 0) {
        grow_width(object, to_width);
        return;
    }
    /* A rule one pixel tall costs its own growing band per step - a few
     * thousand pixels - so a whole page can be "drawn" for the price of a
     * heading. Containers cannot be animated this way without dragging every
     * child through a relayout. */
    lv_obj_set_width(object, 0);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, object);
    lv_anim_set_exec_cb(&anim, grow_width);
    lv_anim_set_values(&anim, 0, to_width);
    lv_anim_set_duration(&anim, duration_ms);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    if (lv_anim_start(&anim) == NULL) grow_width(object, to_width);
}

static bool tactile_child(lv_obj_t *object)
{
    return lv_obj_check_type(object, &lv_label_class) || lv_obj_check_type(object, &lv_line_class);
}

static void press_offset(void *object, int32_t value)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); ++i) {
        lv_obj_t *child = lv_obj_get_child(object, (int32_t)i);
        if (tactile_child(child)) move_y(child, value);
    }
}

static void tactile_event(lv_event_t *event)
{
    lv_obj_t *button = lv_event_get_current_target_obj(event);
    if (lv_event_get_target_obj(event) != button) return;
    const bool down = lv_event_get_code(event) == LV_EVENT_PRESSED && !lv_obj_has_state(button, LV_STATE_DISABLED);
    for (uint32_t i = 0; i < lv_obj_get_child_count(button); ++i) {
        lv_obj_t *child = lv_obj_get_child(button, (int32_t)i);
        if (!tactile_child(child)) continue;
        /* The label and icon dip, the real control and its hit box don't move. */
        slide(button, press_offset, lv_obj_get_style_translate_y(child, 0), down ? 3 : 0,
              down ? 42 : 148, down ? lv_anim_path_ease_out : tap_settle, NULL);
        break;
    }
}

void lw_v51_motion_press(lv_obj_t *button)
{
    /* Only blend the button's own background, never the entire object tree. */
    static const lv_style_prop_t properties[] = {LV_STYLE_BG_COLOR, LV_STYLE_BG_OPA, 0};
    static lv_style_transition_dsc_t press;
    if (press.props == NULL) {
        lv_style_transition_dsc_init(&press, properties, lv_anim_path_ease_out, 75, 0, NULL);
    }
    lv_obj_set_style_transition(button, &press, LV_PART_MAIN);
    lv_obj_add_event_cb(button, tactile_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(button, tactile_event, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(button, tactile_event, LV_EVENT_PRESS_LOST, NULL);
}

static int32_t clamp_travel(int32_t delta, int32_t bound)
{
    return delta < -bound ? -bound : delta > bound ? bound : delta;
}

lv_point_t lw_v51_motion_origin(lv_obj_t *panel, lv_obj_t *trigger, lv_point_t fallback)
{
    if (!panel || !trigger) return fallback;
    lv_obj_update_layout(panel);
    lv_area_t destination, source;
    lv_obj_get_coords(panel, &destination);
    lv_obj_get_coords(trigger, &source);
    lv_point_t from = {
        .x = clamp_travel((source.x1 + source.x2 - destination.x1 - destination.x2) / 20, 23),
        .y = clamp_travel((source.y1 + source.y2 - destination.y1 - destination.y2) / 14, 27),
    };
    return from.x == 0 && from.y == 0 ? fallback : from;
}

void lw_v51_motion_sheet_open(lv_obj_t *panel, lv_point_t from)
{
    if (!panel) return;
    /* Translate native pixels. No scaling, opacity layer, blur or recapture
     * of the scene under the panel. Keep the scrim fixed while it travels. */
    slide(panel, move_x, from.x, 0, 188, sheet_settle, NULL);
    slide(panel, move_y, from.y, 0, 188, sheet_settle, NULL);
}

static void block_hit_tree(lv_obj_t *object)
{
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); ++i)
        block_hit_tree(lv_obj_get_child(object, (int32_t)i));
}

static void delete_overlay(lv_anim_t *anim)
{
    lv_obj_delete(anim->var);
}

void lw_v51_motion_sheet_close(lv_obj_t *overlay, lv_obj_t *panel, lv_point_t toward)
{
    if (!overlay || !panel) return;
    /* The exiting copy cannot save, focus or intercept touches. Navigation
     * may delete its owner during the animation; LVGL then cancels both. */
    block_hit_tree(overlay);
    slide(panel, move_x, lv_obj_get_style_translate_x(panel, 0), toward.x, 123,
          lv_anim_path_ease_in, NULL);
    slide(panel, move_y, lv_obj_get_style_translate_y(panel, 0), toward.y, 123,
          lv_anim_path_ease_in, NULL);
    lv_anim_t retire;
    lv_anim_init(&retire);
    lv_anim_set_var(&retire, overlay);
    lv_anim_set_delay(&retire, 125);
    lv_anim_set_duration(&retire, 1);
    lv_anim_set_completed_cb(&retire, delete_overlay);
    if (!lv_anim_start(&retire)) lv_obj_delete(overlay);
}

static void hide_strip(lv_anim_t *anim)
{
    lv_obj_add_flag(anim->var, LV_OBJ_FLAG_HIDDEN);
}

void lw_v51_motion_strip(lv_obj_t *strip, bool open, int32_t offset)
{
    if (!strip) return;
    if (open) {
        const bool hidden = lv_obj_has_flag(strip, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(strip, LV_OBJ_FLAG_HIDDEN);
        slide(strip, move_y, hidden ? offset : lv_obj_get_style_translate_y(strip, 0), 0,
              172, sheet_settle, NULL);
    } else {
        slide(strip, move_y, lv_obj_get_style_translate_y(strip, 0), offset,
              118, lv_anim_path_ease_in, hide_strip);
    }
}

void lw_v51_motion_strip_track(lv_obj_t *strip, int32_t offset)
{
    if (!strip) return;
    lv_anim_delete(strip, move_y);
    move_y(strip, offset);
    lv_obj_remove_flag(strip, LV_OBJ_FLAG_HIDDEN);
}
