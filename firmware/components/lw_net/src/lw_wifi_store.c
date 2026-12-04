/* SPDX-License-Identifier: MIT */
#include "lw_wifi_store.h"

#include <string.h>

#if defined(ESP_PLATFORM)
#include "nvs.h"

#define STORE_NAMESPACE "lwnet"
#define STORE_KEY_SSID "ssid"
#define STORE_KEY_PASS "pass"

bool lw_wifi_store_save(const char *ssid, const char *password)
{
    if (ssid == NULL || ssid[0] == '\0') return false;
    nvs_handle_t handle;
    if (nvs_open(STORE_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return false;
    bool ok = nvs_set_str(handle, STORE_KEY_SSID, ssid) == ESP_OK;
    if (ok) {
        /* An open network keeps an empty string rather than a NULL key so a
         * later load can tell "remembered, no password" from "nothing here". */
        ok = nvs_set_str(handle, STORE_KEY_PASS, password != NULL ? password : "") == ESP_OK;
    }
    if (ok) ok = nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return ok;
}

bool lw_wifi_store_load(char *ssid, size_t ssid_size, char *password, size_t password_size)
{
    if (ssid == NULL || password == NULL || ssid_size == 0 || password_size == 0) return false;
    nvs_handle_t handle;
    if (nvs_open(STORE_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return false;
    size_t length = ssid_size;
    const esp_err_t read = nvs_get_str(handle, STORE_KEY_SSID, ssid, &length);
    bool ok = read == ESP_OK && ssid[0] != '\0';
    if (ok) {
        length = password_size;
        ok = nvs_get_str(handle, STORE_KEY_PASS, password, &length) == ESP_OK;
    }
    nvs_close(handle);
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

static char s_ssid[33];
static char s_password[65];

bool lw_wifi_store_save(const char *ssid, const char *password)
{
    if (ssid == NULL || ssid[0] == '\0') return false;
    if (strlen(ssid) >= sizeof(s_ssid) || (password != NULL && strlen(password) >= sizeof(s_password))) {
        return false;
    }
    strcpy(s_ssid, ssid);
    strcpy(s_password, password != NULL ? password : "");
    return true;
}

bool lw_wifi_store_load(char *ssid, size_t ssid_size, char *password, size_t password_size)
{
    if (ssid == NULL || password == NULL || s_ssid[0] == '\0') return false;
    if (strlen(s_ssid) >= ssid_size || strlen(s_password) >= password_size) return false;
    strcpy(ssid, s_ssid);
    strcpy(password, s_password);
    return true;
}

bool lw_wifi_store_erase(void)
{
    memset(s_ssid, 0, sizeof(s_ssid));
    memset(s_password, 0, sizeof(s_password));
    return true;
}

#endif
