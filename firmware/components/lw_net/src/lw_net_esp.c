/* Little World - connectivity adapters.
 *
 * Two implementations share this translation unit selection:
 *   - CONFIG_LW_NET_WIFI_ENABLE + esp_wifi.h  -> the real ESP-IDF stack
 *   - otherwise                               -> stubs that report "unavailable"
 *
 * The stub keeps the P4 firmware honest: without the C6 hosted components the
 * UI must show "Wi-Fi 鏈帴绾? instead of pretending to scan.
 *
 * SPDX-License-Identifier: MIT */
#include "lw_net_esp.h"
#include "lw_services.h"

#if defined(ESP_PLATFORM)

#include "esp_log.h"
#include "sdkconfig.h"
#include <stdio.h>

#if CONFIG_LW_NET_WIFI_ENABLE
#if __has_include("esp_wifi.h")
#define LW_NET_HAVE_WIFI 1
#endif
#endif
#if CONFIG_LW_NET_SNTP_ENABLE && defined(LW_NET_HAVE_WIFI)
#if __has_include("esp_netif_sntp.h")
#define LW_NET_HAVE_SNTP 1
#endif
#endif

#endif /* ESP_PLATFORM */

#ifdef LW_NET_HAVE_WIFI

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_timer.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#if CONFIG_ESP_HOSTED_ENABLED
#include "esp_hosted.h"
#endif

static const char *TAG = "lw_net_wifi";
static struct lw_services *s_services;
static atomic_bool s_started;
static atomic_bool s_starting;
static bool s_initialized;
static esp_netif_t *s_station;
/* esp_wifi_start() returns before the station is really up; a scan issued in
 * that gap is accepted and then never answered, which looked exactly like a
 * dead radio on the Wi-Fi page. */
static SemaphoreHandle_t s_sta_ready;
static SemaphoreHandle_t s_sta_down;
/* Event handlers must not run before attach() hands them a services pointer. */
static bool s_handlers;
/* Generation captured when the request was issued. The event handler returns
 * it with the result so the model can drop results of a superseded request. */
static atomic_uint s_request_generation;
static atomic_uint s_scan_generation;
static atomic_uint s_link_epoch;
static atomic_bool s_link_up;
static atomic_bool s_associated;

static uint32_t now_ms_from_timer(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static lw_wifi_error_t map_reason(uint8_t reason)
{
    switch (reason) {
    case WIFI_REASON_NO_AP_FOUND:
        return LW_WIFI_ERR_NO_AP;
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
        return LW_WIFI_ERR_AUTH_FAILED;
    case WIFI_REASON_ASSOC_FAIL:
    case WIFI_REASON_CONNECTION_FAIL:
        return LW_WIFI_ERR_TIMEOUT;
    default:
        return LW_WIFI_ERR_INTERNAL;
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_sta_ready) {
            xSemaphoreGive(s_sta_ready);
        }
        return;
    }
    if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        const wifi_event_sta_scan_done_t *info = data;
        uint16_t count = 0;
        if (esp_wifi_scan_get_ap_num(&count) != ESP_OK || (info != NULL && info->status != 0)) {
            (void)lw_services_wifi_report_scan(s_services, s_scan_generation, NULL, 0, false);
            return;
        }
        ESP_LOGI(TAG, "scan done: %u access point(s), generation %u", (unsigned)count,
                 (unsigned)s_scan_generation);
        if (count > LW_WIFI_MAX_APS) count = LW_WIFI_MAX_APS;
        wifi_ap_record_t records[LW_WIFI_MAX_APS];
        lw_wifi_ap_t aps[LW_WIFI_MAX_APS] = {0};
        const bool read = count == 0 || esp_wifi_scan_get_ap_records(&count, records) == ESP_OK;
        if (read) {
            for (uint16_t i = 0; i < count; i++) {
                memcpy(aps[i].ssid, records[i].ssid, LW_WIFI_SSID_MAX - 1);
                aps[i].rssi = records[i].rssi;
                aps[i].secured = records[i].authmode != WIFI_AUTH_OPEN;
            }
        }
        (void)lw_services_wifi_report_scan(s_services, s_scan_generation, aps, count, read);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        s_associated = true;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *info = data;
        const bool was_up = atomic_exchange(&s_link_up, false);
        const uint32_t generation = s_request_generation;
        ++s_link_epoch;
        s_associated = false;
        if (s_sta_down != NULL) xSemaphoreGive(s_sta_down);
        if (!generation) return;
        const uint32_t now = now_ms_from_timer();
        if (was_up) {
            (void)lw_services_wifi_report_lost(s_services, generation, now);
        } else {
            const lw_wifi_error_t reason = info != NULL ? map_reason(info->reason) : LW_WIFI_ERR_INTERNAL;
            (void)lw_services_wifi_report_failed(s_services, generation, reason, now);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *info = data;
        if (info == NULL || !s_associated) return;
        char ip[16];
        snprintf(ip, sizeof(ip), IPSTR, IP2STR(&info->ip_info.ip));
        if (!atomic_exchange(&s_link_up, true)) ++s_link_epoch;
        (void)lw_services_wifi_report_connected(s_services, s_request_generation, ip, now_ms_from_timer());
    }
}

