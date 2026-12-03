"""Serialise `wifi_bring_up()`.

Two callers can race into it: the on-demand wake (first Wi-Fi tap / autotest)
and the connectivity model's own action. Both then run
`esp_netif_create_default_wifi_sta()`, the second one gets a duplicate if_key
and the driver asserts:

    E esp_netif_lwip: esp_netif_new_api: Failed to configure netif ... duplicate
    assert failed: esp_netif_create_default_wifi_sta wifi_default.c:422

A mutex plus a "netif already created" flag makes the second caller wait for
the first instead of duplicating its work.
"""

import io

p = r'D:\LittleWorld-V5-Anniversary\firmware\components\lw_net\src\lw_net_esp.c'
s = io.open(p, encoding='utf-8').read()

old_head = """static bool wifi_bring_up(void)
{
    if (s_started) {
        return true;
    }
    if (esp_netif_init() != ESP_OK) {"""

new_head = """static bool wifi_bring_up(void)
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
    if (esp_netif_init() != ESP_OK) {"""

if old_head not in s:
    raise SystemExit('head anchor not found')
s = s.replace(old_head, new_head, 1)

old_netif = """    if (esp_netif_create_default_wifi_sta() == NULL) {
        ESP_LOGE(TAG, "netif station create failed");
        return false;
    }"""
new_netif = """    if (!netif_created) {
        if (esp_netif_create_default_wifi_sta() == NULL) {
            ESP_LOGE(TAG, "netif station create failed");
            if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
            return false;
        }
        netif_created = true;
    }"""
if old_netif not in s:
    raise SystemExit('netif anchor not found')
s = s.replace(old_netif, new_netif, 1)

# Every early return in the body must release the lock: rewrite them.
body_start = s.index(new_head) + len(new_head)
body_end = s.index('static void wifi_event_handler', body_start) if 'static void wifi_event_handler' in s[body_start:] else len(s)
body = s[body_start:body_end]
body = body.replace("""        ESP_LOGE(TAG, "event loop: %s", esp_err_to_name(err));
        return false;""", """        ESP_LOGE(TAG, "event loop: %s", esp_err_to_name(err));
        if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
        return false;""")
body = body.replace("""        ESP_LOGE(TAG, "esp_wifi_init failed (no ESP32-C6 responder on SDIO?)");
        return false;""", """        ESP_LOGE(TAG, "esp_wifi_init failed (no ESP32-C6 responder on SDIO?)");
        if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
        return false;""")
body = body.replace("""        ESP_LOGE(TAG, "station start failed");
        return false;""", """        ESP_LOGE(TAG, "station start failed");
        if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
        return false;""")
s = s[:body_start] + body + s[body_end:]

# Release at the success path: right before the "bring-up:" log line block's end.
old_ok = """    ESP_LOGI(TAG, "bring-up: wifi_init %u ms, wifi_start %u ms","""
new_ok = """    if (bring_up_lock != NULL) (void)xSemaphoreGive(bring_up_lock);
    ESP_LOGI(TAG, "bring-up: wifi_init %u ms, wifi_start %u ms","""
if old_ok in s:
    s = s.replace(old_ok, new_ok, 1)
else:
    print('warning: success path release not inserted')

io.open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('wifi_bring_up is serialised and the station netif is created once')
