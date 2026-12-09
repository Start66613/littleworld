/* Exercise board save/rejoin logic against a real host directory and fake NVS.
 * SPDX-License-Identifier: MIT */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "lw_device_tf.h"
#include "lw_time_boot.h"
#include "lw_wifi_store.h"
#include "nvs.h"

static uint8_t nvs_record[128];
static size_t nvs_len;
static uint8_t bound[LW_TF_CARD_ID_BYTES];
static unsigned bound_len;
static uint32_t ms;

static void erase_nvs(void)
{
    memset(nvs_record, 0, sizeof(nvs_record));
    nvs_len = bound_len = 0;
    memset(bound, 0, sizeof(bound));
}

void esp_fill_random(void *buf, size_t len)
{
    static unsigned cnt;
    memset(buf, ++cnt, len);
}
int64_t esp_timer_get_time(void) { return (int64_t)ms * 1000; }
esp_err_t nvs_open(const char *ns, int mode, nvs_handle_t *handle)
{
    assert(!strcmp(ns, "lwnet") && (mode == NVS_READONLY || mode == NVS_READWRITE));
    *handle = 1;
    return ESP_OK;
}
void nvs_close(nvs_handle_t handle) { assert(handle == 1); }
esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *value, size_t *length)
{
    assert(handle == 1 && (!strcmp(key, "network") || !strcmp(key, "tf_card")));
    const bool binding = !strcmp(key, "tf_card");
    const size_t size = binding ? bound_len : nvs_len;
    if (!size) return ESP_ERR_NVS_NOT_FOUND;
    if (*length < size) return ESP_ERR_NVS_INVALID_LENGTH;
    memcpy(value, binding ? bound : nvs_record, size);
    *length = size;
    return ESP_OK;
}
esp_err_t nvs_get_str(nvs_handle_t handle, const char *key, char *value, size_t *length)
{
    (void)value; (void)length;
    assert(handle == 1 && (!strcmp(key, "ssid") || !strcmp(key, "pass")));
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key, const void *value, size_t length)
{
    assert(handle == 1 && (!strcmp(key, "network") || !strcmp(key, "tf_card")));
    if (!strcmp(key, "tf_card")) {
        assert(length == sizeof(bound));
        memcpy(bound, value, length);
        bound_len = length;
    } else {
        assert(length <= sizeof(nvs_record));
        memcpy(nvs_record, value, length);
        nvs_len = length;
    }
    return ESP_OK;
}
esp_err_t nvs_erase_key(nvs_handle_t handle, const char *key)
{
    assert(handle == 1);
    if (!strcmp(key, "network")) { nvs_len = 0; return ESP_OK; }
    if (!strcmp(key, "tf_card")) { bound_len = 0; return ESP_OK; }
    assert(!strcmp(key, "ssid") || !strcmp(key, "pass"));
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_commit(nvs_handle_t handle) { assert(handle == 1); return ESP_OK; }

static void mount(const char *root)
{
    lw_device_tf_mount(root);
    lw_wifi_store_tf_init();
}

static void slot_integrity(const char *root)
{
    unsigned data = 123;
    assert(lw_device_tf_save("T", &data, sizeof(data)));
    data = 456;
    assert(lw_device_tf_save("T", &data, sizeof(data)));
    assert(lw_device_tf_load("T", &data, sizeof(data)) && data == 456);
    char path[512];
    assert(snprintf(path, sizeof(path), "%s/device/T1.LW", root) > 0);
    FILE *file = fopen(path, "wb");
    assert(file && fputs("torn write", file) >= 0 && fclose(file) == 0);
    assert(lw_device_tf_load("T", &data, sizeof(data)) && data == 123);
    assert(lw_device_tf_remove("T"));
    assert(!lw_device_tf_load("T", &data, sizeof(data)));
}

static void wifi(const char *root)
{
    char ssid[LW_WIFI_SSID_MAX], password[LW_WIFI_PASS_MAX];
    assert(!lw_wifi_store_tf_enabled());
    assert(lw_wifi_store_save("Garden-Test", "A-test-password"));
    uint8_t card[LW_TF_CARD_ID_BYTES];
    assert(!lw_device_tf_wifi_get_id(card));
    assert(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)) &&
           !strcmp(ssid, "Garden-Test") && !strcmp(password, "A-test-password"));
    assert(lw_wifi_store_tf_set_enabled(true) && lw_device_tf_wifi_get_id(card));
    assert(bound_len == sizeof(card) && !memcmp(card, bound, sizeof(card)));

    /* A different physical card with its own opt-in marker does not grant
     * access to this unit's locally remembered password. */
    char foreign[512], output[512];
    assert(snprintf(foreign, sizeof(foreign), "%s/foreign", root) > 0);
    assert(mkdir(foreign, 0700) == 0);
    mount(foreign);
    uint8_t other_id[LW_TF_CARD_ID_BYTES] = {42};
    assert(lw_device_tf_wifi_set_id(other_id));
    assert(!lw_wifi_store_tf_enabled());
    assert(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)));
    assert(!lw_wifi_store_erase() && !lw_wifi_store_tf_set_enabled(false));
    assert(!lw_wifi_store_tf_set_enabled(true));
    assert(snprintf(output, sizeof(output), "%s/device/WIFI0.LW", foreign) > 0);
    assert(access(output, F_OK) != 0);
    /* Even with no local card binding (e.g. after importing settings), the
     * foreign marker alone must not export the existing local credential. */
    bound_len = 0;
    mount(foreign);
    assert(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)));
    assert(!lw_wifi_store_tf_enabled() && bound_len == 0 && access(output, F_OK) != 0);
    assert(!strcmp(password, "A-test-password"));
    erase_nvs();
    mount(root);
    assert(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)) &&
           !strcmp(ssid, "Garden-Test") && !strcmp(password, "A-test-password"));
    assert(nvs_len && bound_len == sizeof(card) && !memcmp(card, bound, sizeof(card)));

    mount(NULL);
    assert(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)));
    assert(!lw_wifi_store_erase());
    mount(root);
    assert(lw_wifi_store_erase());
    erase_nvs();
    mount(root);
    assert(!lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)));

    assert(lw_wifi_store_save("Other-Test", "Another-test-password"));
    assert(!lw_wifi_store_tf_enabled());
    assert(lw_wifi_store_tf_set_enabled(true));
    assert(lw_wifi_store_save("Other-Test", "Changed-test-password"));
    char old[512];
    assert(snprintf(old, sizeof(old), "%s/device/WIFI0.LW", root) > 0);
    assert(access(old, F_OK) != 0);
    assert(lw_wifi_store_tf_set_enabled(false));
    assert(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)) &&
           !strcmp(ssid, "Other-Test"));
    erase_nvs();
    mount(root);
    assert(!lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)));
    mount(NULL);
    assert(!lw_wifi_store_tf_set_enabled(true));
    mount(root);
}