/* The transport line is built at run time from the hosted Kconfig values, which
 * keeps the pinout visible in the boot log even though every value is a compile
 * constant. It is inlined on purpose: with -ffunction-sections the linker
 * garbage-collects a standalone describe() before the log call can reference it,
 * because the call arguments are constant and GCC folds them away. */
static void log_transport(void)
{
    char line[128];
#if CONFIG_ESP_HOSTED_ENABLED
    snprintf(line, sizeof(line),
             "hosted esp32c6 sdio clk=%d cmd=%d d0=%d d1=%d d2=%d d3=%d rst=%d %dMHz",
             (int)CONFIG_ESP_HOSTED_SDIO_PIN_CLK, (int)CONFIG_ESP_HOSTED_SDIO_PIN_CMD,
             (int)CONFIG_ESP_HOSTED_SDIO_PIN_D0, (int)CONFIG_ESP_HOSTED_SDIO_PIN_D1,
             (int)CONFIG_ESP_HOSTED_SDIO_PIN_D2, (int)CONFIG_ESP_HOSTED_SDIO_PIN_D3,
             (int)CONFIG_ESP_HOSTED_SDIO_GPIO_RESET_SLAVE,
             (int)(CONFIG_ESP_HOSTED_SDIO_CLOCK_FREQ_KHZ / 1000));
#else
    snprintf(line, sizeof(line), "esp_wifi enabled without ESP-Hosted");
#endif
    ESP_LOGI(TAG, "transport: %s", line);
}

/* The startup worker acquires the guard before creation. There is one netif
 * and no second esp_wifi_init while the first station is still starting. */
static bool wifi_bring_up(void)
{
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "netif init: %s", esp_err_to_name(err));
        return false;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "event loop: %s", esp_err_to_name(err));
        return false;
    }
    if (s_sta_ready == NULL) s_sta_ready = xSemaphoreCreateBinary();
    if (s_sta_down == NULL) s_sta_down = xSemaphoreCreateBinary();
    if (s_sta_ready == NULL || s_sta_down == NULL) return false;
    if (s_station == NULL) s_station = esp_netif_create_default_wifi_sta();
    if (s_station == NULL) {
        ESP_LOGE(TAG, "station netif create failed");
        return false;
    }
    if (!s_handlers) {
        esp_event_handler_instance_t wifi_events;
        err = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL, &wifi_events);
        if (err != ESP_OK) return false;
        err = esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL, NULL);
        if (err != ESP_OK) {
            (void)esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_events);
            return false;
        }
        s_handlers = true;
    }
    const uint32_t mark_init = esp_log_timestamp();
    if (!s_initialized) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "wifi init: %s", esp_err_to_name(err));
            return false;
        }
        s_initialized = true;
    }
    const uint32_t mark_start = esp_log_timestamp();
    (void)xSemaphoreTake(s_sta_ready, 0);
    err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) err = esp_wifi_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "station start: %s", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(TAG, "bring-up: wifi_init %u ms, wifi_start %u ms",
             (unsigned)(mark_start - mark_init), (unsigned)(esp_log_timestamp() - mark_start));
    if (xSemaphoreTake(s_sta_ready, pdMS_TO_TICKS(4000)) != pdTRUE) {
        ESP_LOGW(TAG, "station start event timed out");
        (void)esp_wifi_stop();
        return false;
    }
    s_started = true;
    ESP_LOGI(TAG, "station ready");
    return true;
}

