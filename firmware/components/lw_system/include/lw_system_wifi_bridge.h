/* Queue facade requests and copy locked connectivity status on the UI thread.
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "lw_services.h"
#include "lw_system.h"

typedef struct {
    uint32_t scan_generation; /* model scan generation last delivered */
} lw_system_wifi_bridge_t;

void lw_system_wifi_bridge_init(lw_system_wifi_bridge_t *bridge);

/* Backend callbacks for lw_system_backend_t. The backend context must
 * be the lw_services_t (lw_system_wifi_bridge_install sets it). */
bool lw_system_wifi_bridge_scan(void *context);
bool lw_system_wifi_bridge_connect(void *context, const char *ssid, const char *password);
bool lw_system_wifi_bridge_disconnect(void *context, bool forget);

/* Installs the real adapter when the Wi-Fi profile is compiled in. */
void lw_system_wifi_bridge_install(lw_system_backend_t *backend, lw_services_t *services);

/* Reconcile facade and services state. Call regularly on the UI thread
 * (the boot code uses its existing capabilities timer). now_ms is the
 * services clock, lw_services_now_ms(). */
void lw_system_wifi_bridge_sync(lw_system_wifi_bridge_t *bridge, lw_system_t *system,
                                lw_services_t *services, uint32_t now_ms);
