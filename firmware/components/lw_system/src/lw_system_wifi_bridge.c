/* SPDX-License-Identifier: MIT */
#include "lw_system_wifi_bridge.h"

#include <string.h>

#include "lw_net_esp.h"
#include "lw_device_persist.h"

void lw_system_wifi_bridge_init(lw_system_wifi_bridge_t *bridge)
{
    memset(bridge, 0, sizeof(*bridge));
}

static void clear_join(lw_system_wifi_bridge_t *bridge)
{
    bridge->join = LW_WIFI_JOIN_NONE;
    bridge->join_ssid[0] = '\0';
    volatile char *p = bridge->join_password;
    for (size_t i = 0; i < sizeof(bridge->join_password); ++i) p[i] = '\0';
}

static bool enable(void *context, bool enabled)
{
    lw_system_wifi_bridge_t *bridge = context;
    bridge->use_boot_credentials = false;
    bridge->boot_rejoin_cancelled = true;
    if (!enabled) clear_join(bridge);
    return lw_services_wifi_enable(bridge->services, enabled, lw_services_now_ms());
}

static bool scan(void *context)
{
    lw_system_wifi_bridge_t *bridge = context;
    return lw_services_scan(bridge->services, lw_services_now_ms());
}

static bool connect(void *context, const char *ssid, const char *password)
{
    lw_system_wifi_bridge_t *bridge = context;
    if (!lw_services_connect(bridge->services, ssid, password, lw_services_now_ms())) return false;
    bridge->use_boot_credentials = false;
    bridge->boot_rejoin_cancelled = true;
    clear_join(bridge);
    strcpy(bridge->join_ssid, ssid);
    strcpy(bridge->join_password, password != NULL ? password : "");
    bridge->join = LW_WIFI_JOIN_REMEMBER;
    return true;
}

bool lw_system_wifi_bridge_rejoin(lw_system_wifi_bridge_t *bridge)
{
    if (bridge == NULL || bridge->services == NULL || bridge->join != LW_WIFI_JOIN_NONE ||
        bridge->boot_rejoin_cancelled || !lw_device_persist_load_wifi()) return false;
    bridge->use_boot_credentials = true;
    return true;
}

static void finish_boot_read(lw_system_wifi_bridge_t *bridge, uint32_t now_ms)
{
    char ssid[LW_WIFI_SSID_MAX], password[LW_WIFI_PASS_MAX];
    bool found;
    if (!lw_device_persist_take_wifi(ssid, password, &found)) return;
    if (found && bridge->use_boot_credentials && bridge->join == LW_WIFI_JOIN_NONE &&
        lw_services_wifi_enable(bridge->services, true, now_ms)) {
        memcpy(bridge->join_ssid, ssid, sizeof(ssid));
        memcpy(bridge->join_password, password, sizeof(password));
        bridge->join = LW_WIFI_JOIN_RESTORE;
    }
    bridge->use_boot_credentials = false;
    volatile char *p = password;
    for (size_t i = 0; i < sizeof(password); ++i) p[i] = '\0';
}

static bool disconnect(void *context, bool forget)
{
    lw_system_wifi_bridge_t *bridge = context;
    if (forget && !lw_device_persist_forget_wifi()) return false;
    bridge->use_boot_credentials = false;
    bridge->boot_rejoin_cancelled = true;
    clear_join(bridge);
    const bool disconnected = lw_services_disconnect(bridge->services, lw_services_now_ms());
    return disconnected || forget;
}

void lw_system_wifi_bridge_install(lw_system_wifi_bridge_t *bridge, lw_system_backend_t *backend,
                                   lw_services_t *services)
{
    if (!lw_net_esp_wifi_built()) return;
#ifndef ESP_PLATFORM
    (void)lw_device_persist_start();
#endif
    bridge->services = services;
    backend->context = bridge;
    backend->network_available = lw_net_esp_wifi_available();
    backend->wifi_enable = enable;
    backend->wifi_scan = scan;
    backend->wifi_connect = connect;
    backend->wifi_disconnect = disconnect;
}

static lw_wifi_status_t wifi_status(const lw_system_t *system, const lw_net_status_t *snapshot)
{
    if (system->backend.wifi_enable == NULL && !snapshot->wifi_backend) return LW_WIFI_UNSUPPORTED;
    if (snapshot->wifi_start_failed) return LW_WIFI_FAILED;
    if (snapshot->wifi_starting) return LW_WIFI_STARTING;
    if (!snapshot->wifi_enabled) return LW_WIFI_OFF;
    switch (snapshot->wifi_state) {
    case LW_WIFI_ST_SCANNING: return LW_WIFI_SCANNING;
    case LW_WIFI_ST_CONNECTING: return LW_WIFI_CONNECTING;
    case LW_WIFI_ST_CONNECTED: return LW_WIFI_CONNECTED;
    case LW_WIFI_ST_FAILED: return LW_WIFI_FAILED;
    default: return LW_WIFI_IDLE;
    }
}