static void wifi_task(void *arg)
{
    (void)arg;
    log_transport();
    (void)wifi_bring_up();
    s_starting = false;
    vTaskDeleteWithCaps(NULL);
}

bool lw_net_esp_wifi_start_pending(void)
{
    return s_starting;
}

bool lw_net_esp_wifi_start_async(uint32_t settle_ms)
{
    if (s_started) return true;
    bool idle = false;
    if (atomic_compare_exchange_strong(&s_starting, &idle, true) &&
        xTaskCreateWithCaps(wifi_task, "lw_wifi", 4096, NULL, 5, NULL,
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        s_starting = false;
        ESP_LOGW(TAG, "cannot start the Wi-Fi worker");
        return false;
    }
    return settle_ms > 0 ? lw_net_esp_wifi_wait(settle_ms) : true;
}

void lw_net_esp_wifi_preinit(void)
{
    (void)lw_net_esp_wifi_start_async(6000);
}

/* Recover a link that has stopped answering.
 *
 * The C6 is a separate computer on the other side of SDIO, and a host reset does
 * not reset it: after several hard resets in a row it can be left in a state
 * where the RPC never answers, which shows up as "link did not answer" on the
 * first Wi-Fi open and no way back short of unplugging USB. esp_hosted_slave_reset()
 * toggles the C6 reset line, so the console gets a way to bring it back without
 * touching the cable. */
void lw_net_esp_wifi_recover(void)
{
#if LW_NET_HAVE_WIFI && CONFIG_ESP_HOSTED_ENABLED
    ESP_LOGW(TAG, "recovering the link: resetting the coprocessor");
    s_started = false;
    s_link_up = false;
    s_initialized = false;
    (void)esp_hosted_slave_reset();
    /* Only the slave reset is safe here. esp_hosted_reinit() looks like the
     * obvious follow-up, but calling it at run time rebooted the board ("boot 2,
     * previous crashed after 10391 ms"): the host side tears down tasks that
     * other callers still hold. A transport that is up but whose RPC peer is
     * mute needs the C6 power-cycled, not re-initialised underneath it. */
    vTaskDelay(pdMS_TO_TICKS(1200));
    (void)lw_net_esp_wifi_start_async(0);
#else
    ESP_LOGW(TAG, "recover: this build has no hosted transport");
#endif
}

bool lw_net_esp_wifi_wait(uint32_t timeout_ms)
{
    const uint32_t started = now_ms_from_timer();
    while (s_starting && now_ms_from_timer() - started < timeout_ms) {
        vTaskDelay(pdMS_TO_TICKS(25) + 1);
    }
    return s_started;
}

void lw_net_esp_wifi_attach(struct lw_services *services)
{
    s_services = services;
}

/* The station can already be associated right here, without waiting for the
 * user to press a button: the ESP32-C6 hosted slave may hold the credential of
 * a previous boot. Reporting it as an unsolicited link keeps the UI honest (it
 * shows the real network) and costs nothing when there is none. A build with
 * the station up but the slave silent stays IDLE, which is the accurate state. */
void lw_net_esp_wifi_probe_connected(void)
{
#if CONFIG_ESP_HOSTED_ENABLED
    if (!s_started) {
        return;
    }
    wifi_ap_record_t ap;
    memset(&ap, 0, sizeof(ap));
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK && ap.ssid[0] != '\0') {
        /* ap.ssid is a 32-byte field that may be exactly full, so it is not
         * guaranteed to be NUL terminated. Copy at most 31 bytes and terminate
         * explicitly; strncpy() trips -Wstringop-truncation with -Werror. */
        char ssid[LW_WIFI_SSID_MAX];
        unsigned n = 0;
        while (n + 1u < (unsigned)sizeof(ssid) && n + 1u < (unsigned)sizeof(ap.ssid) && ap.ssid[n] != '\0') {
            ssid[n] = (char)ap.ssid[n];
            n++;
        }
        ssid[n] = '\0';
        /* Also read the address: the UI shows it, and a link with no address is
         * not usable yet (DHCP still running), so reporting it as up would lie. */
        char ip[16];
        ip[0] = '\0';
        esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        esp_netif_ip_info_t info;
        if (netif != NULL && esp_netif_get_ip_info(netif, &info) == ESP_OK && info.ip.addr != 0) {
            snprintf(ip, sizeof(ip), IPSTR, IP2STR(&info.ip));
        }
        s_associated = true;
        if (!atomic_exchange(&s_link_up, true)) ++s_link_epoch;
        s_request_generation = lw_services_wifi_generation(s_services);
        /* LINK_UP, not CONNECTED: this association belongs to a previous boot, so
         * there is no request generation of ours to match. Reporting it as a
         * completed request would be dropped by the model's generation check. */
        lw_services_wifi_report_link_up(s_services, ssid, ip, 0);
        ESP_LOGW(TAG, "hosted slave already associated with '%s' (%s)", ssid, ip[0] != '\0' ? ip : "no address yet");
    }
#endif
}

