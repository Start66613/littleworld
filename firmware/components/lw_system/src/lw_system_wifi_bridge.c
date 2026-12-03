/* SPDX-License-Identifier: MIT */
#include "lw_system_wifi_bridge.h"

#include <string.h>

#include "lw_net_esp.h"
#include "lw_wifi_store.h"

void lw_system_wifi_bridge_init(lw_system_wifi_bridge_t *bridge)
{
    memset(bridge, 0, sizeof(*bridge));
}

/* Remembers a join only after the link says CONNECTED, and erases it when the
 * user forgets the network. The store owns the flash details; this layer owns
 * the timing. */
static void remember_if_joined(lw_system_wifi_bridge_t *bridge, const lw_net_status_t *snapshot,
                               lw_wifi_status_t state)
{
    if (!bridge->join_pending || state != LW_WIFI_CONNECTED) return;
    if (strcmp(snapshot->ssid, bridge->join_ssid) != 0) return;
    if (lw_wifi_store_save(bridge->join_ssid, bridge->join_password)) {
        bridge->join_pending = false;
    }
}

static bool enable(void *context, bool enabled)
{
    return lw_services_wifi_enable(context, enabled, lw_services_now_ms());
}

bool lw_system_wifi_bridge_scan(void *context)
{
    return context != NULL && lw_services_scan(context, lw_services_now_ms());
}

bool lw_system_wifi_bridge_connect(void *context, const char *ssid, const char *password)
{
    return context != NULL && ssid != NULL &&
           lw_services_connect(context, ssid, password, lw_services_now_ms());
}

bool lw_system_wifi_bridge_rejoin(lw_system_wifi_bridge_t *bridge, lw_services_t *services)
{
    if (bridge == NULL || services == NULL) return false;
    char ssid[LW_WIFI_SSID_MAX];
    char password[LW_WIFI_PASS_MAX];
    if (!lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password))) return false;
    const uint32_t now = lw_services_now_ms();
    if (!lw_services_wifi_enable(services, true, now)) return false;
    if (!lw_services_connect(services, ssid, password, now)) return false;
    strcpy(bridge->join_ssid, ssid);
    strcpy(bridge->join_password, password);
    bridge->join_pending = true;
    return true;
}

bool lw_system_wifi_bridge_disconnect(void *context, bool forget)
{
    if (forget) lw_wifi_store_erase();
    return context != NULL && lw_services_disconnect(context, lw_services_now_ms());
}

void lw_system_wifi_bridge_install(lw_system_backend_t *backend, lw_services_t *services)
{
    backend->context = services;
    if (!lw_net_esp_wifi_built()) return;
    backend->network_available = lw_net_esp_wifi_available();
    backend->wifi_enable = enable;
    backend->wifi_scan = lw_system_wifi_bridge_scan;
    backend->wifi_connect = lw_system_wifi_bridge_connect;
    backend->wifi_disconnect = lw_system_wifi_bridge_disconnect;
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
                                lw_services_t *services, uint32_t now_ms)
{
    if (bridge == NULL || system == NULL || services == NULL) return;
    lw_net_status_t snapshot;
    lw_services_status(services, now_ms, &snapshot);

    const lw_wifi_status_t state = wifi_status(system, &snapshot);
    const lw_wifi_issue_t issue = wifi_issue(&snapshot);
    const lw_wifi_clock_t clock = wifi_clock(&snapshot);
    const char *ip = state == LW_WIFI_CONNECTED || state == LW_WIFI_SCANNING ? snapshot.ip : "";
    const char *name = state == LW_WIFI_CONNECTED || state == LW_WIFI_CONNECTING || ip[0] ? snapshot.ssid : "";
    remember_if_joined(bridge, &snapshot, state);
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
