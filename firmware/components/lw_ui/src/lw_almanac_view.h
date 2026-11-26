/* Little World - native LVGL lakeside journal. SPDX-License-Identifier: MIT */
#pragma once

#include "lw_ambience.h"
#include "lw_os.h"
#include "lw/lw_almanac.h"

typedef struct {
    lw_almanac_t journal;
    lw_date_t date;
    lw_day_phase_t phase;
    bool loaded;
    bool collection;
    bool anniversary;
    unsigned trail;
    unsigned history_page;
    lv_obj_t *root;
    lv_obj_t *body;
    lv_obj_t *detail;
    lv_obj_t *history;
    lv_obj_t *history_nav[2];
    lv_obj_t *image;
    lv_obj_t *tabs[2];
    lv_obj_t *choices[LW_ALMANAC_TRAILS];
    lv_obj_t *claim;
    lv_obj_t *clock_label;
} lw_almanac_view_t;

lw_date_t lw_almanac_view_today(void);
void lw_almanac_view_open(lw_almanac_view_t *view, lv_obj_t *parent, lw_day_phase_t phase);
void lw_almanac_view_detach(lw_almanac_view_t *view);
void lw_almanac_view_refresh(lw_almanac_view_t *view, lw_day_phase_t phase);
lv_obj_t *lw_almanac_view_control(const lw_almanac_view_t *view, lw_os_control_t control);
