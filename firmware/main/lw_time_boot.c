/* SPDX-License-Identifier: MIT */
#include "lw_time_boot.h"

#include <stdio.h>
#include <string.h>

#include "sdkconfig.h"
#include "esp_log.h"
#include "esp_timer.h"

#if CONFIG_LW_BOOT_MODE_V5
#include "lw_device_tf.h"
#endif

static const char *TAG = "lw_time_boot";

static lw_day_t s_day;
static lw_time_state_t s_last_state;
static int64_t s_last_utc;
static bool s_started;
static char s_report[192];

#if CONFIG_LW_BOOT_MODE_V5
#define CLOCK_STEM "CLOCK"
#define CLOCK_BYTES 10u
#define CLOCK_WRITE_INTERVAL_MS UINT32_C(3600000)
#define CLOCK_RETRY_INTERVAL_MS UINT32_C(60000)
static uint32_t s_clock_retry_ms;
static bool s_clock_write_pending;
static bool s_clock_attempted;

static bool valid_clock(int64_t utc, int32_t zone)
{
    return utc > 0 && utc < INT64_C(253402214400) && zone >= -840 && zone <= 840;
}

static void restore_clock(void)
{
    uint8_t bytes[CLOCK_BYTES];
    if (!lw_device_tf_load(CLOCK_STEM, bytes, sizeof(bytes))) return;
    uint64_t utc = 0;
    for (unsigned i = 0; i < 8; ++i) utc |= (uint64_t)bytes[i] << (8u * i);
    int32_t zone = (int32_t)((uint32_t)bytes[8] | ((uint32_t)bytes[9] << 8)) - 840;
    if (utc <= INT64_MAX && valid_clock((int64_t)utc, zone)) {
        (void)lw_day_restore_snapshot(&s_day, (int64_t)utc, zone, lw_time_boot_now_ms());
    }
}

static void save_clock(uint32_t now_ms, bool force)
{
    if (!lw_device_tf_mounted() || !s_day.trusted) return;
    if (!force && s_clock_attempted &&
        (uint32_t)(now_ms - s_clock_retry_ms) < (s_clock_write_pending ?
            CLOCK_RETRY_INTERVAL_MS : CLOCK_WRITE_INTERVAL_MS)) return;

    const int64_t utc = s_day.utc_seconds + (int64_t)((uint32_t)(now_ms - s_day.base_ms) / 1000u);
    if (!valid_clock(utc, s_day.tz_offset_min)) return;
    uint8_t bytes[CLOCK_BYTES];
    for (unsigned i = 0; i < 8; ++i) bytes[i] = (uint8_t)((uint64_t)utc >> (8u * i));
    const unsigned zone = (unsigned)(s_day.tz_offset_min + 840);
    bytes[8] = (uint8_t)zone;
    bytes[9] = (uint8_t)(zone >> 8);
    s_clock_attempted = true;
    s_clock_retry_ms = now_ms;
    s_clock_write_pending = !lw_device_tf_save(CLOCK_STEM, bytes, sizeof(bytes));
    if (s_clock_write_pending) ESP_LOGW(TAG, "TF clock backup save failed");
}
#endif

uint32_t lw_time_boot_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void lw_time_boot_init(void)
{
    lw_day_init(&s_day, NULL);
    /* The older desktop has a rehearsal clock. V5 starts without a trusted
     * time and awaits manual confirmation or an SNTP sync. */
#if CONFIG_LW_BOOT_MODE_V5
    s_clock_attempted = s_clock_write_pending = false;
    restore_clock();
#else
    lw_day_use_demo(&s_day);
#endif
    s_last_state = LW_TIME_DEMO;
    s_last_utc = 0;
    s_started = true;
    ESP_LOGI(TAG, "clock: %s", lw_day_source_name(s_day.source));
}

