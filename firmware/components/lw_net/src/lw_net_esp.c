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
static bool s_started;
/* esp_wifi_start() returns before the station is really up; a scan issued in
 * that gap is accepted and then never answered, which looked exactly like a
 * dead radio on the Wi-Fi page. */
static SemaphoreHandle_t s_sta_ready;
/* Event handlers must not run before attach() hands them a services pointer. */
static bool s_handlers;
/* Generation captured when the request was issued. The event handler returns
 * it with the result so the model can drop results of a superseded request. */
static uint32_t s_request_generation;
static uint32_t s_scan_generation;
static atomic_bool s_link_up;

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
        uint16_t count = 0;
        esp_wifi_scan_get_ap_num(&count);
        ESP_LOGI(TAG, "scan done: %u access point(s), generation %u", (unsigned)count,
                 (unsigned)s_scan_generation);
        if (count > LW_WIFI_MAX_APS) {
            count = LW_WIFI_MAX_APS;
        }
        wifi_ap_record_t records[LW_WIFI_MAX_APS];
        if (count > 0 && esp_wifi_scan_get_ap_records(&count, records) == ESP_OK) {
            lw_wifi_ap_t aps[LW_WIFI_MAX_APS];
            memset(aps, 0, sizeof(aps));
            for (uint16_t i = 0; i < count; i++) {
                strncpy(aps[i].ssid, (const char *)records[i].ssid, LW_WIFI_SSID_MAX - 1);
                aps[i].rssi = records[i].rssi;
                aps[i].secured = records[i].authmode != WIFI_AUTH_OPEN;
            }
            lw_services_wifi_report_scan(s_services, s_scan_generation, aps, count, true);
        } else {
            lw_services_wifi_report_scan(s_services, s_scan_generation, NULL, 0, false);
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *info = (const wifi_event_sta_disconnected_t *)data;
        const bool was_up = s_link_up;
        s_link_up = false;
        const uint32_t now = now_ms_from_timer();
        if (was_up) {
            /* The association was established: this is a link loss, not a failed attempt. */
            lw_services_wifi_report_lost(s_services, s_request_generation, now);
        } else {
            lw_services_wifi_report_failed(s_services, s_request_generation, map_reason(info->reason), now);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *info = (const ip_event_got_ip_t *)data;
        char ip[16];
        snprintf(ip, sizeof(ip), IPSTR, IP2STR(&info->ip_info.ip));
        s_link_up = true;
        lw_services_wifi_report_connected(s_services, s_request_generation, ip, now_ms_from_timer());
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

/* Netif, event loop, station and start. Split out of attach() so it can run
 * before the UI claims the internal RAM: the SDIO master needs DMA-capable
 * internal buffers, and after the art/UI build there are only a few KB left
 * ("sdmmc_allocate_aligned_buf: not enough mem"), which fails the card init and
 * then faults. Doing it early costs the same RAM but takes it while it is free. */
static bool wifi_bring_up(void)
{
    /* Serialised: the on-demand wake and the connectivity model can both ask
     * for the link at the same moment. Two concurrent runs created the default
     * station netif twice, and the second one asserted on a duplicate if_key. */
    static SemaphoreHandle_t bring_up_lock;
    static bool netif_created;
    if (bring_up_lock == NULL) {
        bring_up_lock = xSemaphoreCreateMutex();
    }
    if (bring_up_lock != NULL) {
        (void)xSemaphoreTake(bring_up_lock, portMAX_DELAY);
    }
    if (s_started) {
        if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
        return true;
    }
    if (esp_netif_init() != ESP_OK) {
        ESP_LOGE(TAG, "esp_netif_init failed");
        return false;
    }
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "event loop: %s", esp_err_to_name(err));
        if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
        return false;
    }
    if (!s_handlers) {
        s_handlers = true;
        esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL, NULL);
        esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event_handler, NULL, NULL);
        ESP_LOGI(TAG, "event handlers registered");
    }
    if (!netif_created) {
        if (esp_netif_create_default_wifi_sta() == NULL) {
            ESP_LOGE(TAG, "netif station create failed");
            if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
            return false;
        }
        netif_created = true;
    }
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    const uint32_t mark_init = esp_log_timestamp();
    if (esp_wifi_init(&cfg) != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_init failed (no ESP32-C6 responder on SDIO?)");
        if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
        return false;
    }
    const uint32_t mark_start = esp_log_timestamp();
    if (!s_sta_ready) {
        s_sta_ready = xSemaphoreCreateBinary();
    }
    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) {
        ESP_LOGE(TAG, "station start failed");
        if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
        return false;
    }
    /* Which of the two calls waits on the C6 decides whether the link can come
     * up behind the boot animation instead of in front of the UI build. */
    if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
    ESP_LOGI(TAG, "bring-up: wifi_init %u ms, wifi_start %u ms",
             (unsigned)(mark_start - mark_init), (unsigned)(esp_log_timestamp() - mark_start));
    if (s_sta_ready && xSemaphoreTake(s_sta_ready, pdMS_TO_TICKS(5000)) != pdTRUE) {
        ESP_LOGW(TAG, "the station did not report itself up; scans may be dropped");
    }
    s_started = true;
    ESP_LOGI(TAG, "station ready");
    return true;
}