/* Availability is only claimed once the station really came up. A host built
 * with CONFIG_LW_NET_WIFI_ENABLE but failing esp_wifi_init() (no C6, wrong
 * SDIO pinout, hosted slave missing) would otherwise be reported as "Wi-Fi
 * ready" and the UI would sit on a scanning animation forever. lw_boot.c
 * publishes the capabilities AFTER lw_net_esp_wifi_attach(), so this flag is
 * the honest answer at that moment. */
bool lw_net_esp_wifi_available(void)
{
    return s_started;
}

/* Slot pins must match the P4<->C6 SDIO wiring of the board, not another P4
 * board: esp_hosted's ESP32-P4 defaults are CLK 18 / CMD 19 / D0 14 / D1 15 /
 * D2 16 / D3 17 / RESET 54. They are printed at boot so a wrong pinout is
 * visible in the log instead of looking like a hanging connect. */
void lw_net_esp_wifi_describe(char *buf, size_t len)
{
    if (buf == NULL || len == 0) {
        return;
    }
#if CONFIG_ESP_HOSTED_ENABLED
    snprintf(buf, len,
             "hosted esp32c6 sdio clk=%d cmd=%d d0=%d d1=%d d2=%d d3=%d rst=%d %dMHz",
             CONFIG_ESP_HOSTED_SDIO_PIN_CLK, CONFIG_ESP_HOSTED_SDIO_PIN_CMD,
             CONFIG_ESP_HOSTED_SDIO_PIN_D0, CONFIG_ESP_HOSTED_SDIO_PIN_D1,
             CONFIG_ESP_HOSTED_SDIO_PIN_D2, CONFIG_ESP_HOSTED_SDIO_PIN_D3,
             CONFIG_ESP_HOSTED_SDIO_GPIO_RESET_SLAVE,
             CONFIG_ESP_HOSTED_SDIO_CLOCK_FREQ_KHZ / 1000);
#else
    snprintf(buf, len, "esp_wifi enabled without ESP-Hosted");
#endif
}

bool lw_net_esp_wifi_coprocessor_version(char *buf, size_t len)
{
    if (buf == NULL || len == 0) {
        return false;
    }
    buf[0] = '\0';
#if CONFIG_ESP_HOSTED_ENABLED
    if (!s_started) {
        snprintf(buf, len, "unknown");
        return false;
    }
    esp_hosted_coprocessor_fwver_t ver;
    memset(&ver, 0, sizeof(ver));
    if (esp_hosted_get_coprocessor_fwversion(&ver) != ESP_OK) {
        snprintf(buf, len, "unknown");
        return false;
    }
    snprintf(buf, len, "%u.%u.%u", (unsigned)ver.major1, (unsigned)ver.minor1, (unsigned)ver.patch1);
    return true;
#else
    snprintf(buf, len, "unknown");
    return false;
#endif
}

