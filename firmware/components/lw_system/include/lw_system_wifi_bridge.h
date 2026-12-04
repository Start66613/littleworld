/* Queue facade requests and copy locked connectivity status on the UI thread.
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "lw_services.h"
#include "lw_system.h"

typedef enum {
    LW_WIFI_JOIN_NONE,
    LW_WIFI_JOIN_RESTORE,
    LW_WIFI_JOIN_REMEMBER,
} lw_wifi_join_t;

typedef struct {
    lw_services_t *services;
    uint32_t scan_generation; /* model scan generation last delivered */
    lw_wifi_join_t join;
    char join_ssid[LW_WIFI_SSID_MAX];
    char join_password[LW_WIFI_PASS_MAX];
} lw_system_wifi_bridge_t;

void lw_system_wifi_bridge_init(lw_system_wifi_bridge_t *bridge);

/* Installs the real adapter when the Wi-Fi profile is compiled in. */
void lw_system_wifi_bridge_install(lw_system_wifi_bridge_t *bridge, lw_system_backend_t *backend,
                                   lw_services_t *services);

/* Reconcile facade and services state. Call regularly on the UI thread
 * (the boot code uses its existing capabilities timer). now_ms is the
 * services clock, lw_services_now_ms(). */
void lw_system_wifi_bridge_sync(lw_system_wifi_bridge_t *bridge, lw_system_t *system,
                                uint32_t now_ms);

/* Enable the radio and schedule the remembered join once the station is ready. */
bool lw_system_wifi_bridge_rejoin(lw_system_wifi_bridge_t *bridge);
