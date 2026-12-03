/* Little World - platform adapter boundary for the connectivity services.
 *
 * lw_net_esp.c provides a compiled-in stub (everything unavailable) unless a
 * Wi-Fi stack is actually present. lw_net_wifi_esp.c provides the real ESP-IDF
 * implementation and is only compiled when CONFIG_LW_NET_WIFI_ENABLE is set and
 * esp_wifi.h can be found, so the default build never depends on the C6 stack.
 *
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* How long a single SNTP wait may block before the service reports a failure. */
#ifndef LW_NET_SNTP_TIMEOUT_MS
#define LW_NET_SNTP_TIMEOUT_MS 15000
#endif

struct lw_services;

/* Whether a Wi-Fi adapter was compiled into this image at all. Kept apart from
 * lw_net_esp_wifi_available() on purpose: availability only turns true after the
 * station came up, and coming up is exactly what attaching does, so using
 * availability as the gate for attaching would never open (the radio stays
 * "no-backend" on a build that has one). */
bool lw_net_esp_wifi_built(void);

bool lw_net_esp_wifi_available(void);
bool lw_net_esp_time_available(void);
bool lw_net_esp_audio_available(void);

/* Writes a one-line description of the transport actually compiled in (or why
 * Wi-Fi is missing). Used by the boot log and by the readiness report, so a
 * build that claims Wi-Fi but has no usable host can be told apart from a
 * working one without a scope. Never returns a null terminator-free string. */
void lw_net_esp_wifi_describe(char *buf, size_t len);

/* Reads the ESP32-C6 coprocessor firmware version over the hosted link and
 * writes "major.minor.patch" into buf. READ ONLY: it issues the RPC query and
 * never starts an OTA, so a version mismatch is reported instead of "fixed".
 * Returns false (and writes "unknown") when the link cannot answer. */
bool lw_net_esp_wifi_coprocessor_version(char *buf, size_t len);

void lw_net_esp_wifi_attach(struct lw_services *services);

/* Brings the C6 link up early (called from app_main before the first screen).
 * The SDIO master needs DMA-capable internal buffers; taking them after the UI
 * build fails with "not enough mem" and faults in the card init path. Idempotent,
 * and a no-op in builds without a Wi-Fi adapter. */
void lw_net_esp_wifi_preinit(void);

/* Same bring-up, but the C6 handshake runs on its own task so it can overlap the
 * boot animation and the page build. The caller gives the task settle_ms to take
 * its SDIO DMA out of the internal pool - that is the only part the UI build
 * competes for - and the rest finishes in the background. Returns true if the
 * link was already up when the call returned. */
/* Returns whether startup was scheduled for a zero wait, or ready for a
 * nonzero wait. The running state is available without blocking. */
bool lw_net_esp_wifi_start_async(uint32_t settle_ms);
bool lw_net_esp_wifi_start_pending(void);

/* Waits for the background bring-up, so the caller can publish "wifi ready"
 * once it is actually true instead of guessing at boot. */
bool lw_net_esp_wifi_wait(uint32_t timeout_ms);

/* Resets the C6 and starts the handshake again. A host reset does not reset the
 * coprocessor, so after a run of hard resets the link can stay mute until the
 * cable is pulled; this is the software way back. */
void lw_net_esp_wifi_recover(void);

/* Asks the station whether it is already associated (a hosted slave can keep a
 * credential across reboots). Reports the link as an unsolicited event, so the
 * service layer and the UI never show "not connected" while traffic flows.
 * A build without a Wi-Fi stack implements it as a no-op. */
void lw_net_esp_wifi_probe_connected(void);
void lw_net_esp_time_attach(struct lw_services *services);

bool lw_net_esp_wifi_start_scan(uint32_t generation);
bool lw_net_esp_wifi_start_connect(const char *ssid, const char *password, uint32_t generation);
void lw_net_esp_wifi_stop(void);
void lw_net_esp_wifi_suspend(void);
void lw_net_esp_time_request(void);

#ifdef __cplusplus
}
#endif
