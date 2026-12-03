/* Measure one repeatable native LVGL input trace. SPDX-License-Identifier: MIT */
#include "v5_host_test.h"
#include "host_display.h"
#include "host_runtime.h"
#include "lw_v5.h"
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

static lw_v51_perf_result_t report(const char *name, uint64_t start)
{
    const lw_v51_perf_result_t perf = lw_v51_perf_take(&s_observer);
    printf("%s,%u,%u,%" PRIu64 ",%.2f,%u,%u,%u,%u,%" PRIu64 "\n",
           name, (unsigned)perf.frames, (unsigned)perf.full_frames, perf.pixels,
           perf.frames ? (double)perf.total_us / perf.frames : 0.0,
           (unsigned)perf.p95_upper_us, (unsigned)perf.largest_us,
           (unsigned)perf.over_16ms, (unsigned)perf.over_25ms, now_us() - start);
    return perf;
}

int v51_host_perf(void)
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

    puts("scenario,frames,full_frames,flushed_pixels,mean_us,p95_upper_us,max_us,over_16ms,over_25ms,elapsed_host_us");
    uint64_t start = now_us();
    v5_host_test_advance(5000);
    const lw_v51_perf_result_t idle = report("desktop-idle-5s", start);

    start = now_us();
    tap(516, 325);
    v5_host_test_advance(1900);
    report("couple-wave", start);

    start = now_us();
    pointer(510, 586, true, 40);
    for (int i = 1; i <= 8; ++i) pointer(510, 586 - i * 14, true, 18);
    pointer(510, 474, false, 100);
    v5_host_test_advance(300);
    report("dock-open", start);
    tap(155, 500);
    v5_host_test_advance(300);
    (void)lw_v51_perf_take(&s_observer);

    start = now_us();
    tap(978, 20);
    v5_host_test_advance(350);
    report("controls-open", start);
    tap(916, 90);
    v5_host_test_advance(300);
    (void)lw_v51_perf_take(&s_observer);

    start = now_us();
    lw_v5_show(LW_V5_ALBUM);
    v5_host_test_advance(400);
    report("album-open", start);
    if (lw_v5_page() != LW_V5_ALBUM || idle.frames == 0) return 1;
    lw_v5_show(LW_V5_FULLSCREEN);
    v5_host_test_advance(250);
    (void)lw_v51_perf_take(&s_observer);

    start = now_us();
    tap(540, 286);
    v5_host_test_advance(250);
    const lw_v51_perf_result_t footer = report("album-footer-open", start);
    if (lv_display_get_render_mode(lv_display_get_default()) == LV_DISPLAY_RENDER_MODE_DIRECT) {
        if (idle.full_frames != 0 || footer.frames == 0) return 1;
    }
    return lw_v5_page() == LW_V5_FULLSCREEN ? 0 : 1;
}

