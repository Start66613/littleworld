/* SPDX-License-Identifier: MIT */
#include "lw_ui_clock.h"

#include <string.h>

#include "lvgl.h"

/* The clock is owned by the boot layer and lives for the whole session, so a
 * bare pointer is enough. It is written once at boot, before the UI task can
 * read it, and never reassigned afterwards - which is why no lock is needed. */
static const lw_day_t *s_day;
static lw_ui_clock_setter_t s_setter;
static lw_ui_clock_now_t s_now;

void lw_ui_clock_attach(const lw_day_t *day)
{
    s_day = day;
    if (day == NULL) {
        lw_ui_clock_attach_editor(NULL, NULL);
    }
}

void lw_ui_clock_attach_editor(lw_ui_clock_setter_t setter, lw_ui_clock_now_t now)
{
    s_setter = setter;
    s_now = now;
}

bool lw_ui_clock_can_set_manual(void)
{
    return s_day != NULL && s_setter != NULL;
}

bool lw_ui_clock_set_manual(lw_date_t date, unsigned hour, unsigned minute)
{
    return lw_ui_clock_can_set_manual() && lw_date_valid(date) &&
           hour < 24 && minute < 60 && s_setter(date, hour, minute);
}

bool lw_ui_clock_read(lw_ui_clock_t *out)
{
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (s_day == NULL) {
        return false;
    }
    /* Read with the same uptime counter that the clock's owner used to
     * timestamp its latest sync. The adapter can start LVGL ticks later. */
    uint32_t now_ms = s_now != NULL ? s_now() : lv_tick_get();
    int year = 0;
    int month = 0;
    int day_of_month = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    if (!lw_day_clock(s_day, now_ms, &year, &month, &day_of_month, &hour, &minute, &second)) {
        return false;
    }
    out->year = year;
    out->month = (unsigned)month;
    out->day = (unsigned)day_of_month;
    out->hour = (unsigned)hour;
    out->minute = (unsigned)minute;
    out->second = (unsigned)second;
    out->source = s_day->source;
    out->trusted = s_day->trusted;
    out->stale = s_day->stale;
    out->manual = s_day->source == LW_DAY_SOURCE_MANUAL;
    out->phase = s_day->phase;
    out->theme = lw_day_theme(s_day->phase);
    out->until_next_s = lw_day_until_next(s_day, now_ms);
    out->needs_qualifier = lw_day_needs_qualifier(s_day);
    return true;
}
