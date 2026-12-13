/* Local-only A/B graphics overlay. Never include in normal builds.
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdio.h>
int lw_art_prepare(int argc, char **argv);
FILE *lw_art_fopen(const char *path, const char *mode);
#define fopen(path, mode) lw_art_fopen((path), (mode))
