/* Workload and latency of rendered LVGL frames. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

typedef struct {
    uint32_t frames, full_frames, largest_us, p95_upper_us, over_16ms, over_25ms;
    uint64_t pixels, total_us;
} lw_v51_perf_result_t;

typedef struct {
    uint64_t (*clock_us)(void);
    uint64_t start_us;
    uint32_t pixels_this_frame, display_pixels;
    bool rendered;
    uint32_t bins[10];
    lw_v51_perf_result_t result;
} lw_v51_perf_t;

/* Attach while the display is idle. The observer must outlive the display. */
void lw_v51_perf_attach(lv_display_t *display, lw_v51_perf_t *observer, uint64_t (*clock_us)(void));
/* Call on the LVGL thread. Active render time excludes refresh cycles with no draw. */
lw_v51_perf_result_t lw_v51_perf_take(lw_v51_perf_t *observer);

