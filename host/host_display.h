/* LVGL framebuffer, pointer input, screenshots and window entry. SPDX-License-Identifier: MIT */
#pragma once

#include <stdint.h>

#include "lvgl.h"

#define LW_HOST_WIDTH  1024
#define LW_HOST_HEIGHT 600

/* Hard ceiling on how long the interactive window may stay up. A frozen
 * simulator window cannot be closed by clicking X, and one that was started by
 * a script has no console to press Ctrl+C in either, so the loop has to be able
 * to end by itself. Long enough for any human demo, short enough that a stray
 * instance never has to be cleaned up by rebooting the machine. */
#define LW_HOST_WINDOW_MAX_SECONDS 1800

typedef struct {
    int x;
    int y;
    int pressed;
} lw_host_pointer_t;

/** Create the LVGL display (1024x600, full-frame buffer) and the pointer indev. */
lv_display_t *lw_host_display_init(void);

/** Pointer state that the indev read callback samples. */
lw_host_pointer_t *lw_host_pointer(void);

/** Copy the current LVGL frame into a BMP file. Returns 0 on success. */
int lw_host_screenshot_bmp(const char *path);

/** Open the 1024x600 window and run until it is closed. Returns the process exit code. */
int lw_host_run_window(void);

#ifdef _WIN32
/** Present the affected area of the RGB565 framebuffer in the Win32 window. */
void lw_host_window_present(const lv_area_t *area, const uint16_t *pixels);
#endif