static void update_join(lw_system_wifi_bridge_t *bridge, lw_net_status_t *snapshot,
                        lw_wifi_status_t state, uint32_t now_ms)
{
    if (bridge->join == LW_WIFI_JOIN_NONE) return;
    if (state == LW_WIFI_OFF || state == LW_WIFI_FAILED || state == LW_WIFI_UNSUPPORTED) {
        clear_join(bridge);
        return;
    }
    if (bridge->join == LW_WIFI_JOIN_RESTORE) {
        if (snapshot->ip[0] != '\0' || state == LW_WIFI_CONNECTING) {
            clear_join(bridge);
        } else if (snapshot->wifi_backend && state == LW_WIFI_IDLE) {
            const bool queued = lw_services_connect(bridge->services, bridge->join_ssid,
                                                     bridge->join_password, now_ms);
            clear_join(bridge);
            if (queued) lw_services_status(bridge->services, now_ms, snapshot);
        }
        return;
    }
    if (snapshot->ip[0] != '\0') {
        if (snapshot->wifi_join_confirmed && strcmp(snapshot->ssid, bridge->join_ssid) == 0) {
            (void)lw_device_persist_save_wifi(bridge->join_ssid, bridge->join_password);
        }
        clear_join(bridge);
    }
}

static lw_wifi_issue_t wifi_issue(const lw_net_status_t *snapshot)
{
    if (snapshot->wifi_start_failed) return LW_WIFI_ISSUE_START;
    switch (snapshot->wifi_error) {
    case LW_WIFI_ERR_SCAN_FAILED: return LW_WIFI_ISSUE_SCAN;
    case LW_WIFI_ERR_AUTH_FAILED: return LW_WIFI_ISSUE_AUTH;
    case LW_WIFI_ERR_NO_AP: return LW_WIFI_ISSUE_NO_AP;
    case LW_WIFI_ERR_DHCP_FAILED:
    case LW_WIFI_ERR_TIMEOUT: return LW_WIFI_ISSUE_TIMEOUT;
    case LW_WIFI_ERR_LINK_LOST: return LW_WIFI_ISSUE_LOST;
    case LW_WIFI_ERR_RETRIES_EXHAUSTED:
    case LW_WIFI_ERR_INTERNAL: return LW_WIFI_ISSUE_CONNECTION;
    default: return LW_WIFI_ISSUE_NONE;
    }
}

static lw_wifi_clock_t wifi_clock(const lw_net_status_t *snapshot)
{
    switch (snapshot->time_state) {
    case LW_TIME_SYNCING: return LW_WIFI_CLOCK_SYNCING;
    case LW_TIME_SYNCED: return LW_WIFI_CLOCK_SYNCED;
    case LW_TIME_STALE: return LW_WIFI_CLOCK_STALE;
    case LW_TIME_FAILED: return LW_WIFI_CLOCK_FAILED;
    default: return LW_WIFI_CLOCK_UNKNOWN;
    }
}

static bool update_scan_list(lw_system_wifi_bridge_t *bridge, lw_system_t *system,
                             const lw_net_status_t *snapshot)
{
    if (!snapshot->wifi_enabled) {
        bridge->scan_generation = snapshot->scan_generation;
        const bool changed = system->network_count != 0;
        system->network_count = 0;
        return changed;
    }
    if (snapshot->wifi_state == LW_WIFI_ST_SCANNING ||
        snapshot->scan_generation == bridge->scan_generation) return false;
    bridge->scan_generation = snapshot->scan_generation;
    if (snapshot->wifi_error == LW_WIFI_ERR_SCAN_FAILED) return false;
    system->network_count = snapshot->ap_count;
    for (unsigned i = 0; i < system->network_count; ++i) {
        const lw_wifi_ap_t *source = &snapshot->aps[i];
        lw_network_t *destination = &system->networks[i];
        memcpy(destination->ssid, source->ssid, sizeof(destination->ssid));
        destination->rssi = source->rssi;
        destination->secured = source->secured;
    }
    return true;
}

void lw_system_wifi_bridge_sync(lw_system_wifi_bridge_t *bridge, lw_system_t *system,
                                uint32_t now_ms)
{
    if (bridge == NULL || system == NULL || bridge->services == NULL) return;
    finish_boot_read(bridge, now_ms);
    lw_net_status_t snapshot;
    lw_services_status(bridge->services, now_ms, &snapshot);
    update_join(bridge, &snapshot, wifi_status(system, &snapshot), now_ms);

    const lw_wifi_status_t state = wifi_status(system, &snapshot);
    const lw_wifi_issue_t issue = wifi_issue(&snapshot);
    const lw_wifi_clock_t clock = wifi_clock(&snapshot);
    const char *ip = state == LW_WIFI_CONNECTED || state == LW_WIFI_SCANNING ? snapshot.ip : "";
    const char *name = state == LW_WIFI_CONNECTED || state == LW_WIFI_CONNECTING || ip[0] ? snapshot.ssid : "";
    bool changed = update_scan_list(bridge, system, &snapshot);
    changed |= state != system->wifi || issue != system->wifi_issue || clock != system->wifi_clock ||
               snapshot.wifi_enabled != system->wifi_enabled || snapshot.wifi_backend != system->backend.network_available ||
               strcmp(name, system->ssid) != 0 || strcmp(ip, system->ip) != 0;
    if (!changed) return;
    system->wifi = state;
    system->wifi_issue = issue;
    system->wifi_clock = clock;
    system->wifi_enabled = snapshot.wifi_enabled;
    system->backend.network_available = snapshot.wifi_backend;
    strcpy(system->ssid, name);
    strcpy(system->ip, ip);
    ++system->revision;
}
