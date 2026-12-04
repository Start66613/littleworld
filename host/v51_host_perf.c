/* Measure one repeatable native LVGL input trace. SPDX-License-Identifier: MIT */
#include "v5_host_test.h"
#include "host_display.h"
#include "host_runtime.h"
#include "lw_v5.h"
#include "lw_v51_controls.h"
#include "lw_v51_gift.h"
#include "lw_v51_perf.h"

#include <inttypes.h>
#include <stdio.h>

static lw_v51_perf_t s_observer;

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

int v51_host_perf(const char *out)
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
    bool ok = lw_v51_controls_active();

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

