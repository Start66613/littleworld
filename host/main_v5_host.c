#include "lw_weather.h"
/* Native LVGL Anniversary Edition simulator. SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "host_display.h"
#include "host_runtime.h"
#include "lw/lw_platform.h"
#include "lw_content.h"
#include "lw_ui_clock.h"
#include "lw_v5.h"
#include "lw_v51_room.h"
#include "lw_v5_reminders_ui.h"
#include "v5_host_test.h"

void host_platform_init(const char *isolated_path);
const char *host_platform_dir(void);

static lw_day_t s_day;
static lw_system_t s_system;
static uint32_t s_test_tick;
static unsigned s_chimes;
static bool s_test, s_perf_trace;
static bool s_home_mode, s_had_prefs;
/* No network weather requests leave the native simulator. Tests inject the
 * same snapshots the ESP worker would publish. */
static bool s_weather_enabled, s_wifi_backup;
static lw_weather_snapshot_t s_weather;
void lw_weather_set_enabled(bool value) { s_weather_enabled = value; }
bool lw_weather_is_enabled(void) { return s_weather_enabled; }
void lw_weather_get(lw_weather_snapshot_t *out)
{
    if (out != NULL) *out = s_test && s_weather_enabled ? s_weather : (lw_weather_snapshot_t){0};
}

void v5_host_test_weather(lw_weather_snapshot_t value) { s_weather = value; }

static lw_persist_status_t mock_persist_status(void)
{
    return (lw_persist_status_t){.wifi_backup_enabled = s_wifi_backup,
        .wifi_nvs = LW_PERSIST_OK, .wifi_tf = s_wifi_backup ? LW_PERSIST_OK : LW_PERSIST_OFF};
}
static lw_persist_result_t s_mock_backup_override, s_mock_backup_next;
static unsigned s_mock_backup_requests;
unsigned v5_host_test_backup_requests(void) { return s_mock_backup_requests; }
void v5_host_test_backup_result(lw_persist_result_t result) { s_mock_backup_override = result; }
void v5_host_test_backup_next(lw_persist_result_t result) { s_mock_backup_next = result; }
static lw_persist_status_t mock_persist_status_with_failure(void)
{
    lw_persist_status_t status = mock_persist_status();
    if (s_mock_backup_override != LW_PERSIST_EMPTY) {
        status.wifi_policy = status.wifi_tf = s_mock_backup_override;
    }
    return status;
}

static bool mock_wifi_backup_set(bool value)
{
    ++s_mock_backup_requests;
    s_mock_backup_override = s_mock_backup_next;
    s_mock_backup_next = LW_PERSIST_EMPTY;
    if (s_mock_backup_override == LW_PERSIST_EMPTY) s_wifi_backup = value;
    return true;
}


static uint32_t test_tick(void)
{
    return s_test_tick;
}

static void sync_local(lv_timer_t *timer)
{
    (void)timer;
    if (s_day.source == LW_DAY_SOURCE_MANUAL) {
        lw_day_tick(&s_day, lv_tick_get());
        return;
    }
    struct tm now;
    const lw_platform_t *platform = lw_platform_get();
    if (platform && platform->get_time && platform->get_time(&now)) {
        lw_date_t date = {now.tm_year + 1900, now.tm_mon + 1, now.tm_mday};
        /* lw_day needs an epoch and an offset. Here the host platform already
         * supplied civil local time, including any daylight-saving offset. */
        if (lw_date_valid(date)) {
            int64_t local = (int64_t)lw_days_from_civil(date.year, date.month, date.day) * 86400 +
                            now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec;
            (void)lw_day_set_real(&s_day, local, 0, lv_tick_get());
        }
    }
}

static bool set_manual(lw_date_t date, unsigned hour, unsigned minute)
{
    return lw_day_set_manual(&s_day, date.year, date.month, date.day,
                             (int)hour, (int)minute, 0, lv_tick_get());
}

void v5_host_test_clock(lw_date_t date, unsigned hour, unsigned minute, bool trusted)
{
    lw_day_init(&s_day, NULL);
    if (trusted) {
        int64_t local = (int64_t)lw_days_from_civil(date.year, date.month, date.day) * 86400 +
                        hour * 3600 + minute * 60;
        (void)lw_day_set_real(&s_day, local, 0, lv_tick_get());
    }
}

void v5_host_test_advance(unsigned elapsed)
{
    const unsigned quantum = s_perf_trace ? 4u : 25u;
    while (elapsed != 0) {
        unsigned step = elapsed < quantum ? elapsed : quantum;
        s_test_tick += step;
        lv_timer_handler();
        elapsed -= step;
    }
}

static bool prefs_load(void *context, uint8_t bytes[LW_SYS_PREF_BYTES])
{
    (void)context;
    const lw_platform_t *platform = lw_platform_get();
    size_t size = LW_SYS_PREF_BYTES;
    lw_preferences_t prefs;
    s_had_prefs = platform->storage_read("v5_host_prefs", bytes, &size) &&
                  size == LW_SYS_PREF_BYTES && lw_system_decode(&prefs, bytes);
    return s_had_prefs;
}

static bool prefs_save(void *context, const uint8_t bytes[LW_SYS_PREF_BYTES])
{
    (void)context;
    return lw_platform_get()->storage_write("v5_host_prefs", bytes, LW_SYS_PREF_BYTES);
}

static bool simulate_brightness(void *context, unsigned brightness)
{
    (void)context;
    return brightness >= 10 && brightness <= 100;
}

static bool simulate_volume(void *context, unsigned volume, bool muted)
{
    (void)context;
    (void)muted;
    return volume <= 100;
}