bool lw_net_esp_wifi_start_scan(uint32_t generation)
{
    if (!s_started) return false;
    s_scan_generation = generation;
    wifi_scan_config_t scan = {0};
    const esp_err_t err = esp_wifi_scan_start(&scan, false);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "scan start refused: %s", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(TAG, "scan started (generation %u)", (unsigned)generation);
    return true;
}

static void disconnect_station(void)
{
    s_request_generation = 0;
    ++s_link_epoch;
    s_link_up = false;
    (void)xSemaphoreTake(s_sta_down, 0);
    const bool was_associated = atomic_exchange(&s_associated, false);
    if (esp_wifi_disconnect() == ESP_OK && was_associated) {
        (void)xSemaphoreTake(s_sta_down, pdMS_TO_TICKS(750));
    }
}

bool lw_net_esp_wifi_start_connect(const char *ssid, const char *password, uint32_t generation)
{
    if (!s_started || ssid == NULL) return false;
    if (s_associated) disconnect_station();
    wifi_config_t config = {0};
    const size_t ssid_len = strlen(ssid);
    const size_t password_len = password != NULL ? strlen(password) : 0;
    if (ssid_len == 0 || ssid_len > sizeof(config.sta.ssid) || password_len > sizeof(config.sta.password)) {
        return false;
    }
    memcpy(config.sta.ssid, ssid, ssid_len);
    if (password_len) memcpy(config.sta.password, password, password_len);
    const esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &config);
    volatile uint8_t *secret = config.sta.password;
    for (size_t i = 0; i < sizeof(config.sta.password); ++i) secret[i] = 0;
    if (err != ESP_OK) return false;
    s_request_generation = generation;
    return esp_wifi_connect() == ESP_OK;
}

void lw_net_esp_wifi_stop(void)
{
    if (!s_started) return;
    (void)esp_wifi_scan_stop();
    disconnect_station();
}

void lw_net_esp_wifi_suspend(void)
{
    if (!s_started) return;
    lw_net_esp_wifi_stop();
    const esp_err_t err = esp_wifi_stop();
    if (err == ESP_OK || err == ESP_ERR_WIFI_NOT_STARTED) s_started = false;
}

#else /* no Wi-Fi stack */

bool lw_net_esp_wifi_available(void)
{
    return false;
}

void lw_net_esp_wifi_probe_connected(void)
{
}

void lw_net_esp_wifi_describe(char *buf, size_t len)
{
    if (buf != NULL && len > 0) {
        snprintf(buf, len, "CONFIG_LW_NET_WIFI_ENABLE is off in this build");
    }
}

bool lw_net_esp_wifi_coprocessor_version(char *buf, size_t len)
{
    if (buf != NULL && len > 0) {
        snprintf(buf, len, "unknown");
    }
    return false;
}

void lw_net_esp_wifi_attach(struct lw_services *services)
{
    (void)services;
}

void lw_net_esp_wifi_preinit(void)
{
}

bool lw_net_esp_wifi_start_scan(uint32_t generation)
{
    (void)generation;
    return false;
}

bool lw_net_esp_wifi_start_connect(const char *ssid, const char *password, uint32_t generation)
{
    (void)generation;
    (void)ssid;
    (void)password;
    return false;
}

void lw_net_esp_wifi_stop(void)
{
}

void lw_net_esp_wifi_suspend(void)
{
}

#endif /* LW_NET_HAVE_WIFI */

#ifndef LW_NET_HAVE_WIFI
/* Images built without the radio still run the same boot sequence; these two
 * calls exist so lw_boot.c does not need a #if around them. They report "there
 * is no link", which is exactly true here. */
bool lw_net_esp_wifi_start_async(uint32_t settle_ms)
{
    (void)settle_ms;
    return false;
}

bool lw_net_esp_wifi_start_pending(void) { return false; }

bool lw_net_esp_wifi_wait(uint32_t timeout_ms)
{
    (void)timeout_ms;
    return false;
}
#endif

