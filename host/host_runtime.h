/* Simulator runtime services. SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#ifdef _WIN32
#define LW_HOST_PLATFORM "Windows"
#else
#define LW_HOST_PLATFORM "Linux"
#endif

double host_wall_ms(void);
double host_cpu_ms(void);
size_t host_peak_working_set_bytes(void);
bool host_replace_file(const char *source, const char *destination);
bool host_ensure_directory(const char *path);
