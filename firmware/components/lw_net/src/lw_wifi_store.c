/* SPDX-License-Identifier: MIT */
#include "lw_wifi_store.h"

#include <stdint.h>
#include <string.h>

#include "lw_wifi.h"

#define WIFI_RECORD_VERSION 1

typedef struct {
    uint8_t version;
    char ssid[LW_WIFI_SSID_MAX];
    char password[LW_WIFI_PASS_MAX];
} wifi_record_t;

static bool fill_record(wifi_record_t *record, const char *ssid, const char *password)
{
    if (ssid == NULL || ssid[0] == '\0' || strlen(ssid) >= sizeof(record->ssid) ||
        (password != NULL && strlen(password) >= sizeof(record->password))) return false;
    memset(record, 0, sizeof(*record));
    record->version = WIFI_RECORD_VERSION;
    strcpy(record->ssid, ssid);
    if (password != NULL) strcpy(record->password, password);
    return true;
}

static bool copy_record(const wifi_record_t *record, char *ssid, size_t ssid_size,
                        char *password, size_t password_size)
{
    if (record->version != WIFI_RECORD_VERSION || record->ssid[0] == '\0' ||
        ssid == NULL || password == NULL) return false;
    const char *ssid_end = memchr(record->ssid, '\0', sizeof(record->ssid));
    const char *password_end = memchr(record->password, '\0', sizeof(record->password));
    if (ssid_end == NULL || password_end == NULL) return false;
    const size_t ssid_len = (size_t)(ssid_end - record->ssid) + 1;
    const size_t password_len = (size_t)(password_end - record->password) + 1;
    if (ssid_len > ssid_size || password_len > password_size) return false;
    memcpy(ssid, record->ssid, ssid_len);
    memcpy(password, record->password, password_len);
    return true;
}

#if defined(ESP_PLATFORM)
#include "nvs.h"

#define STORE_NAMESPACE "lwnet"
#define STORE_KEY_RECORD "network"
#define STORE_KEY_SSID "ssid"
#define STORE_KEY_PASS "pass"

static void clear_password(wifi_record_t *record)
{
    volatile char *password = record->password;
    for (size_t i = 0; i < sizeof(record->password); i++) password[i] = '\0';
}

bool lw_wifi_store_save(const char *ssid, const char *password)
{
    wifi_record_t record;
    if (!fill_record(&record, ssid, password)) return false;
    bool ok = false;
    nvs_handle_t handle;
    if (nvs_open(STORE_NAMESPACE, NVS_READWRITE, &handle) == ESP_OK) {
        ok = nvs_set_blob(handle, STORE_KEY_RECORD, &record, sizeof(record)) == ESP_OK &&
             nvs_commit(handle) == ESP_OK;
        nvs_close(handle);
    }
    clear_password(&record);
    return ok;
}

bool lw_wifi_store_load(char *ssid, size_t ssid_size, char *password, size_t password_size)
{
    if (ssid == NULL || password == NULL || ssid_size == 0 || password_size == 0) return false;
    nvs_handle_t handle;
    if (nvs_open(STORE_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return false;
    wifi_record_t record = {0};
    size_t length = sizeof(record);
    const esp_err_t read = nvs_get_blob(handle, STORE_KEY_RECORD, &record, &length);
    bool ok = read == ESP_OK && length == sizeof(record);
    if (read == ESP_ERR_NVS_NOT_FOUND) {
        /* Only an absent record may fall back to the older pair of keys. */
        record.version = WIFI_RECORD_VERSION;
        size_t ssid_length = sizeof(record.ssid);
        size_t password_length = sizeof(record.password);
        ok = nvs_get_str(handle, STORE_KEY_SSID, record.ssid, &ssid_length) == ESP_OK &&
             nvs_get_str(handle, STORE_KEY_PASS, record.password, &password_length) == ESP_OK;
    }
    nvs_close(handle);
    ok = ok && copy_record(&record, ssid, ssid_size, password, password_size);
    clear_password(&record);
    return ok;
}

bool lw_wifi_store_erase(void)
{
    nvs_handle_t handle;
    if (nvs_open(STORE_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return false;
    const bool ok = nvs_erase_all(handle) == ESP_OK && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return ok;
}

#else /* Host builds and the simulator: the store lives in memory. */

static wifi_record_t s_record;

bool lw_wifi_store_save(const char *ssid, const char *password)
{
    return fill_record(&s_record, ssid, password);
}

bool lw_wifi_store_load(char *ssid, size_t ssid_size, char *password, size_t password_size)
{
    return copy_record(&s_record, ssid, ssid_size, password, password_size);
}

bool lw_wifi_store_erase(void)
{
    memset(&s_record, 0, sizeof(s_record));
    return true;
}

#endif
