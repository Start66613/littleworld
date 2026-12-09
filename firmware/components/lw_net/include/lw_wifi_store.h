/* Remember the last network so a reboot does not ask for the password again.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "lw_device_persist.h"

/* Saves the network the device just joined. The password is the only secret
 * that is never logged. The optional TF backup only runs after the owner
 * enables it from Settings with the card mounted. */
bool lw_wifi_store_save(const char *ssid, const char *password);

/* Loads the remembered network. Returns false when nothing is stored or the
 * record does not fit the caller's buffers. */
bool lw_wifi_store_load(char *ssid, size_t ssid_size, char *password, size_t password_size);

/* Forgets the remembered network. Returns false on a storage failure. */
bool lw_wifi_store_erase(void);

/* Call init once after TF mount, before starting the persistence worker.
 * Other calls belong to that worker, not the UI. The TF backup is plaintext
 * to support recovery after a full flash erase. Default off. */
void lw_wifi_store_tf_init(void);
bool lw_wifi_store_tf_enabled(void);
bool lw_wifi_store_tf_set_enabled(bool enabled);

/* Storage-owner details. This can do I/O and must never be called by LVGL. */
typedef struct {
    lw_persist_result_t nvs;
    lw_persist_result_t tf;
    bool bound;
} lw_wifi_store_status_t;
lw_wifi_store_status_t lw_wifi_store_status(void);
bool lw_wifi_store_tf_retry(void);
