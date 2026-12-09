/* Host tests for the lw_system <-> lw_net Wi-Fi bridge (Wi-Fi landing,
 * 2026-11-09). The facade and the services are driven exactly the way
 * lw_boot.c drives them on the board: requests through the facade's
 * backend callbacks, the services polled on their own clock, outcomes
 * reported through the adapter report API, and the bridge synced on
 * the "UI thread" afterwards.
 *
 * The host stub lets this suite simulate a radio appearing after init and
 * records the adapter calls the services subsequently issue.
 *
 * Pure C, no ESP-IDF or LVGL dependency. SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include "lw_services.h"
#include "lw_system.h"
#include "lw_system_wifi_bridge.h"
#include "lw_wifi.h"
#include "lw_wifi_store.h"

/* Recorded by tests/host/lw_net_esp_stub.c. */
extern bool lw_net_esp_stub_wifi_present;
extern bool lw_net_esp_stub_wifi_compiled;
extern bool lw_net_esp_stub_wifi_starting;
extern int lw_net_esp_stub_start_calls;
extern int lw_net_esp_stub_suspend_calls;
extern int lw_net_esp_stub_scan_calls;
extern int lw_net_esp_stub_connect_calls;
extern int lw_net_esp_stub_stop_calls;
extern char lw_net_esp_stub_last_ssid[33];
extern char lw_net_esp_stub_last_password[65];

static int g_checks;
static int g_failures;
static const char *g_case = "";

static void begin(const char *name) { g_case = name; }

static void check(int condition, const char *what)
{
    g_checks++;
    if (!condition) {
        g_failures++;
        printf("FAIL [%s] %s\n", g_case, what);
    }
}

static void check_str(const char *actual, const char *expected, const char *what)
{
    g_checks++;
    if (strcmp(actual, expected) != 0) {
        g_failures++;
        printf("FAIL [%s] %s: got \"%s\", want \"%s\"\n", g_case, what, actual, expected);
    }
}

typedef struct {
    lw_services_t svc;
    lw_system_t sys;
    lw_system_wifi_bridge_t bridge;
} fixture_t;

static void fixture_start(fixture_t *f, uint32_t now_ms, bool compiled, bool ready)
{
    memset(f, 0, sizeof(*f));
    lw_net_esp_stub_wifi_compiled = compiled;
    lw_net_esp_stub_wifi_present = ready;
    lw_net_esp_stub_wifi_starting = false;
    lw_services_init(&f->svc);
    lw_services_start(&f->svc, now_ms);
    lw_system_backend_t backend = {0};
    lw_system_wifi_bridge_init(&f->bridge);
    lw_system_wifi_bridge_install(&f->bridge, &backend, &f->svc);
    lw_system_init(&f->sys, &backend);
    lw_services_poll(&f->svc, now_ms);
    lw_system_wifi_bridge_sync(&f->bridge, &f->sys, now_ms);
}

static void fixture_init(fixture_t *f, uint32_t now_ms)
{
    fixture_start(f, now_ms, true, true);
}

static void poll(fixture_t *f, uint32_t now_ms) { lw_services_poll(&f->svc, now_ms); }
static void sync(fixture_t *f, uint32_t now_ms)
{
    lw_system_wifi_bridge_sync(&f->bridge, &f->sys, now_ms);
}

/* Scan through the facade and deliver two APs; ends with the facade
 * back at IDLE holding the list. Shared by the connect cases. */
static void scan_two_aps(fixture_t *f, uint32_t now_ms)
{
    int scans_before = lw_net_esp_stub_scan_calls;
    poll(f, now_ms);
    check(lw_system_wifi_scan(&f->sys), "facade scan accepted");
    check(f->sys.wifi == LW_WIFI_SCANNING, "facade scanning");
    check(lw_net_esp_stub_scan_calls == scans_before, "UI scan callback never enters the adapter");
    poll(f, now_ms + 5);
    check(lw_net_esp_stub_scan_calls == scans_before + 1, "the worker asks the adapter to scan once");

    lw_wifi_ap_t aps[2];
    memset(aps, 0, sizeof(aps));
    strncpy(aps[0].ssid, "HomeNet", sizeof(aps[0].ssid) - 1);
    aps[0].rssi = -52;
    aps[0].secured = true;
    strncpy(aps[1].ssid, "Cafe", sizeof(aps[1].ssid) - 1);
    aps[1].rssi = -71;
    aps[1].secured = false;

    uint32_t gen = lw_services_scan_generation(&f->svc);
    check(lw_services_wifi_report_scan(&f->svc, gen, aps, 2, true), "scan result queued");
    poll(f, now_ms + 10);
    sync(f, now_ms + 10);
    check(f->sys.wifi == LW_WIFI_IDLE, "facade idle after scan");
    check(f->sys.network_count == 2, "both APs delivered");
    check_str(f->sys.networks[0].ssid, "HomeNet", "first AP ssid");
    check(f->sys.networks[0].rssi == -52, "first AP rssi");
    check(f->sys.networks[0].secured, "first AP secured");
    check_str(f->sys.networks[1].ssid, "Cafe", "second AP ssid");
    check(!f->sys.networks[1].secured, "second AP open");
}