/* Called from app_main before the UI is built. Idempotent and safe to skip: a
 * board without a C6 simply logs the failure and the UI stays Unsupported. */
void lw_net_esp_wifi_preinit(void)
{
    if (s_started) {
        return;
    }
    log_transport();
    (void)wifi_bring_up();
}

static SemaphoreHandle_t s_link_done;

static void wifi_task(void *arg)
{
    (void)arg;
    (void)wifi_bring_up();
    if (s_link_done != NULL) {
        xSemaphoreGive(s_link_done);
    }
    vTaskDeleteWithCaps(NULL);
}

/* Bring the link up behind the boot instead of in front of it.
 *
 * esp_wifi_init() is where the C6 handshake happens, and it blocks for about
 * 2.2 s - measured, wifi_start adds only 99 ms. Waiting for it inline pushed
 * the whole boot from 2.6 s to 3.9 s, which the user sees as a slower device.
 *
 * So the handshake runs on its own task and the boot only waits for the part it
 * actually needs: hosted takes its SDIO DMA out of the internal pool early in
 * esp_wifi_init, and the UI build wants that same pool afterwards. settle_ms is
 * how long we give the task to claim it; the rest of the handshake overlaps the
 * boot animation and the page build. Pass 0 to fire and forget. */
bool lw_net_esp_wifi_start_async(uint32_t settle_ms)
{
    if (s_started) {
        return true;
    }
    if (s_link_done == NULL) {
        s_link_done = xSemaphoreCreateBinary();
    }
    log_transport();
    if (s_link_done == NULL ||
        xTaskCreateWithCaps(wifi_task, "lw_wifi", 4096, NULL, 5, NULL,
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        /* No PSRAM stack to run on: the blocking path is still correct, just
         * slower. */
        ESP_LOGW(TAG, "no task for the link; bringing it up inline");
        (void)wifi_bring_up();
        return s_started;
    }
    if (settle_ms > 0) {
        (void)xSemaphoreTake(s_link_done, pdMS_TO_TICKS(settle_ms));
    }
    return s_started;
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
    s_handlers = false;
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

/* Waits for the link after the UI is up, so callers can publish the capability
 * once it is actually true. */
bool lw_net_esp_wifi_wait(uint32_t timeout_ms)
{
    if (s_started) {
        return true;
    }
    if (s_link_done != NULL && timeout_ms > 0) {
        (void)xSemaphoreTake(s_link_done, pdMS_TO_TICKS(timeout_ms));
    }
    return s_started;
}

void lw_net_esp_wifi_attach(struct lw_services *services)
{
    s_services = services;
    /* Attaching must not power the radio: this runs while the boot is still
     * publishing capabilities, and the C6 link takes the SDMMC host and its DMA
     * buffers with it. If it starts here, the TF card mount a few hundred
     * milliseconds later fails ("allocate_dma_buf: not enough mem") and the
     * device loses every art pack. lw_net_esp_wifi_preinit(), called once the
     * card is mounted, is the only place that brings the link up. */
    if (!s_started) {
        ESP_LOGI(TAG, "adapter attached; the link starts after the card is mounted");
    }
    if (!s_handlers) {
        /* Registration lives in wifi_bring_up(): doing it here ran before the
         * default event loop existed, so every call failed and s_handlers then
         * blocked the retry - which is why no WIFI_EVENT was ever delivered. */
        ESP_LOGW(TAG, "attach: event handlers are registered once the link comes up");
    }
#if CONFIG_ESP_HOSTED_ENABLED
    /* Report the slave firmware instead of assuming it matches the host stack.
     * A mismatch is the most common cause of "Wi-Fi compiles but never scans",
     * and it must never be papered over by updating the C6 from here. */
    {
        char ver[24];
        if (lw_net_esp_wifi_coprocessor_version(ver, sizeof(ver))) {
            ESP_LOGI(TAG, "coprocessor esp32c6 firmware %s (host stack esp_hosted 1.4.x)", ver);
        } else {
            ESP_LOGW(TAG, "coprocessor firmware version unavailable (RPC did not answer)");
        }
    }
#endif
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
        s_link_up = true;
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

bool lw_net_esp_wifi_start_scan(void)
{
    if (!s_started) {
        return false;
    }
    s_scan_generation = lw_services_scan_generation(s_services);
    wifi_scan_config_t scan = {0};
    const esp_err_t err = esp_wifi_scan_start(&scan, false);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "scan start refused: %s", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(TAG, "scan started (generation %u)", (unsigned)s_scan_generation);
    return true;
}

bool lw_net_esp_wifi_start_connect(const char *ssid, const char *password)
{
    if (!s_started || ssid == NULL) {
        return false;
    }
    wifi_config_t config;
    memset(&config, 0, sizeof(config));
    strncpy((char *)config.sta.ssid, ssid, sizeof(config.sta.ssid) - 1);
    if (password != NULL) {
        strncpy((char *)config.sta.password, password, sizeof(config.sta.password) - 1);
    }
    if (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK) {
        return false;
    }
    s_request_generation = lw_services_wifi_generation(s_services);
    s_link_up = false;
    return esp_wifi_connect() == ESP_OK;
}

void lw_net_esp_wifi_stop(void)
{
    if (s_started) {
        esp_wifi_disconnect();
    }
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

bool lw_net_esp_wifi_start_scan(void)
{
    return false;
}

bool lw_net_esp_wifi_start_connect(const char *ssid, const char *password)
{
    (void)ssid;
    (void)password;
    return false;
}

void lw_net_esp_wifi_stop(void)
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
static bool s_time_started;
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

static bool sntp_start(void)
{
    if (!s_time_started) {
        esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        config.start = false;
        esp_err_t err = esp_netif_sntp_init(&config);
        if (err != ESP_OK) {
            ESP_LOGW(TAG_SNTP, "SNTP init failed: %s", esp_err_to_name(err));
            return false;
        }
        s_time_started = true;
    }
    esp_err_t err = esp_netif_sntp_start();
    if (err != ESP_OK) {
        ESP_LOGW(TAG_SNTP, "SNTP start failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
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
    int64_t utc = 0;
    if (s_link_up && sntp_start()) {
        esp_err_t err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(LW_NET_SNTP_TIMEOUT_MS));
        if (err == ESP_OK) {
            time_t now = 0;
            time(&now);
            utc = (int64_t)now;
        } else {
            ESP_LOGW(TAG_SNTP, "SNTP wait failed: %s", esp_err_to_name(err));
        }
    }
    sntp_report(utc, s_link_up && utc > 1700000000LL);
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
