/* SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v6_runtime.h"
bool lw_v6_notes_show(lv_obj_t *parent,const lw_life_t *world,unsigned actor,void (*legacy)(void));
void lw_v6_notes_close(void);
bool lw_v6_notes_visible(void);
bool lw_v6_leaf_show(lv_obj_t *parent,const lw_life_t *world,unsigned actor);