/* 40 characters: longer than an SSID, well inside the 63 the UI and
 * the model accept. Regression bait for the services action queue,
 * which used to copy the password into a 33-byte buffer. */
static const char *LONG_PASSWORD = "0123456789abcdef0123456789abcdef01234567";

static void test_availability(void)
{
    begin("bridge/availability");
    fixture_t f;
    const int starts_before = lw_net_esp_stub_start_calls;
    fixture_start(&f, 1000, true, false);
    check(f.sys.wifi == LW_WIFI_OFF, "deferred radio is off after boot");
    check(lw_net_esp_stub_start_calls == starts_before, "boot and the first UI sync do not start the radio");
    check(!lw_system_wifi_scan(&f.sys), "scan refused while the radio is disabled");

    fixture_start(&f, 1000, false, false);
    check(f.sys.wifi == LW_WIFI_UNSUPPORTED, "offline facade stays unsupported");
    check(!lw_system_wifi_scan(&f.sys), "offline facade refuses a scan");
}

static void test_deferred_startup(void)
{
    begin("bridge/deferred-startup");
    fixture_t f;
    fixture_start(&f, 1000, true, false);
    const int starts_before = lw_net_esp_stub_start_calls;
    const int scans_before = lw_net_esp_stub_scan_calls;
    lw_system_wifi_enable(&f.sys, true);
    check(f.sys.wifi == LW_WIFI_STARTING, "UI enters starting immediately");
    check(lw_system_wifi_scan(&f.sys), "queue a scan behind the startup");
    check(lw_net_esp_stub_start_calls == starts_before && lw_net_esp_stub_scan_calls == scans_before,
          "radio enable and scan return without adapter calls");
    poll(&f, 1100);
    sync(&f, 1100);
    check(lw_net_esp_stub_start_calls == starts_before + 1, "the worker schedules one startup");
    poll(&f, 1200);
    sync(&f, 1200);
    check(f.sys.wifi == LW_WIFI_STARTING && lw_net_esp_stub_scan_calls == scans_before,
          "pending startup keeps the UI honest and defers the scan");
    lw_net_esp_stub_wifi_present = true;
    lw_net_esp_stub_wifi_starting = false;
    poll(&f, 1300);
    sync(&f, 1300);
    check(f.sys.wifi == LW_WIFI_SCANNING && lw_net_esp_stub_scan_calls == scans_before + 1,
          "station ready starts the queued scan once");
    const uint32_t gen = lw_services_scan_generation(&f.svc);
    check(lw_services_wifi_report_scan(&f.svc, gen, NULL, 0, true), "zero APs is a successful empty result");
    poll(&f, 1400);
    sync(&f, 1400);
    check(f.sys.wifi == LW_WIFI_IDLE && f.sys.network_count == 0 && f.sys.wifi_issue == LW_WIFI_ISSUE_NONE,
          "empty discovery settles without a false scan error");

    fixture_start(&f, 2000, true, false);
    lw_system_wifi_enable(&f.sys, true);
    (void)lw_system_wifi_scan(&f.sys);
    poll(&f, 2100);
    lw_net_esp_stub_wifi_starting = false;
    poll(&f, 2200);
    sync(&f, 2200);
    check(f.sys.wifi == LW_WIFI_FAILED && !f.sys.wifi_enabled && f.sys.wifi_issue == LW_WIFI_ISSUE_START,
          "startup failure enables an explicit retry");
    const int retries_before = lw_net_esp_stub_start_calls;
    lw_system_wifi_enable(&f.sys, true);
    poll(&f, 2300);
    check(lw_net_esp_stub_start_calls == retries_before + 1, "retry schedules a new startup");
    lw_system_wifi_enable(&f.sys, false);
    lw_net_esp_stub_wifi_starting = false;
    lw_net_esp_stub_wifi_present = true;
    const int suspends_before = lw_net_esp_stub_suspend_calls;
    poll(&f, 2400);
    sync(&f, 2400);
    check(f.sys.wifi == LW_WIFI_OFF && lw_net_esp_stub_suspend_calls == suspends_before + 1,
          "a late driver result after cancellation is powered back down");
}

