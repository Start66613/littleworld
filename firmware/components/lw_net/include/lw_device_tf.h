/* Device-owned settings on a mounted TF card. SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Set once at boot with the confirmed /littleworld resource directory, or
 * NULL on card-free/recovery boot. Never change the mount on a live worker. */
void lw_device_tf_mount(const char *root);
bool lw_device_tf_mounted(void);

/* Fixed-size, CRC-checked double slots. No formatting of the card, neither
 * field contents nor paths are logged. Only leaf names chosen by firmware. */
bool lw_device_tf_load(const char *stem, void *payload, size_t size);
bool lw_device_tf_save(const char *stem, const void *payload, size_t size);
bool lw_device_tf_remove(const char *stem);
/* Secrets need only the newest verified copy once the new slot is durable. */
bool lw_device_tf_prune_older(const char *stem, size_t size);

#define LW_TF_CARD_ID_BYTES 16u
bool lw_device_tf_wifi_get_id(uint8_t id[LW_TF_CARD_ID_BYTES]);
/* NULL removes the opt-in marker. The ID is an identifier, not encryption. */
bool lw_device_tf_wifi_set_id(const uint8_t id[LW_TF_CARD_ID_BYTES]);
