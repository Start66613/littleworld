/* Desktop reminder schedule and save format. SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lw/lw_time.h"

#define LW_V5_REMINDER_MAX 16u
#define LW_V5_REMINDER_TITLE_BYTES 96u
#define LW_V5_REMINDER_NONE UINT32_MAX
#define LW_V5_REMINDER_GRACE_MINUTES 15u
#define LW_V5_REMINDER_SNOOZE_MINUTES 5u

typedef struct {
    char title[LW_V5_REMINDER_TITLE_BYTES];
    uint32_t starts_at;
    bool daily;
    bool undated;
} lw_v5_reminder_spec_t;

typedef struct {
    lw_v5_reminder_spec_t spec;
    uint32_t id;
    uint32_t handled_at;
    uint32_t snoozed_until;
    uint32_t alert_at;
    unsigned snooze_second;
    bool alert_snoozed;
} lw_v5_reminder_t;

typedef struct {
    lw_v5_reminder_t items[LW_V5_REMINDER_MAX];
    unsigned count;
    uint32_t now;
    unsigned now_second;
    uint32_t generation;
    uint32_t next_id;
    unsigned slot;
    bool stored;
    bool writable;
} lw_v5_reminders_t;

/* Civil minutes keep daily alarms tied to local wall-clock time. Pass NONE
 * to poll when a REAL or MANUAL clock is unavailable. */
uint32_t lw_v5_reminder_minute(lw_date_t date, unsigned hour, unsigned minute);
bool lw_v5_reminder_split(uint32_t at, lw_date_t *date, unsigned *hour, unsigned *minute);

void lw_v5_reminders_load(lw_v5_reminders_t *model);
bool lw_v5_reminders_seed(lw_v5_reminders_t *model, const lw_v5_reminder_spec_t *specs, unsigned count);
bool lw_v5_reminders_save(lw_v5_reminders_t *model, uint32_t id, const lw_v5_reminder_spec_t *spec);
bool lw_v5_reminders_remove(lw_v5_reminders_t *model, uint32_t id);
void lw_v5_reminders_poll(lw_v5_reminders_t *model, uint32_t now, unsigned second);
const lw_v5_reminder_t *lw_v5_reminders_active(const lw_v5_reminders_t *model);
const lw_v5_reminder_t *lw_v5_reminders_next(const lw_v5_reminders_t *model, uint32_t *at);
bool lw_v5_reminders_resolve(lw_v5_reminders_t *model, uint32_t id, bool snooze);
bool lw_v5_reminder_pending(const lw_v5_reminders_t *model, const lw_v5_reminder_t *item, uint32_t *at);
bool lw_v5_reminders_complete(lw_v5_reminders_t *model, uint32_t id);
