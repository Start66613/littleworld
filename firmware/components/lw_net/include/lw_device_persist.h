/* Ordered persistence for user-initiated Wi-Fi and trusted clock snapshots.
 * The UI only submits POD jobs and consumes snapshots; exactly one worker owns
 * TF and NVS operations after boot. SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lw_wifi.h"

typedef enum {
    LW_PERSIST_EMPTY, LW_PERSIST_PENDING, LW_PERSIST_OK, LW_PERSIST_FAILED,
    LW_PERSIST_OFF, LW_PERSIST_NO_CARD
} lw_persist_result_t;

typedef struct {
    lw_persist_result_t wifi_nvs;
    lw_persist_result_t wifi_tf;
    lw_persist_result_t wifi_policy;
    lw_persist_result_t wifi_forget;
    lw_persist_result_t clock_tf;
    bool wifi_backup_enabled;
} lw_persist_status_t;

#define LW_PERSIST_CLOCK_STEM "CLOCK"
#define LW_PERSIST_CLOCK_BYTES 10u

/* Boot only, after mounting the TF backend and initializing the store. */
bool lw_device_persist_start(void);
lw_persist_status_t lw_device_persist_status(void);

/* Return true only when the request has been queued, not saved. */
bool lw_device_persist_save_wifi(const char *ssid, const char *password);
bool lw_device_persist_forget_wifi(void);
bool lw_device_persist_set_wifi_backup(bool enabled);
bool lw_device_persist_retry_wifi_backup(void);
bool lw_device_persist_load_wifi(void);
bool lw_device_persist_save_clock(const uint8_t bytes[LW_PERSIST_CLOCK_BYTES]);

/* Single boot-load result; consume (and wipe) the mailbox even after cancel.
 * The caller also wipes its password buffer when no longer needed. */
bool lw_device_persist_take_wifi(char ssid[LW_WIFI_SSID_MAX],
                                 char password[LW_WIFI_PASS_MAX], bool *found);

#ifdef LW_PERSIST_TEST
/* Run one worker iteration under deterministic host fault injection. */
bool lw_device_persist_test_step(void);
#endif
