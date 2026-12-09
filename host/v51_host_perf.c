/* Measure one repeatable native LVGL input trace. SPDX-License-Identifier: MIT */
#include "v5_host_test.h"
#include "host_display.h"
#include "host_runtime.h"
#include "lw_v5.h"
#include "lw_v51_controls.h"
#include "lw_v51_courtyard.h"
#include "lw_v52_scene_nav.h"
#include "lw_v51_gift.h"
#include "lw_v51_perf.h"

#include <inttypes.h>
#include <stdio.h>

static lw_v51_perf_t s_observer;

typedef struct {
    uint32_t frames, last_tick, longest_gap;
} slider_trace_t;

enum { DRAG_MS = 1008, DRAG_STEP_MS = 16, SLIDER_Y = 245, SLIDER_SAMPLE_X = 730 };

static uint64_t now_us(void)
{
    return (uint64_t)(host_wall_ms() * 1000.0);
}

static void pointer(int x, int y, bool pressed, unsigned elapsed)
{
    lw_host_pointer_t *touch = lw_host_pointer();
    *touch = (lw_host_pointer_t){.x = x, .y = y, .pressed = pressed};
    v5_host_test_advance(elapsed);
}

static void tap(int x, int y)
{
    pointer(x, y, true, 48);
    pointer(x, y, false, 64);
}

static void slider_flush(lv_event_t *event)
{
    const lv_area_t *area = lv_event_get_param(event);
    if (area->x1 > SLIDER_SAMPLE_X || area->x2 < SLIDER_SAMPLE_X ||
        area->y1 > SLIDER_Y || area->y2 < SLIDER_Y) return;
    slider_trace_t *trace = lv_event_get_user_data(event);
    const uint32_t now = lv_tick_get();
    const uint32_t gap = now - trace->last_tick;
    if (trace->frames != 0 && gap == 0) return; /* Multiple regions, one refresh. */
    if (trace->frames != 0 && gap > trace->longest_gap) trace->longest_gap = gap;
    trace->last_tick = now;
    ++trace->frames;
}

static lw_v51_perf_result_t report(FILE *csv, const char *name, uint64_t start)
{
    const lw_v51_perf_result_t perf = lw_v51_perf_take(&s_observer);
    char row[256];
    snprintf(row, sizeof(row), "%s,%u,%u,%" PRIu64 ",%.2f,%u,%u,%u,%u,%" PRIu64 "\n",
             name, (unsigned)perf.frames, (unsigned)perf.full_frames, perf.pixels,
             perf.frames ? (double)perf.total_us / perf.frames : 0.0,
             (unsigned)perf.p95_upper_us, (unsigned)perf.largest_us,
             (unsigned)perf.over_16ms, (unsigned)perf.over_25ms, now_us() - start);
    fputs(row, stdout);
    fputs(row, csv);
    return perf;
}

typedef struct {
    uint32_t last_tick, frames, pixels, max_pixels;
} pet_trace_t;

static void pet_flush(lv_event_t *event)
{
    const lv_area_t *area = lv_event_get_param(event);
    /* Count updates around the animals on the paving. Ignore individual motes. */
    if (area == NULL || area->x2 < 180 || area->x1 > 900 || area->y2 < 380 || area->y1 > 530) return;
    const uint32_t pixels = lv_area_get_size(area);
    if (pixels < 1000) return;
    pet_trace_t *trace = lv_event_get_user_data(event);
    const uint32_t tick = lv_tick_get();
    if (trace->frames == 0 || tick != trace->last_tick) {
        trace->last_tick = tick;
        ++trace->frames;
        trace->pixels = 0;
    }
    trace->pixels += pixels;
    if (trace->pixels > trace->max_pixels) trace->max_pixels = trace->pixels;
}

