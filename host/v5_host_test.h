/* Native LVGL pointer and screenshot acceptance. SPDX-License-Identifier: MIT */
#pragma once

#include "lw/lw_time.h"
#include <stdbool.h>

int v5_host_test(const char *root, const char *out, bool render_only);
void v5_host_test_clock(lw_date_t date, unsigned hour, unsigned minute, bool trusted);
void v5_host_test_advance(unsigned elapsed);
unsigned v5_host_test_chimes(void);
bool v5_host_restart(const char *root);
