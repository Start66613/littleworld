/* Actual LVGL work per refresh, including panel flush submission. SPDX-License-Identifier: MIT */
#include "lw_v51_perf.h"

#include <string.h>

static const uint32_t limits[] = {4000, 8000, 12000, 16667, 20000, 25000, 33000, 50000, 100000};

static void frame(lv_event_t *event)
{
    lw_v51_perf_t *observer = lv_event_get_user_data(event);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_REFR_START:
        observer->start_us = observer->clock_us();
        observer->pixels_this_frame = 0;
        observer->rendered = false;
        break;
    case LV_EVENT_RENDER_START:
        observer->rendered = true;
        break;
    case LV_EVENT_FLUSH_START:
        observer->pixels_this_frame += lv_area_get_size(lv_event_get_param(event));
        break;
    case LV_EVENT_REFR_READY:
        if (observer->rendered) {
            const uint32_t elapsed = (uint32_t)(observer->clock_us() - observer->start_us);
            lw_v51_perf_result_t *result = &observer->result;
            unsigned bin = 0;
            while (bin < sizeof(limits) / sizeof(limits[0]) && elapsed > limits[bin]) ++bin;
            ++observer->bins[bin];
            ++result->frames;
            result->total_us += elapsed;
            result->pixels += observer->pixels_this_frame;
            result->over_16ms += elapsed > 16667;
            result->over_25ms += elapsed > 25000;
            result->full_frames += observer->pixels_this_frame >= observer->display_pixels;
            if (elapsed > result->largest_us) result->largest_us = elapsed;
        }
        break;
    default:
        break;
    }
}

void lw_v51_perf_attach(lv_display_t *display, lw_v51_perf_t *observer, uint64_t (*clock_us)(void))
{
    memset(observer, 0, sizeof(*observer));
    observer->display_pixels = (uint32_t)lv_display_get_horizontal_resolution(display) *
                               (uint32_t)lv_display_get_vertical_resolution(display);
    observer->clock_us = clock_us;
    lv_display_add_event_cb(display, frame, LV_EVENT_REFR_START, observer);
    lv_display_add_event_cb(display, frame, LV_EVENT_RENDER_START, observer);
    lv_display_add_event_cb(display, frame, LV_EVENT_FLUSH_START, observer);
    lv_display_add_event_cb(display, frame, LV_EVENT_REFR_READY, observer);
}

lw_v51_perf_result_t lw_v51_perf_take(lw_v51_perf_t *observer)
{
    lw_v51_perf_result_t result = observer->result;
    if (result.frames != 0) {
        unsigned target = result.frames - result.frames / 20;
        unsigned count = 0;
        result.p95_upper_us = result.largest_us;
        for (unsigned i = 0; i < sizeof(limits) / sizeof(limits[0]); ++i) {
            count += observer->bins[i];
            if (count >= target) {
                if (limits[i] < result.p95_upper_us) result.p95_upper_us = limits[i];
                break;
            }
        }
    }
    memset(&observer->result, 0, sizeof(observer->result));
    memset(observer->bins, 0, sizeof(observer->bins));
    return result;
}