static bool courtyard_perf(FILE *csv)
{
    enum { AMBIENT_MS = 45000, PET_UPDATE_LIMIT = 45000 };
    if (lw_v5_control(LW_V5_OPEN_COURTYARD) == NULL) return true;
    tap(LW_SCENE_NAV_X + LW_SCENE_NAV_W / 2, LW_SCENE_NAV_Y + LW_SCENE_NAV_H / 2);
    if (!v5_host_wait_for_courtyard()) return false;
    (void)lw_v51_perf_take(&s_observer);
    const uint64_t idle_start = now_us();
    v5_host_test_advance(1000);
    const lw_v51_perf_result_t idle = report(csv, "courtyard-idle", idle_start);

    const uint64_t heart_start = now_us();
    tap(545, 249);
    v5_host_test_advance(720);
    const lw_v51_perf_result_t heart = report(csv, "courtyard-bench-tap", heart_start);

    tap(965, 245);
    v5_host_test_advance(2200);
    (void)lw_v51_perf_take(&s_observer);
    const uint64_t flight_start = now_us();
    v5_host_test_advance(2000);
    const lw_v51_perf_result_t flight = report(csv, "courtyard-dragon", flight_start);

    for (unsigned wait = 0; wait < 20000 && lw_v51_courtyard_dragon_visible(); wait += 100) {
        v5_host_test_advance(100);
    }
    const bool settled = !lw_v51_courtyard_dragon_visible();
    (void)lw_v51_perf_take(&s_observer);
    lv_display_t *display = lv_display_get_default();
    pet_trace_t pets = {0};
    lv_display_add_event_cb(display, pet_flush, LV_EVENT_FLUSH_START, &pets);
    const uint64_t ambient_start = now_us();
    v5_host_test_advance(AMBIENT_MS);
    const lw_v51_perf_result_t ambient = report(csv, "courtyard-ambient-45s", ambient_start);
    lv_display_remove_event_cb_with_user_data(display, pet_flush, &pets);

    tap(LW_SCENE_NAV_X + LW_SCENE_NAV_W / 2, LW_SCENE_NAV_Y + LW_SCENE_NAV_H / 2);
    v5_host_test_advance(300);
    (void)lw_v51_perf_take(&s_observer);
    printf("Courtyard flyover: %u frames in 2000 simulated ms (%.1f Hz).\n",
           (unsigned)flight.frames, flight.frames / 2.0);
    printf("Courtyard pet area: %u updates in %u simulated ms, at most %u pixels per refresh.\n",
           (unsigned)pets.frames, (unsigned)AMBIENT_MS, (unsigned)pets.max_pixels);
    const bool heart_ok = heart.frames > 0 && heart.full_frames == 0;
    const bool flight_ok = idle.full_frames == 0 && flight.frames >= 100 && flight.full_frames == 0 &&
                           flight.pixels <= (uint64_t)flight.frames * 50000u;
    const bool ambient_ok = settled && ambient.full_frames == 0 && pets.frames >= 12 &&
                            pets.frames <= AMBIENT_MS / 16 && pets.max_pixels <= PET_UPDATE_LIMIT;
    if (!flight_ok) fputs("Courtyard flyover exceeded its local refresh budget.\n", stderr);
    if (!ambient_ok) fputs("Courtyard ambient motion missed its activity or local refresh budget.\n", stderr);
    if (!heart_ok) fputs("Courtyard bench tap missed its local refresh budget.\n", stderr);
    return flight_ok && heart_ok && ambient_ok && lw_v5_page() == LW_V5_HOME;
}

