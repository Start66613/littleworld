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
#include "esp_log.h"
#include "esp_random.h"
#include "lw_device_tf.h"

#define STORE_NAMESPACE "lwnet"
#define STORE_KEY_RECORD "network"
#define STORE_KEY_SSID "ssid"
#define STORE_KEY_PASS "pass"
#define STORE_KEY_TF_CARD "tf_card"
#define TF_WIFI_STEM "WIFI"

typedef enum { RECORD_ABSENT, RECORD_VALID, RECORD_UNUSABLE } record_status_t;
typedef struct {
    uint8_t card_id[LW_TF_CARD_ID_BYTES];
    wifi_record_t record;
} tf_record_t;

static uint8_t s_bound_card[LW_TF_CARD_ID_BYTES];
static bool s_bound, s_imported;
static uint8_t s_imported_card[LW_TF_CARD_ID_BYTES];
static lw_persist_result_t s_nvs, s_tf;
static const char *TAG = "lw_wifi_store";

void lw_wifi_store_tf_init(void)
{
    nvs_handle_t handle;
    size_t size = sizeof(s_bound_card);
    s_bound = false;
    s_imported = false;
    s_nvs = LW_PERSIST_EMPTY;
    if (nvs_open(STORE_NAMESPACE, NVS_READONLY, &handle) == ESP_OK) {
        s_bound = nvs_get_blob(handle, STORE_KEY_TF_CARD, s_bound_card, &size) == ESP_OK &&
                  size == sizeof(s_bound_card);
        nvs_close(handle);
    }
    s_tf = s_bound ? LW_PERSIST_EMPTY : LW_PERSIST_OFF;
}

lw_wifi_store_status_t lw_wifi_store_status(void)
{
    return (lw_wifi_store_status_t){s_nvs, s_tf, s_bound};
}

bool lw_wifi_store_tf_enabled(void)
{
    uint8_t card[LW_TF_CARD_ID_BYTES];
    return s_bound && lw_device_tf_wifi_get_id(card) && !memcmp(card, s_bound_card, sizeof(card));
}

static bool remove_nvs_key(nvs_handle_t handle, const char *key)
{
    const esp_err_t result = nvs_erase_key(handle, key);
    return result == ESP_OK || result == ESP_ERR_NVS_NOT_FOUND;
}