/* Compile-time answer, valid in both branches: a hosted build has esp_wifi.h,
 * the fallback build does not. */
bool lw_net_esp_wifi_built(void)
{
#if CONFIG_LW_NET_WIFI_ENABLE && __has_include("esp_wifi.h")
    return true;
#else
    return false;
#endif
}

#ifdef LW_NET_HAVE_SNTP

#include <time.h>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_netif_sntp.h"

static const char *TAG_SNTP = "lw_net_sntp";
static struct lw_services *s_time_services;
static atomic_flag s_time_waiting = ATOMIC_FLAG_INIT;

bool lw_net_esp_time_available(void)
{
    return true;
}

void lw_net_esp_time_attach(struct lw_services *services)
{
    /* Wi-Fi starts on demand. Even SNTP init with start=false enters
     * lwIP, whose TCP/IP task has not been initialized at boot here. */
    s_time_services = services;
}

static int64_t sync_from_server(const char *server, unsigned epoch)
{
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(server);
    const esp_err_t started = esp_netif_sntp_init(&config);
    if (started != ESP_OK) {
        ESP_LOGW(TAG_SNTP, "SNTP init: %s", esp_err_to_name(started));
        return 0;
    }
    /* A separate wait for each host ensures that an unreachable first route
     * does not spend the full service deadline before we try the other. */
    enum { WAIT_SLICE_MS = 200, SERVER_TIMEOUT_MS = 7200 };
    int64_t utc = 0;
    for (unsigned waited = 0; waited < SERVER_TIMEOUT_MS && s_link_up && s_link_epoch == epoch;
         waited += WAIT_SLICE_MS) {
        if (esp_netif_sntp_sync_wait(pdMS_TO_TICKS(WAIT_SLICE_MS)) == ESP_OK) {
            utc = (int64_t)time(NULL);
            break;
        }
    }
    esp_netif_sntp_deinit();
    return utc;
}

static void sntp_report(int64_t utc, bool ok)
{
    if (s_time_services != NULL) {
        lw_services_time_report_sync(s_time_services, utc, ok, now_ms_from_timer());
    }
}

/* Prepare and wait off both the LVGL and the service timer tasks. */
static void sntp_wait_task(void *arg)
{
    (void)arg;
    const unsigned epoch = s_link_epoch;
    const char *const servers[] = {"ntp.aliyun.com", "pool.ntp.org"};
    int64_t utc = 0;
    for (unsigned i = 0; i < sizeof(servers) / sizeof(servers[0]) &&
                         s_link_up && s_link_epoch == epoch && utc <= 1700000000LL; ++i) {
        utc = sync_from_server(servers[i], epoch);
    }
    const bool same_link = s_link_up && s_link_epoch == epoch;
    if (same_link && utc <= 1700000000LL) ESP_LOGW(TAG_SNTP, "no time response before the deadline");
    if (same_link) sntp_report(utc, utc > 1700000000LL);
    atomic_flag_clear(&s_time_waiting);
    vTaskDelete(NULL);
}

void lw_net_esp_time_request(void)
{
    if (!s_link_up) {
        sntp_report(0, false);
        return;
    }
    if (atomic_flag_test_and_set(&s_time_waiting)) {
        return;
    }
    if (xTaskCreate(sntp_wait_task, "lw_sntp", 4096, NULL, 4, NULL) != pdPASS) {
        atomic_flag_clear(&s_time_waiting);
        ESP_LOGW(TAG_SNTP, "cannot start the sync task");
        sntp_report(0, false);
    }
}

#else /* no SNTP */

bool lw_net_esp_time_available(void)
{
    return false;
}

void lw_net_esp_time_attach(struct lw_services *services)
{
    (void)services;
}

void lw_net_esp_time_request(void)
{
}

#endif /* LW_NET_HAVE_SNTP */

bool lw_net_esp_audio_available(void)
{
    /* The ES8311 path is probed by the BSP in lw_hw_begin(); the audio model is
     * driven by that result in the boot code, not by this adapter. */
    return false;
}