static void test_scan_connect_linkloss_reconnect(void)
{
    begin("bridge/scan-connect-reconnect");
    fixture_t f;
    fixture_init(&f, 1000);
    check(f.sys.wifi == LW_WIFI_IDLE, "facade idle at boot");
    check(f.sys.wifi_enabled, "facade switch on at boot");
    check(lw_wifi_state(&f.svc.wifi) == LW_WIFI_ST_IDLE, "sync enabled the radio");
    check(LONG_PASSWORD[40] == '\0', "long password is 40 chars");

    scan_two_aps(&f, 1100);

    /* Connect through the facade, as the password panel does. */
    poll(&f, 2000);
    check(lw_system_wifi_connect(&f.sys, 0, LONG_PASSWORD), "facade connect accepted");
    check(f.sys.wifi == LW_WIFI_CONNECTING, "facade connecting");
    check(lw_net_esp_stub_connect_calls == 0, "UI connect callback never enters the adapter");
    poll(&f, 2050);
    check(lw_net_esp_stub_connect_calls == 1, "adapter asked to connect once by worker");
    check_str(lw_net_esp_stub_last_ssid, "HomeNet", "adapter got the ssid");
    check_str(lw_net_esp_stub_last_password, LONG_PASSWORD, "password reaches adapter intact");

    uint32_t gen = lw_services_wifi_generation(&f.svc);
    check(lw_services_wifi_report_connected(&f.svc, gen, "192.168.1.8", 2100), "connect result queued");
    poll(&f, 2100);
    sync(&f, 2100);
    check(f.sys.wifi == LW_WIFI_CONNECTED, "facade connected");
    check_str(f.sys.ssid, "HomeNet", "facade shows the ssid");

    /* The link drops: the facade must not sit on "connected". */
    check(lw_services_wifi_report_lost(&f.svc, gen, 5000), "link loss queued");
    poll(&f, 5000);
    check(lw_wifi_state(&f.svc.wifi) == LW_WIFI_ST_IDLE, "model idle, reconnect scheduled");
    sync(&f, 5000);
    check(f.sys.wifi == LW_WIFI_IDLE, "facade mirrors the loss");
    check(f.sys.ssid[0] == '\0', "facade ssid cleared");

    /* The model's backoff expires inside the poll: a fresh connect
     * action goes to the adapter with the stored credentials, but the
     * facade reflects the fresh attempt right away. */
    poll(&f, 5000 + LW_WIFI_BACKOFF_MS);
    check(lw_wifi_state(&f.svc.wifi) == LW_WIFI_ST_CONNECTING, "model reconnecting");
    check(lw_net_esp_stub_connect_calls == 2, "adapter asked to reconnect");
    check_str(lw_net_esp_stub_last_password, LONG_PASSWORD, "reconnect reuses the password");
    sync(&f, 5000 + LW_WIFI_BACKOFF_MS);
    check(f.sys.wifi == LW_WIFI_CONNECTING, "facade displays the retry in flight");

    uint32_t gen2 = lw_services_wifi_generation(&f.svc);
    check(lw_services_wifi_report_connected(&f.svc, gen2, "192.168.1.9", 7200), "reconnect result queued");
    poll(&f, 7200);
    sync(&f, 7200);
    check(f.sys.wifi == LW_WIFI_CONNECTED, "facade back up after auto reconnect");
    check_str(f.sys.ssid, "HomeNet", "facade ssid restored");
}