static void clock_restore(void)
{
    lw_time_boot_init();
    struct tm tm;
    assert(!lw_time_boot_get_tm(&tm));
    assert(lw_time_boot_set_manual((lw_date_t){2026, 12, 9}, 15, 26));
    assert(lw_time_boot_get_tm(&tm) && tm.tm_hour == 15 && tm.tm_min == 26);
    ms = 0;
    lw_time_boot_init();
    const lw_day_t *day = lw_time_boot_day();
    assert(day->tz_offset_min == 480 && day->snapshot && day->stale && !day->trusted);
    assert(!lw_time_boot_get_tm(&tm));
    ms = 24u * 60u * 60u * 1000u;
    lw_day_t copy = *day;
    lw_day_tick(&copy, ms);
    int year, month, date, hour, minute, second;
    assert(lw_day_clock(&copy, ms, &year, &month, &date, &hour, &minute, &second));
    assert(year == 2026 && month == 12 && date == 9 && hour == 15 && minute == 26 && second == 0);
    lw_net_status_t status = { .time_state = LW_TIME_SYNCED, .time_valid = true,
                               .utc_seconds = INT64_C(1800000000), .zone_minutes = 345 };
    lw_time_boot_update(&status, ms);
    assert(lw_time_boot_get_tm(&tm));
    assert(day->trusted && !day->stale && !day->snapshot && day->tz_offset_min == 345);
    ms = 0;
    lw_time_boot_init();
    assert(lw_time_boot_day()->tz_offset_min == 345 && lw_time_boot_day()->snapshot);
    assert(!lw_time_boot_get_tm(&tm));
    assert(lw_time_boot_set_manual((lw_date_t){2026, 12, 10}, 7, 48));
    assert(lw_time_boot_get_tm(&tm) && tm.tm_hour == 7 && tm.tm_min == 48);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    mount(argv[1]);
    slot_integrity(argv[1]);
    wifi(argv[1]);
    clock_restore();
    puts("TF device settings: CRC recovery, Wi-Fi opt-in/restore/forget, frozen clock and sync passed.");
    return 0;
}
