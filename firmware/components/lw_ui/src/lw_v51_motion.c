/* Short, object-local transitions for Our Little Home. SPDX-License-Identifier: MIT */
#include "lw_v51_motion.h"

static void move_x(void *object, int32_t offset)
{
    lv_obj_set_style_translate_x(object, offset, 0);
}

static void move_y(void *object, int32_t offset)
{
    lv_obj_set_style_translate_y(object, offset, 0);
}

void lw_v51_motion_enter(lv_obj_t *object, lw_v51_motion_axis_t axis,
                         int32_t offset, uint32_t duration_ms)
{
    if (object == NULL) return;
    const lv_anim_exec_xcb_t move = axis == LW_V51_MOTION_X ? move_x : move_y;
    lv_anim_delete(object, move);
    if (offset != 0 && duration_ms != 0) {
        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, object);
        lv_anim_set_exec_cb(&anim, move);
        lv_anim_set_values(&anim, offset, 0);
        lv_anim_set_duration(&anim, duration_ms);
        lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
        if (lv_anim_start(&anim) != NULL) return;
    }
    move(object, 0);
}

void lw_v51_motion_press(lv_obj_t *button)
{
    /* Translucency on a container creates an offscreen layer for its
     * contents. Only transition the button's own background. */
    static const lv_style_prop_t properties[] = {LV_STYLE_BG_COLOR, LV_STYLE_BG_OPA, 0};
    static lv_style_transition_dsc_t press;
    if (press.props == NULL) {
        lv_style_transition_dsc_init(&press, properties, lv_anim_path_ease_out, 75, 0, NULL);
    }
    lv_obj_set_style_transition(button, &press, LV_PART_MAIN);
}