void lw_time_boot_update(const lw_net_status_t *status, uint32_t now_ms)
{
    if (!s_started || status == NULL) {
        return;
    }
    lw_day_tick(&s_day, now_ms);

    lw_time_state_t state = status->time_state;
    bool state_changed = state != s_last_state;
    s_last_state = state;

    switch (state) {
    case LW_TIME_SYNCED:
        if (status->time_valid && status->utc_seconds > 0) {
            /* A successful sync replaces any manual override: real time is
             * better than typed time. The snapshot carries the UTC second, so
             * this reader never touches services->time directly. */
            if (s_day.source != LW_DAY_SOURCE_REAL || status->utc_seconds != s_last_utc) {
                (void)lw_day_set_real(&s_day, status->utc_seconds, status->zone_minutes, now_ms);
                s_last_utc = status->utc_seconds;
            }
#if CONFIG_LW_BOOT_MODE_V5
            save_clock(now_ms, state_changed);
#endif
        }
        break;
    case LW_TIME_STALE:
        /* The value survives, the trust does not. Only log the transition: this
         * runs every second. */
        if (state_changed) {
            lw_day_mark_stale(&s_day, now_ms);
            ESP_LOGW(TAG, "clock: link lost, last known time is no longer trusted");
        }
        break;
    case LW_TIME_SYNCING:
        /* Nothing to change: the previous source stays in effect until the
         * round reports back. */
        break;
    case LW_TIME_DEMO:
    case LW_TIME_FAILED:
    default:
#if !CONFIG_LW_BOOT_MODE_V5
        if (s_day.source != LW_DAY_SOURCE_MANUAL && s_day.source != LW_DAY_SOURCE_REAL) {
            lw_day_use_demo(&s_day);
        }
#endif
        break;
    }

#if CONFIG_LW_BOOT_MODE_V5
    if (s_day.source == LW_DAY_SOURCE_MANUAL) save_clock(now_ms, false);
#endif
    if (state_changed) {
        ESP_LOGI(TAG, "clock: time service %s, effective source %s", lw_time_state_name(state),
                 lw_day_source_name(s_day.source));
    }
}

bool lw_time_boot_set_manual(lw_date_t date, unsigned hour, unsigned minute)
{
    if (!s_started || (s_day.source == LW_DAY_SOURCE_REAL && s_day.trusted) ||
        hour >= 24 || minute >= 60) {
        return false;
    }
    const uint32_t now_ms = lw_time_boot_now_ms();
    const bool saved = lw_day_set_manual(&s_day, date.year, date.month, date.day,
                             (int)hour, (int)minute, s_day.tz_offset_min, now_ms);
#if CONFIG_LW_BOOT_MODE_V5
    if (saved) save_clock(now_ms, true);
#endif
    return saved;
}

bool lw_time_boot_get_tm(struct tm *out)
{
    if (out == NULL || !s_started) {
        return false;
    }
    /* Only a trusted source answers the platform hook. DEMO is deliberately not
     * returned here: lw_now() then uses its own labelled demo base instead of
     * silently reporting the rehearsal clock as the real one. */
    if (!s_day.trusted) {
        return false;
    }
    uint32_t now_ms = lw_time_boot_now_ms();
    int year = 0;
    int month = 0;
    int day_of_month = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    if (!lw_day_clock(&s_day, now_ms, &year, &month, &day_of_month, &hour, &minute, &second)) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->tm_year = year - 1900;
    out->tm_mon = month - 1;
    out->tm_mday = day_of_month;
    out->tm_hour = hour;
    out->tm_min = minute;
    out->tm_sec = second;
    return true;
}

const lw_day_t *lw_time_boot_day(void) { return s_started ? &s_day : NULL; }

void lw_time_boot_line(char *out, size_t len)
{
    if (out == NULL || len == 0) {
        return;
    }
    if (!s_started) {
        (void)snprintf(out, len, "not initialised");
        return;
    }
    uint32_t now_ms = lw_time_boot_now_ms();
    char clock[6] = "--:--";
    lw_day_hm(&s_day, now_ms, clock);
    /* "trusted" is the load-bearing word: the screen may show a rehearsal time,
     * and a diagnostic line that omitted that would be the exact lie this
     * module exists to prevent. */
    (void)snprintf(out, len, "%s %s, %s, %s, theme %d", clock, lw_day_source_name(s_day.source),
                   s_day.trusted ? "trusted" : "not trusted", lw_day_phase_name(s_day.phase),
                   lw_day_theme(s_day.phase));
}

const char *lw_time_boot_report(void)
{
    if (!s_started) {
        return "clock: not initialised";
    }
    uint32_t now_ms = lw_time_boot_now_ms();
    char clock[6] = "--:--";
    lw_day_hm(&s_day, now_ms, clock);
    uint32_t next = lw_day_until_next(&s_day, now_ms);
    (void)snprintf(s_report, sizeof(s_report), "clock %s (%s) %s, phase %s, theme %d, next in %us",
                   clock, lw_day_source_name(s_day.source),
                   s_day.trusted ? "trusted" : "not trusted", lw_day_phase_name(s_day.phase),
                   lw_day_theme(s_day.phase), (unsigned)next);
    return s_report;
}
