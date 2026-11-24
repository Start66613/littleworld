/* Little World - boot-time wiring of the effective clock (lw_day) to the rest
 * of the system.
 *
 * The board has no battery-backed RTC. The SNTP service can set the effective
 * clock after a successful sync. When offline, the user can enter local time
 * for this boot. Until a time is available, the UI labels the rehearsal clock
 * as a demo. The last network estimate is marked stale when the link drops.
 *
 * lw_day (lw_engine, host tested) is the ONE place that decides which of them is
 * in effect, what the day phase is and which theme follows. This file is the
 * only glue: it feeds the service state in and answers the platform hook out.
 *
 * Threading: lw_time_boot_update() is called from the LVGL task (the same timer
 * that publishes capabilities), and lw_time_boot_get_tm() is called from the
 * same task through lw_platform, so no lock is needed and no reader can observe
 * a half-applied update.
 *
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#include "lw_day.h"
#include "lw_services.h"
#include "lw/lw_time.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialise to the demo clock. Call once, before the UI starts. */
void lw_time_boot_init(void);

/* Running uptime counter for both the clock anchor and its readers. */
uint32_t lw_time_boot_now_ms(void);

/* Apply the service snapshot. Idempotent: calling it with the same state every
 * second must not reset the phase or the hysteresis timer. */
void lw_time_boot_update(const lw_net_status_t *status, uint32_t now_ms);

/* The platform wall-clock hook. Returns false unless the effective source is
 * trusted (REAL or MANUAL); the caller then shows the demo clock. */
bool lw_time_boot_get_tm(struct tm *out);

/* Apply local fields for this boot when the device has no trusted sync. */
bool lw_time_boot_set_manual(lw_date_t date, unsigned hour, unsigned minute);

/* Read-only view for the UI and the console. */
const lw_day_t *lw_time_boot_day(void);

/* One-line human report: source, clock, phase, theme, next boundary. */
const char *lw_time_boot_report(void);

/* Short single-line form for the diagnostics snapshot: "19:30 demo, not
 * trusted, night, theme 1". Shares the state with lw_time_boot_report() but
 * does not touch its buffer, so a console command and the diagnostics can call
 * it in either order. */
void lw_time_boot_line(char *out, size_t len);

#ifdef __cplusplus
}
#endif
