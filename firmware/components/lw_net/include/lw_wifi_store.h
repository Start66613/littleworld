/* Remember the last network so a reboot does not ask for the password again.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Saves the network the device just joined. The password is the only secret
 * this project writes to flash, it never reaches the log or the SD card, and
 * lw_wifi_store_erase() is the single way to get rid of it. */
bool lw_wifi_store_save(const char *ssid, const char *password);

/* Loads the remembered network. Returns false when nothing is stored or the
 * record does not fit the caller's buffers. */
bool lw_wifi_store_load(char *ssid, size_t ssid_size, char *password, size_t password_size);

/* Forgets the remembered network. Safe to call when nothing is stored. */
void lw_wifi_store_erase(void);