static void test_connect_failure(void)
{
    begin("bridge/connect-failure");
    fixture_t f;
    fixture_init(&f, 1000);
    scan_two_aps(&f, 1100);

    poll(&f, 2000);
    check(lw_system_wifi_connect(&f.sys, 0, "wrong-password"), "facade connect accepted");
    uint32_t gen = lw_services_wifi_generation(&f.svc);
    /* Authentication failures are not retryable: the model settles in
     * FAILED at once, and the facade must show the failure panel. */
    check(lw_services_wifi_report_failed(&f.svc, gen, LW_WIFI_ERR_AUTH_FAILED, 2100), "failure queued");
    poll(&f, 2100);
    check(lw_wifi_state(&f.svc.wifi) == LW_WIFI_ST_FAILED, "model failed");
    sync(&f, 2100);
    check(f.sys.wifi == LW_WIFI_FAILED, "facade shows the failure");
    check(f.sys.wifi_issue == LW_WIFI_ISSUE_AUTH, "authentication failure is distinguished from a missing AP");
    check(!lw_wifi_credentials_held(&f.svc.wifi), "terminal authentication failure discards the secret");
    check(f.sys.ssid[0] == '\0', "facade ssid cleared on failure");
}

static void test_probe_link_up(void)
{
    begin("bridge/probe-link-up");
    fixture_t f;
    fixture_init(&f, 1000);
    check(f.sys.wifi == LW_WIFI_IDLE, "facade idle before the probe");

    /* The C6 kept the association across a P4 reboot; the services
     * probe surfaces it as a link-up report with no request of ours. */
    check(lw_services_wifi_report_link_up(&f.svc, "KeptNet", "192.168.1.20", 3000), "link-up queued");
    poll(&f, 3000);
    check(lw_wifi_state(&f.svc.wifi) == LW_WIFI_ST_CONNECTED, "model connected via probe");
    sync(&f, 3000);
    check(f.sys.wifi == LW_WIFI_CONNECTED, "facade shows the kept link");
    check_str(f.sys.ssid, "KeptNet", "facade shows the kept ssid");
}

static void test_enable_switch(void)
{
    begin("bridge/enable-switch");
    fixture_t f;
    fixture_init(&f, 1000);

    const int stops_before = lw_net_esp_stub_suspend_calls;
    lw_system_wifi_enable(&f.sys, false);
    check(f.sys.wifi == LW_WIFI_OFF, "facade off");
    check(lw_net_esp_stub_suspend_calls == stops_before, "off callback never enters the adapter");
    poll(&f, 1100);
    sync(&f, 1100);
    check(lw_net_esp_stub_suspend_calls == stops_before + 1, "worker powers down the station");
    check(!f.svc.wifi.enabled, "radio disabled");
    check(lw_wifi_state(&f.svc.wifi) == LW_WIFI_ST_OFF, "model off");

    poll(&f, 1150);
    sync(&f, 1150);
    lw_system_wifi_enable(&f.sys, true);
    check(f.sys.wifi == LW_WIFI_STARTING, "restart is asynchronous");
    poll(&f, 1200);
    lw_net_esp_stub_wifi_present = true;
    lw_net_esp_stub_wifi_starting = false;
    poll(&f, 1300);
    sync(&f, 1300);
    check(f.svc.wifi.enabled, "radio re-enabled after startup");
    check(lw_wifi_state(&f.svc.wifi) == LW_WIFI_ST_IDLE, "model idle again");
    check(lw_system_wifi_scan(&f.sys), "scan works after re-enable");
}


/* The gift remembers the network it joined, so a reboot does not ask for the
 * password again. These cases pin the three behaviours that matter: a joined
 * network survives, "forget" really erases it, and nothing is written when the
 * link never reached CONNECTED. */
static void test_remembered_network(void)
{
    begin("remembered network");
    lw_wifi_store_erase();
    char ssid[33];
    char password[65];
    check(!lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)),
          "nothing is remembered before a join");
    check(lw_wifi_store_save("TestOpen", ""), "an open network can be saved");
    check(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)) &&
              strcmp(ssid, "TestOpen") == 0 && password[0] == '\0',
          "it loads back with the empty password intact");
    check(lw_wifi_store_save("TestSecured", "secret123"), "a secured network can be saved");
    check(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)) &&
              strcmp(password, "secret123") == 0,
          "the password survives the round trip");
    /* A short buffer must fail rather than truncate: a truncated password
     * would fail authentication with no explanation. */
    check(!lw_wifi_store_load(ssid, 4, password, sizeof(password)),
          "a buffer that is too small is refused");
    check(!lw_wifi_store_save("", "x"), "an empty SSID is not stored");
    const char *const full_ssid = "12345678901234567890123456789012";
    const char *const full_password = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    check(lw_wifi_store_save(full_ssid, full_password), "the largest valid fields fit one record");
    check(!lw_wifi_store_save("123456789012345678901234567890123", "long-network"),
          "an overlong SSID cannot replace the record");
    check(!lw_wifi_store_save("TestSecured",
                              "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef0"),
          "an overlong password cannot replace the record");
    check(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)) &&
              strcmp(ssid, full_ssid) == 0 && strcmp(password, full_password) == 0,
          "rejected writes preserve both fields of the prior record");
}