int v51_host_perf(const char *out, const lw_system_t *system)
{
    if (lw_v51_gift_active()) {
        v5_host_test_advance(500);
        tap(935, 51);
    }
    if (lw_v5_page() != LW_V5_HOME || lw_v51_gift_active()) return 1;
    lw_v51_perf_attach(lv_display_get_default(), &s_observer, now_us);
    v5_host_test_clock((lw_date_t){2026, 11, 28}, 10, 27, true);
    v5_host_test_advance(1200);
    (void)lw_v51_perf_take(&s_observer);

    char path[768];
    int length = snprintf(path, sizeof(path), "%s/performance.csv", out);
    if (length < 0 || length >= (int)sizeof(path)) return 1;
    FILE *csv = fopen(path, "w");
    if (csv == NULL) return 1;
    static const char header[] =
        "scenario,frames,full_frames,flushed_pixels,mean_us,p95_upper_us,max_us,over_16ms,over_25ms,elapsed_host_us\n";
    fputs(header, stdout);
    fputs(header, csv);
    uint64_t start = now_us();
    v5_host_test_advance(5000);
    const lw_v51_perf_result_t idle = report(csv, "desktop-idle-5s", start);

    start = now_us();
    tap(516, 325);
    v5_host_test_advance(1900);
    report(csv, "couple-wave", start);
    const bool courtyard_ok = courtyard_perf(csv);

    start = now_us();
    pointer(510, 586, true, 40);
    for (int i = 1; i <= 8; ++i) pointer(510, 586 - i * 14, true, 18);
    pointer(510, 474, false, 100);
    v5_host_test_advance(300);
    report(csv, "dock-open", start);
    tap(155, 500);
    v5_host_test_advance(300);
    (void)lw_v51_perf_take(&s_observer);

    start = now_us();
    tap(978, 20);
    v5_host_test_advance(350);
    const lw_v51_perf_result_t controls = report(csv, "controls-open", start);
    bool ok = lw_v51_controls_active() && courtyard_ok;

    if (ok) {
        lv_display_t *display = lv_display_get_default();
        slider_trace_t slider = {0};
        pointer(594, SLIDER_Y, true, 64);
        (void)lw_v51_perf_take(&s_observer);
        /* The sampled point is on the brightness track, outside room sprite
         * and dust damage. Count only refreshes that reach this control. */
        lv_display_add_event_cb(display, slider_flush, LV_EVENT_FLUSH_START, &slider);
        unsigned slider_changes = 0;
        unsigned last_value = system->prefs.brightness;
        start = now_us();
        for (unsigned t = DRAG_STEP_MS; t <= DRAG_MS; t += DRAG_STEP_MS) {
            pointer(594 + (int)(t / 4), SLIDER_Y, true, DRAG_STEP_MS);
            const unsigned value = system->prefs.brightness;
            if (value != last_value) ++slider_changes;
            last_value = value;
        }
        const lw_v51_perf_result_t drag = report(csv, "controls-brightness-drag", start);
        lv_display_remove_event_cb_with_user_data(display, slider_flush, &slider);
        printf("Brightness drag: %u control frames in %u simulated ms (%.1f Hz), %u value changes, max gap %u ms.\n",
               (unsigned)slider.frames, DRAG_MS, (double)slider.frames * 1000 / DRAG_MS,
               slider_changes, (unsigned)slider.longest_gap);
        if (slider.frames * 1000u < DRAG_MS * 50u || slider_changes * 1000u < DRAG_MS * 50u ||
            slider.longest_gap > 2 * DRAG_STEP_MS || drag.full_frames != 0) {
            fputs("The brightness slider missed its active refresh or redraw budget.\n", stderr);
            ok = false;
        }
        pointer(594 + DRAG_MS / 4, SLIDER_Y, false, 64);
        (void)lw_v51_perf_take(&s_observer);
    }

    start = now_us();
    tap(511, 165);
    v5_host_test_advance(1000);
    report(csv, "wifi-open-and-scan", start);
    ok = ok && lw_v51_controls_wifi_active();
    tap(916, 90);
    v5_host_test_advance(300);
    (void)lw_v51_perf_take(&s_observer);

    start = now_us();
    lw_v5_show(LW_V5_ALBUM);
    v5_host_test_advance(400);
    report(csv, "album-open", start);
    ok = ok && lw_v5_page() == LW_V5_ALBUM;
    lw_v5_show(LW_V5_FULLSCREEN);
    v5_host_test_advance(250);
    (void)lw_v51_perf_take(&s_observer);

    start = now_us();
    tap(540, 286);
    v5_host_test_advance(250);
    const lw_v51_perf_result_t footer = report(csv, "album-footer-open", start);
    if (lv_display_get_render_mode(lv_display_get_default()) == LV_DISPLAY_RENDER_MODE_DIRECT) {
        /* Pixel workloads are deterministic unlike wall-clock timings on a
         * shared CI runner. Allow room art and glyph differences some margin. */
        if (idle.full_frames != 0 || idle.pixels > 5800000 ||
            controls.full_frames > 1 || controls.pixels > 1350000 || footer.full_frames != 0) {
            fputs("Room, control center or album footer exceeded its redraw budget.\n", stderr);
            ok = false;
        }
    }
    const bool saved = !ferror(csv);
    return fclose(csv) == 0 && saved && ok && idle.frames && footer.frames &&
           lw_v5_page() == LW_V5_FULLSCREEN ? 0 : 1;
}