static bool bind_card(const uint8_t id[LW_TF_CARD_ID_BYTES])
{
    nvs_handle_t handle;
    if (nvs_open(STORE_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return false;
    const bool changed = id ? nvs_set_blob(handle, STORE_KEY_TF_CARD, id, LW_TF_CARD_ID_BYTES) == ESP_OK :
                              remove_nvs_key(handle, STORE_KEY_TF_CARD);
    const bool ok = changed && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    if (ok) {
        s_bound = id != NULL;
        s_imported = false;
        if (id) memcpy(s_bound_card, id, sizeof(s_bound_card));
    }
    return ok;
}

static void clear_password(wifi_record_t *record)
{
    volatile char *password = record->password;
    for (size_t i = 0; i < sizeof(record->password); i++) password[i] = '\0';
}

static bool save_tf(const wifi_record_t *record)
{
    /* Re-read the marker before exporting a secret, even if the mounted
     * device previously had the correct card. An opt-in marker alone is
     * permission to import its own payload, never to export an NVS password. */
    if (!lw_wifi_store_tf_enabled()) return false;
    tf_record_t backup;
    memcpy(backup.card_id, s_bound_card, sizeof(backup.card_id));
    backup.record = *record;
    const bool saved = lw_device_tf_save(TF_WIFI_STEM, &backup, sizeof(backup)) &&
                       lw_device_tf_prune_older(TF_WIFI_STEM, sizeof(backup));
    clear_password(&backup.record);
    return saved;
}

static bool save_nvs(const wifi_record_t *record)
{
    nvs_handle_t handle;
    if (nvs_open(STORE_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return false;
    const bool ok = nvs_set_blob(handle, STORE_KEY_RECORD, record, sizeof(*record)) == ESP_OK &&
                    nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    return ok;
}

bool lw_wifi_store_save(const char *ssid, const char *password)
{
    wifi_record_t record;
    if (!fill_record(&record, ssid, password)) return false;
    const bool ok = save_nvs(&record);
    s_nvs = ok ? LW_PERSIST_OK : LW_PERSIST_FAILED;
    s_tf = !s_bound ? LW_PERSIST_OFF : !lw_device_tf_mounted() ? LW_PERSIST_NO_CARD :
        ok && save_tf(&record) ? LW_PERSIST_OK : LW_PERSIST_FAILED;
    if (s_tf == LW_PERSIST_FAILED) ESP_LOGW(TAG, "TF Wi-Fi backup not updated");
    clear_password(&record);
    return ok;
}

static record_status_t load_nvs(wifi_record_t *record)
{
    nvs_handle_t handle;
    const esp_err_t opened = nvs_open(STORE_NAMESPACE, NVS_READONLY, &handle);
    if (opened != ESP_OK) return opened == ESP_ERR_NVS_NOT_FOUND ? RECORD_ABSENT : RECORD_UNUSABLE;
    size_t length = sizeof(*record);
    const esp_err_t read = nvs_get_blob(handle, STORE_KEY_RECORD, record, &length);
    record_status_t result = RECORD_UNUSABLE;
    if (read == ESP_OK && length == sizeof(*record)) {
        result = RECORD_VALID;
    } else if (read == ESP_ERR_NVS_NOT_FOUND) {
        /* Only an absent record may fall back to the older pair of keys. */
        record->version = WIFI_RECORD_VERSION;
        size_t ssid_length = sizeof(record->ssid), password_length = sizeof(record->password);
        const esp_err_t ssid = nvs_get_str(handle, STORE_KEY_SSID, record->ssid, &ssid_length);
        const esp_err_t pass = nvs_get_str(handle, STORE_KEY_PASS, record->password, &password_length);
        if (ssid == ESP_OK && pass == ESP_OK) result = RECORD_VALID;
        else if (ssid == ESP_ERR_NVS_NOT_FOUND && pass == ESP_ERR_NVS_NOT_FOUND) result = RECORD_ABSENT;
    }
    nvs_close(handle);
    return result;
}

bool lw_wifi_store_load(char *ssid, size_t ssid_size, char *password, size_t password_size)
{
    wifi_record_t record = {0};
    const record_status_t status = load_nvs(&record);
    if (status != RECORD_ABSENT) {
        const bool ok = status == RECORD_VALID &&
                        copy_record(&record, ssid, ssid_size, password, password_size);
        s_nvs = ok ? LW_PERSIST_OK : LW_PERSIST_FAILED;
        s_tf = !s_bound ? LW_PERSIST_OFF : !lw_device_tf_mounted() ? LW_PERSIST_NO_CARD :
            ok && save_tf(&record) ? LW_PERSIST_OK : LW_PERSIST_FAILED;
        clear_password(&record);
        return ok;
    }
    clear_password(&record);

    /* Across a flash erase, only import a real credential already on the
     * card and bearing its ID. Never export another credential to rebind. */
    uint8_t card[LW_TF_CARD_ID_BYTES];
    s_nvs = LW_PERSIST_EMPTY;
    s_tf = !s_bound ? LW_PERSIST_OFF : !lw_device_tf_mounted() ? LW_PERSIST_NO_CARD : LW_PERSIST_FAILED;
    if (!lw_device_tf_wifi_get_id(card) || (s_bound && memcmp(card, s_bound_card, sizeof(card)))) return false;
    tf_record_t backup = {0};
    const bool restored = lw_device_tf_load(TF_WIFI_STEM, &backup, sizeof(backup)) &&
        !memcmp(card, backup.card_id, sizeof(card)) &&
        copy_record(&backup.record, ssid, ssid_size, password, password_size);
    if (restored) {
        /* Bind first: otherwise power loss between saving the credential and
         * binding the card would leave an untracked restorable copy. Even if
         * binding fails, this session can still erase the imported copy. */
        memcpy(s_imported_card, card, sizeof(card));
        s_imported = true;
        const bool local_saved = (s_bound || bind_card(card)) && save_nvs(&backup.record);
        s_nvs = local_saved ? LW_PERSIST_OK : LW_PERSIST_FAILED;
        s_tf = LW_PERSIST_OK;
    } else if (s_bound) s_tf = LW_PERSIST_EMPTY;
    clear_password(&backup.record);
    return restored;
}

bool lw_wifi_store_tf_retry(void)
{
    if (!s_bound) { s_tf = LW_PERSIST_OFF; return false; }
    if (s_nvs == LW_PERSIST_FAILED) { s_tf = LW_PERSIST_FAILED; return false; }
    if (!lw_device_tf_mounted()) { s_tf = LW_PERSIST_NO_CARD; return false; }
    wifi_record_t record = {0};
    const record_status_t status = load_nvs(&record);
    char ssid[LW_WIFI_SSID_MAX], password[LW_WIFI_PASS_MAX];
    bool ok = false;
    if (status == RECORD_ABSENT) {
        /* No credentials to export; verify this is still our card. */
        ok = lw_wifi_store_tf_enabled();
        s_tf = ok ? LW_PERSIST_EMPTY : LW_PERSIST_FAILED;
    } else {
        ok = status == RECORD_VALID && copy_record(&record, ssid, sizeof(ssid), password, sizeof(password)) &&
             save_tf(&record);
        s_tf = ok ? LW_PERSIST_OK : LW_PERSIST_FAILED;
    }
    clear_password(&record);
    volatile char *wipe = password;
    for (size_t i = 0; i < sizeof(password); ++i) wipe[i] = '\0';
    return ok;
}

bool lw_wifi_store_tf_set_enabled(bool enabled)
{
    if (!lw_device_tf_mounted()) { s_tf = LW_PERSIST_NO_CARD; return false; }
    if (!enabled && !s_bound) {
        s_tf = LW_PERSIST_OFF;
        return true;
    }
    if (enabled) {
        if (s_bound) return lw_wifi_store_tf_retry();
        if (s_nvs == LW_PERSIST_FAILED) return false;
        uint8_t card[LW_TF_CARD_ID_BYTES];
        esp_fill_random(card, sizeof(card));
        if (!lw_device_tf_remove(TF_WIFI_STEM) || !lw_device_tf_wifi_set_id(card)) {
            s_tf = LW_PERSIST_FAILED;
            return false;
        }
        if (!bind_card(card)) {
            (void)lw_device_tf_wifi_set_id(NULL);
            s_tf = LW_PERSIST_FAILED;
            return false;
        }
        if (lw_wifi_store_tf_retry()) return true;
        if (lw_device_tf_remove(TF_WIFI_STEM) && bind_card(NULL))
            (void)lw_device_tf_wifi_set_id(NULL);
        return false;
    }
    /* Keep the marker until the card copy is gone so cleanup can retry. */
    if (!lw_wifi_store_tf_enabled() || !lw_device_tf_remove(TF_WIFI_STEM) || !bind_card(NULL)) {
        s_tf = LW_PERSIST_FAILED;
        return false;
    }
    const bool gone = lw_device_tf_wifi_set_id(NULL);
    s_tf = gone ? LW_PERSIST_OFF : LW_PERSIST_FAILED;
    return gone;
}

bool lw_wifi_store_erase(void)
{
    /* A known backup on a different/missing card cannot be called erased. */
    if (s_bound || s_imported) {
        uint8_t card[LW_TF_CARD_ID_BYTES];
        if (!lw_device_tf_mounted()) { s_tf = LW_PERSIST_NO_CARD; return false; }
        const bool matching = lw_device_tf_wifi_get_id(card) &&
            !memcmp(card, s_bound ? s_bound_card : s_imported_card, sizeof(card));
        if (!matching || !lw_device_tf_remove(TF_WIFI_STEM)) {
            s_tf = LW_PERSIST_FAILED;
            return false;
        }
        s_imported = false;
        s_tf = s_bound ? LW_PERSIST_EMPTY : LW_PERSIST_OFF;
    }
    nvs_handle_t handle;
    if (nvs_open(STORE_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) {
        s_nvs = LW_PERSIST_FAILED;
        return false;
    }
    const bool ok = remove_nvs_key(handle, STORE_KEY_RECORD) && remove_nvs_key(handle, STORE_KEY_SSID) &&
                    remove_nvs_key(handle, STORE_KEY_PASS) && nvs_commit(handle) == ESP_OK;
    nvs_close(handle);
    s_nvs = ok ? LW_PERSIST_EMPTY : LW_PERSIST_FAILED;
    return ok;
}

#else /* Host builds and the simulator: the store lives in memory. */

static wifi_record_t s_record;

void lw_wifi_store_tf_init(void) {}
bool lw_wifi_store_tf_enabled(void) { return false; }
bool lw_wifi_store_tf_retry(void) { return false; }
lw_wifi_store_status_t lw_wifi_store_status(void)
{
    return (lw_wifi_store_status_t){s_record.version ? LW_PERSIST_OK : LW_PERSIST_EMPTY, LW_PERSIST_OFF, false};
}
bool lw_wifi_store_tf_set_enabled(bool enabled) { (void)enabled; return false; }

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