static void test_forget_erases(void)
{
    begin("forget erases");
    fixture_t f;
    fixture_init(&f, 1000);
    lw_wifi_store_erase();
    (void)lw_wifi_store_save("HomeNet", "test-pass");
    check(lw_services_wifi_report_link_up(&f.svc, "HomeNet", "192.0.2.8", 1100), "existing link queued");
    poll(&f, 1100);
    sync(&f, 1100);
    check(lw_system_wifi_disconnect(&f.sys, true), "facade forget succeeds");
    check(lw_services_wifi_report_link_up(&f.svc, "HomeNet", "192.0.2.8", 1100), "late probe queued");
    const int stops = lw_net_esp_stub_stop_calls;
    poll(&f, 1200);
    sync(&f, 1200);
    check(f.sys.wifi == LW_WIFI_IDLE && lw_net_esp_stub_stop_calls == stops + 1,
          "late probe cannot undo the disconnect");
    char ssid[33];
    char password[65];
    check(!lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)),
          "forgetting drops the stored network");
}

static void test_rejoin_needs_a_memory(void)
{
    begin("rejoin");
    lw_wifi_store_erase();
    fixture_t f;
    fixture_start(&f, 1000, true, false);
    check(lw_system_wifi_bridge_rejoin(&f.bridge), "boot schedules storage inspection");
    sync(&f, 1000);
    check(f.bridge.join == LW_WIFI_JOIN_NONE && !f.bridge.use_boot_credentials,
          "empty storage does not enable the radio");
}

static void test_manual_join_is_saved_after_dhcp(void)
{
    begin("remember a manual join after DHCP");
    fixture_t f;
    fixture_init(&f, 1000);
    lw_wifi_store_erase();
    check(lw_wifi_store_save("PriorTestNet", "prior-test-pass"), "seed the previous verified network");
    scan_two_aps(&f, 1100);

    check(lw_system_wifi_connect(&f.sys, 0, "wrong-password"), "queue first join");
    poll(&f, 1200);
    uint32_t generation = lw_services_wifi_generation(&f.svc);
    check(lw_services_wifi_report_failed(&f.svc, generation, LW_WIFI_ERR_AUTH_FAILED, 1250), "queue auth failure");
    poll(&f, 1250);
    sync(&f, 1250);
    char ssid[LW_WIFI_SSID_MAX];
    char password[LW_WIFI_PASS_MAX];
    check(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)) &&
              strcmp(ssid, "PriorTestNet") == 0 && strcmp(password, "prior-test-pass") == 0,
          "auth failure preserves the previous verified network");

    check(lw_system_wifi_connect(&f.sys, 0, LONG_PASSWORD), "queue second join");
    poll(&f, 1300);
    generation = lw_services_wifi_generation(&f.svc);
    (void)lw_services_wifi_report_connected(&f.svc, generation, "", 1350);
    poll(&f, 1350);
    sync(&f, 1350);
    check(f.sys.wifi == LW_WIFI_CONNECTING && f.sys.ip[0] == '\0',
          "a report without a DHCP address cannot show connected");
    check(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)) &&
              strcmp(ssid, "PriorTestNet") == 0,
          "a report without a DHCP address cannot replace the previous network");

    check(lw_services_wifi_report_connected(&f.svc, generation, "192.0.2.9", 1400), "queue DHCP address");
    poll(&f, 1400);
    sync(&f, 1400);
    check(f.sys.wifi == LW_WIFI_CONNECTED, "address completes the connection");
    check(lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)) &&
              strcmp(ssid, "HomeNet") == 0 && strcmp(password, LONG_PASSWORD) == 0,
          "the last DHCP-confirmed manual join survives a reboot");
}