static bool simulate_music(bool play)
{
    (void)play;
    return true;
}

static bool simulate_sync(void)
{
    if (!s_test) sync_local(NULL);
    return true;
}

static const lw_v51_services_t mock_services = {
    .music = simulate_music, .sync_time = simulate_sync,
    .persist_status = mock_persist_status_with_failure, .wifi_backup_set = mock_wifi_backup_set,
};

static void chime(void)
{
    lw_v51_wake();
    if (s_system.prefs.muted || !s_system.prefs.volume) {
        return;
    }
    ++s_chimes;
#ifdef _WIN32
    if (!s_test) {
        MessageBeep(MB_OK);
    }
#endif
}

unsigned v5_host_test_chimes(void)
{
    return s_chimes;
}

bool v5_host_restart(const char *root)
{
    lw_v5_stop();
    (void)lw_content_load_root(root);
    lw_v5_reminders_set_chime(chime);
    return s_home_mode ? lw_v51_start(&s_system, root, &mock_services) : lw_v5_start(&s_system, root);
}

int main(int argc, char **argv)
{
    const char *root = getenv("LW_RESOURCE_ROOT");
    const char *out = NULL;
    bool render_only = false;
    bool capture_real = false;
    bool home_test = argc == 4 && !strcmp(argv[1], "--home-test");
    bool weather_test = argc == 4 && !strcmp(argv[1], "--weather-test");
    s_perf_trace = argc == 4 && !strcmp(argv[1], "--home-perf");
    s_home_mode = s_perf_trace || home_test || weather_test || argc == 1 || (argc >= 2 && !strcmp(argv[1], "--window"));
    if (argc == 4 && (s_perf_trace || home_test || weather_test || !strcmp(argv[1], "--test") || !strcmp(argv[1], "--render"))) {
        s_test = true;
        render_only = !strcmp(argv[1], "--render");
        root = argv[2];
        out = argv[3];
    } else if (argc == 4 && !strcmp(argv[1], "--capture")) {
        capture_real = true;
        root = argv[2];
        out = argv[3];
    } else if (argc >= 2 && argc <= 3 && !strcmp(argv[1], "--window")) {
        if (argc == 3) {
            root = argv[2];
        }
    } else if (argc != 1) {
        fputs("Usage: LittleWorldAnniversary --window [content-root] | --home-test ROOT|- OUT | --weather-test ROOT|- OUT | --home-perf ROOT|- OUT | --capture ROOT|- OUT | --render ROOT|- OUT | --test ROOT|- OUT\n", stderr);
        return 2;
    }

    if (s_home_mode) lw_v51_room_set_fallback_root(LW_PUBLIC_ROOM_ROOT);
    if (root && !strcmp(root, "-")) {
        root = NULL;
    }
    char state[512];
    if (out && (!host_ensure_directory(out) ||
        snprintf(state, sizeof(state), "%s/.state-%llu", out, (unsigned long long)(host_wall_ms() * 1000)) >= (int)sizeof(state))) {
        fputs("Cannot create simulator output directory.\n", stderr);
        return 2;
    }
    host_platform_init(out ? state : NULL);
    lw_host_display_init();
    lw_ui_clock_attach(&s_day);
    lw_ui_clock_attach_editor(set_manual, lv_tick_get);
    lw_day_init(&s_day, NULL);
    if (s_test) {
        lv_tick_set_cb(test_tick);
        v5_host_test_clock((lw_date_t){2026, 11, 28}, 20, 27, true);
    } else {
        sync_local(NULL);
        lv_timer_create(sync_local, 1000, NULL);
    }
    lw_system_backend_t backend = {
        .simulated = true,
        .network_available = s_home_mode,
        .brightness = simulate_brightness,
        .volume = simulate_volume,
        .load = prefs_load,
        .store = prefs_save,
    };
    lw_system_init(&s_system, &backend);
    bool loaded = lw_content_load_root(root);
    if (s_test && root && !loaded) {
        fprintf(stderr, "Cannot load content root: %s\n", root);
        return 2;
    }
    lw_v5_reminders_set_chime(chime);
    const lw_content_home_t *home = &lw_content_get()->home;
    if (s_home_mode && !s_had_prefs && home->configured) {
        (void)lw_system_brightness(&s_system, (int)home->brightness);
    }
    const bool started = s_home_mode ? lw_v51_start(&s_system, root, &mock_services) : lw_v5_start(&s_system, root);
    if (!started) {
        return 2;
    }
    if (!out) {
        printf("Little World Anniversary Edition. State: %s\n", host_platform_dir());
    }
    int result;
    if (capture_real) {
        char path[768];
        lw_ui_clock_t clock;
        bool read = lw_ui_clock_read(&clock);
        lv_refr_now(NULL);
        result = !read || !clock.trusted ||
                 snprintf(path, sizeof(path), "%s/desktop.bmp", out) >= (int)sizeof(path) ||
                 lw_host_screenshot_bmp(path) != 0;
        if (!result) {
            printf("Host local clock %04d-%02u-%02u %02u:%02u\n",
                   clock.year, clock.month, clock.day, clock.hour, clock.minute);
        }
    } else if (s_perf_trace) {
        result = v51_host_perf(out, &s_system);
    } else if (weather_test) {
        result = v52_host_weather_test(root, out);
    } else if (home_test) {
        result = v51_host_test(root, out, &s_system);
    } else {
        result = out ? v5_host_test(root, out, render_only) : lw_host_run_window();
    }
    lw_v5_stop();
    return result;
}
