/* Reminder presentation for Little World Anniversary Edition. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

void lw_v5_reminders_start(lv_obj_t *root);
void lw_v5_reminders_stop(void);
void lw_v5_reminders_open(void);
bool lw_v5_reminders_summary(char *buffer, size_t capacity);
void lw_v5_reminders_set_chime(void (*callback)(void));