static void test_rejoin_waits_for_radio(void)
{
    begin("cold boot rejoin waits for the station");
    fixture_t f;
    fixture_start(&f, 1000, true, false);
    check(lw_wifi_store_save("TestRemembered", ""), "seed an open test network");
    const int connects = lw_net_esp_stub_connect_calls;
    check(lw_system_wifi_bridge_rejoin(&f.bridge), "defer the remembered join");
    sync(&f, 1000);
    poll(&f, 1100);
    sync(&f, 1100);
    check(f.sys.wifi == LW_WIFI_STARTING && lw_net_esp_stub_connect_calls == connects,
          "no connection while the station is still starting");
    lw_net_esp_stub_wifi_present = true;
    lw_net_esp_stub_wifi_starting = false;
    poll(&f, 1200);
    sync(&f, 1200);
    poll(&f, 1300);
    sync(&f, 1300);
    check(f.sys.wifi == LW_WIFI_CONNECTING && lw_net_esp_stub_connect_calls == connects + 1,
          "the ready station gets exactly one remembered join");
    check(strcmp(lw_net_esp_stub_last_ssid, "TestRemembered") == 0 && lw_net_esp_stub_last_password[0] == '\0',
          "the remembered open network reaches the adapter");
    const uint32_t generation = lw_services_wifi_generation(&f.svc);
    check(lw_services_wifi_report_connected(&f.svc, generation, "192.0.2.21", 1400), "queue the open lease");
    poll(&f, 1400);
    sync(&f, 1400);
    check(lw_services_wifi_report_lost(&f.svc, generation, 1500), "queue a link loss after DHCP");
    poll(&f, 1500);
    poll(&f, 1500 + LW_WIFI_BACKOFF_MS);
    sync(&f, 1500 + LW_WIFI_BACKOFF_MS);
    check(f.sys.wifi == LW_WIFI_CONNECTING && lw_net_esp_stub_connect_calls == connects + 2 &&
              lw_net_esp_stub_last_password[0] == '\0',
          "the open network retries without inventing a password");
}

static void test_passive_link_does_not_verify_password(void)
{
    begin("passive link cannot verify a manual password");
    fixture_t f;
    fixture_init(&f, 1000);
    lw_wifi_store_erase();
    scan_two_aps(&f, 1100);
    check(lw_system_wifi_connect(&f.sys, 0, "wrong-password"), "queue the new password");
    poll(&f, 1200);
    const uint32_t generation = lw_services_wifi_generation(&f.svc);
    check(lw_services_wifi_report_lost(&f.svc, generation, 1250), "queue the lost attempt");
    check(lw_services_wifi_report_link_up(&f.svc, "HomeNet", "192.0.2.20", 1250), "queue the passive same-SSID link");
    poll(&f, 1250);
    sync(&f, 1250);
    char ssid[LW_WIFI_SSID_MAX];
    char password[LW_WIFI_PASS_MAX];
    check(f.sys.wifi == LW_WIFI_CONNECTED, "the real passive link is visible");
    check(!lw_wifi_store_load(ssid, sizeof(ssid), password, sizeof(password)),
          "the passive link does not save a password");
}

static void test_startup_rejoin_can_be_cancelled(void)
{
    begin("turning Wi-Fi off cancels the startup join");
    fixture_t f;
    fixture_start(&f, 1000, true, false);
    check(lw_wifi_store_save("TestRemembered", "test-pass"), "seed a remembered network");
    const int connects = lw_net_esp_stub_connect_calls;
    check(lw_system_wifi_bridge_rejoin(&f.bridge), "defer the remembered join");
    sync(&f, 1000);
    poll(&f, 1100);
    sync(&f, 1100);
    lw_system_wifi_enable(&f.sys, false);
    lw_net_esp_stub_wifi_present = true;
    lw_net_esp_stub_wifi_starting = false;
    poll(&f, 1200);
    sync(&f, 1200);
    lw_system_wifi_enable(&f.sys, true);
    poll(&f, 1300);
    lw_net_esp_stub_wifi_present = true;
    lw_net_esp_stub_wifi_starting = false;
    poll(&f, 1400);
    sync(&f, 1400);
    poll(&f, 1500);
    check(lw_net_esp_stub_connect_calls == connects, "the cancelled startup join stays cancelled");
}

int main(void)
{
    test_availability();
    test_deferred_startup();
    test_scan_connect_linkloss_reconnect();
    test_connect_failure();
    test_probe_link_up();
    test_enable_switch();
    test_remembered_network();
    test_forget_erases();
    test_rejoin_needs_a_memory();
    test_manual_join_is_saved_after_dhcp();
    test_rejoin_waits_for_radio();
    test_passive_link_does_not_verify_password();
    test_startup_rejoin_can_be_cancelled();
    printf("Wi-Fi bridge: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
