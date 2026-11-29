/* Reminder presentation for Little World Anniversary Edition. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"
#include "lw_v5_reminders.h"

void lw_v5_reminders_start(lv_obj_t *root);
void lw_v5_reminders_stop(void);
void lw_v5_reminders_open(void);
void lw_v5_reminders_open_new(void);

typedef struct {
    uint32_t id;
    char title[LW_V5_REMINDER_TITLE_BYTES];
    char time[16];
} lw_v5_reminder_room_row_t;

/* Upcoming timed reminders first, followed by the most recently added todos.
 * The time string is empty for an undated item. */
unsigned lw_v5_reminders_room(lw_v5_reminder_room_row_t *rows, unsigned capacity);
bool lw_v5_reminders_room_complete(uint32_t id);
bool lw_v5_reminders_summary(char *buffer, size_t capacity);
void lw_v5_reminders_set_chime(void (*callback)(void));
