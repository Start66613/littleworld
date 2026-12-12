/* Persistent pixel buffers, disposable LVGL nodes. SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v6_runtime.h"
bool lw_v6_cast_init(lw_life_t *world,lw_life_metrics_t *metrics);
void lw_v6_cast_bind(lv_obj_t *plane,lv_obj_t *rear,lv_obj_t *overlay);
void lw_v6_cast_render(void);
void lw_v6_cast_unbind(void);
void lw_v6_cast_close(void);
lv_obj_t *lw_v6_layer(lv_obj_t *parent);
lv_obj_t *lw_v6_paper(lv_obj_t *parent,int x,int y,int w,int h,uint32_t color,int radius);
lv_obj_t *lw_v6_caption(lv_obj_t *parent,int x,int y,int w,const char *s,uint32_t color);
