/* Remember the last network so a reboot does not ask for the password again.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Saves the network the device just joined. The password is the only secret
 * that is never logged. The optional TF backup only runs after the owner
 * enables it from Settings with the card mounted. */
bool lw_wifi_store_save(const char *ssid, const char *password);

/* Loads the remembered network. Returns false when nothing is stored or the
 * record does not fit the caller's buffers. */
bool lw_wifi_store_load(char *ssid, size_t ssid_size, char *password, size_t password_size);

/* Forgets the remembered network. Returns false on a storage failure. */
bool lw_wifi_store_erase(void);

/* Call init after TF mount; these are boot/UI-thread calls. The TF backup is
 * plaintext to support recovery even after a full flash erase. Default off. */
void lw_wifi_store_tf_init(void);
bool lw_wifi_store_tf_enabled(void);
bool lw_wifi_store_tf_set_enabled(bool enabled);
