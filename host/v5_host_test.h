/* Native LVGL pointer and screenshot acceptance. SPDX-License-Identifier: MIT */
#pragma once
#include "lw_weather.h"
#include "lw_device_persist.h"

void v5_host_test_backup_result(lw_persist_result_t result);
void v5_host_test_backup_next(lw_persist_result_t result);
unsigned v5_host_test_backup_requests(void);
void v5_host_test_weather(lw_weather_snapshot_t value);

#include "lw/lw_time.h"
#include "lw_system.h"
#include <stdbool.h>

int v52_host_weather_test(const char *root, const char *out);
int v51_host_perf(const char *out, const lw_system_t *system);
int v51_host_test(const char *root, const char *out, lw_system_t *system);
int v5_host_test(const char *root, const char *out, bool render_only);
void v5_host_test_clock(lw_date_t date, unsigned hour, unsigned minute, bool trusted);
void v5_host_test_advance(unsigned elapsed);
unsigned v5_host_test_chimes(void);
bool v5_host_restart(const char *root);
bool v5_host_wait_for_courtyard(void);

bool v5_host_enter_resident_room(void);
