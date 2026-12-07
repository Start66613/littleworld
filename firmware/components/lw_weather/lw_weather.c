/* SPDX-License-Identifier: MIT */
#include "lw_weather.h"
#include "lw_services.h"
#include "sdkconfig.h"
#include <string.h>
#if CONFIG_LW_NET_WIFI_ENABLE && CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"

#define BODY_CAP 4096u
#define UPDATE_MS 900000ULL
#define LOCATE_MS 21600000ULL
#define RETRY_MIN 60000ULL
#define RETRY_MAX 900000ULL
static const char *TAG = "lw_weather";
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static lw_weather_snapshot_t published;
static bool started;
static uint64_t now_ms(void) { return (uint64_t)esp_timer_get_time()/1000ULL; }
static void publish(const lw_weather_snapshot_t *s)
{
    portENTER_CRITICAL(&lock);
    published = *s;
    portEXIT_CRITICAL(&lock);
}
void lw_weather_get(lw_weather_snapshot_t *out)
{
    if (!out) return;
    portENTER_CRITICAL(&lock);
    *out = published;
    portEXIT_CRITICAL(&lock);
    out->stale = out->valid && lw_weather_is_stale(now_ms(), out->fetched_ms);
}
typedef struct { char *data; size_t length; bool overflow; } body_t;
static esp_err_t on_http(esp_http_client_event_t *evt)
{
    body_t *b = evt->user_data;
    if (evt->event_id == HTTP_EVENT_ON_DATA && evt->data_len > 0) {
        size_t n = (size_t)evt->data_len;
        if (n > BODY_CAP - 1 - b->length) { b->overflow = true; return ESP_FAIL; }
        if (!b->overflow) {
            memcpy(b->data + b->length, evt->data, n);
            b->length += n;
            b->data[b->length] = 0;
        }
    }
    return ESP_OK;
}
static cJSON *get_json(const char *url)
{
    body_t body = { .data = heap_caps_calloc(1, BODY_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) };
    if (!body.data) return NULL;
    esp_http_client_config_t cfg = {
        .url = url, .timeout_ms = 7000, .event_handler = on_http, .user_data = &body,
        .crt_bundle_attach = esp_crt_bundle_attach, .disable_auto_redirect = true,
        .buffer_size = 1024, .buffer_size_tx = 1024
    };
    cJSON *result = NULL;
    esp_http_client_handle_t http = esp_http_client_init(&cfg);
    if (http) {
        esp_http_client_set_header(http, "Accept", "application/json");
        esp_http_client_set_header(http, "Accept-Encoding", "identity");
        esp_err_t err = esp_http_client_perform(http);
        int status = esp_http_client_get_status_code(http);
        if (err == ESP_OK && status == 200 && !body.overflow &&
            esp_http_client_is_complete_data_received(http))
            result = cJSON_ParseWithLengthOpts(body.data, body.length + 1, NULL, true);
        else ESP_LOGW(TAG, "HTTPS request failed: %s, HTTP %d", esp_err_to_name(err), status);
        esp_http_client_cleanup(http);
    }
    free(body.data);
    return result;
}
static bool number(const cJSON *o, const char *key, double min, double max, double *out)
{
    const cJSON *n = cJSON_GetObjectItemCaseSensitive(o, key);
    if (!cJSON_IsNumber(n) || !isfinite(n->valuedouble) ||
        n->valuedouble < min || n->valuedouble > max) return false;
    *out = n->valuedouble;
    return true;
}
typedef struct { double lat, lon; char city[96]; } location_t;
static bool locate(location_t *loc)
{
    cJSON *j = get_json("https://ipapi.co/json/");
    if (!j) return false;
    location_t next = {0};
    const cJSON *city = cJSON_GetObjectItemCaseSensitive(j, "city");
    bool ok = cJSON_IsObject(j) && !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(j, "error")) &&
        number(j, "latitude", -90, 90, &next.lat) &&
        number(j, "longitude", -180, 180, &next.lon) &&
        lw_weather_coordinates_valid(next.lat, next.lon) &&
        cJSON_IsString(city) && city->valuestring && city->valuestring[0] &&
        strlen(city->valuestring) < sizeof(next.city);
    if (ok) { memcpy(next.city, city->valuestring, strlen(city->valuestring)+1); *loc = next; }
    cJSON_Delete(j);
    return ok;
}
static bool forecast(const location_t *loc, lw_weather_snapshot_t *s)
{
    char url[512];
    int n = snprintf(url, sizeof(url),
        "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
        "&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,is_day,precipitation,wind_speed_10m"
        "&temperature_unit=celsius&wind_speed_unit=kmh&precipitation_unit=mm&timezone=GMT",
        loc->lat, loc->lon);
    if (n < 0 || (size_t)n >= sizeof(url)) return false;
    cJSON *j = get_json(url);
    if (!j) return false;
    const cJSON *cur = cJSON_GetObjectItemCaseSensitive(j, "current");
    const cJSON *stamp = cJSON_GetObjectItemCaseSensitive(cur, "time");
    double temp, feels, humidity, code, day, rain, wind;
    bool ok = cJSON_IsObject(cur) &&
        number(cur,"temperature_2m",-100,80,&temp) &&
        number(cur,"apparent_temperature",-120,100,&feels) &&
        number(cur,"relative_humidity_2m",0,100,&humidity) &&
        number(cur,"weather_code",0,99,&code) && code == (int)code &&
        lw_weather_classify((int)code) != LW_WEATHER_UNKNOWN &&
        number(cur,"is_day",0,1,&day) && (day == 0 || day == 1) &&
        number(cur,"precipitation",0,1000,&rain) &&
        number(cur,"wind_speed_10m",0,500,&wind) &&
        cJSON_IsString(stamp) && stamp->valuestring &&
        strlen(stamp->valuestring) == 16;
    if (ok) {
        lw_weather_snapshot_t next = { .status=LW_WEATHER_READY, .valid=true, .online=true,
            .approximate_location=true, .latitude=loc->lat, .longitude=loc->lon,
            .temperature_c=(float)temp, .feels_like_c=(float)feels, .humidity_percent=(float)humidity,
            .wind_kmh=(float)wind, .precipitation_mm=(float)rain, .weather_code=(int)code,
            .is_day=day==1, .kind=lw_weather_classify((int)code), .fetched_ms=now_ms() };
        memcpy(next.city, loc->city, sizeof(next.city));
        snprintf(next.observation_utc,sizeof(next.observation_utc),"%sZ",stamp->valuestring);
        *s=next;
    }
    cJSON_Delete(j);
    return ok;
}
static void worker(void *arg)
{
    lw_services_t *services = arg;
    lw_weather_snapshot_t last = {0};
    location_t loc = {0};
    char last_ip[16] = {0};
    char last_ssid[LW_WIFI_SSID_MAX] = {0};
    uint64_t next_at=0, location_at=0, retry=RETRY_MIN;
    bool have_location=false, was_online=false;
    for (;;) {
        uint64_t now=now_ms();
        lw_net_status_t net;
        lw_services_status(services,(uint32_t)now,&net);
        bool online=net.wifi_enabled && net.wifi_state==LW_WIFI_ST_CONNECTED && net.ip[0];
        if (!online) {
            was_online=false; last.online=false; last.status=LW_WEATHER_WAIT_NETWORK; publish(&last);
        } else {
            bool changed_network = strcmp(last_ip,net.ip) || strcmp(last_ssid,net.ssid);
            if (!was_online || changed_network) {
                if (changed_network) {
                    /* Never present the old city's data as the current location. */
                    last.valid=false;
                    last.kind=LW_WEATHER_UNKNOWN;
                }
                have_location=false; next_at=0; retry=RETRY_MIN;
                memcpy(last_ip,net.ip,sizeof(last_ip));
                memcpy(last_ssid,net.ssid,sizeof(last_ssid));
            }
            was_online=true; last.online=true;
            /* TLS checks need the actual system clock, not a demo/UI time. */
            if (time(NULL) < (time_t)1704067200) {
                last.status=LW_WEATHER_WAIT_CLOCK; publish(&last);
            } else if (now >= next_at) {
                bool ok=true;
                if (!have_location || now >= location_at) {
                    last.status=LW_WEATHER_LOCATING; publish(&last);
                    ok=locate(&loc);
                    if (ok) { have_location=true; location_at=now_ms()+LOCATE_MS; }
                    else last.status=LW_WEATHER_ERROR_LOCATION;
                }
                if (ok) {
                    last.status=LW_WEATHER_FETCHING; publish(&last);
                    ok=forecast(&loc,&last);
                    if (!ok) last.status=LW_WEATHER_ERROR_FORECAST;
                }
                if (ok) { retry=RETRY_MIN; next_at=now_ms()+UPDATE_MS; }
                else {
                    next_at=now_ms()+retry;
                    retry=retry >= RETRY_MAX/2 ? RETRY_MAX : retry*2;
                }
                publish(&last);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
bool lw_weather_start(lw_services_t *services)
{
    if (!services) return false;
    portENTER_CRITICAL(&lock);
    if (started) { portEXIT_CRITICAL(&lock); return true; }
    started=true;
    published.status=LW_WEATHER_WAIT_NETWORK;
    portEXIT_CRITICAL(&lock);
    if (xTaskCreateWithCaps(worker,"lw_weather",12288,services,3,NULL,
                            MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS) {
        portENTER_CRITICAL(&lock);
        started=false; published.status=LW_WEATHER_ERROR_MEMORY;
        portEXIT_CRITICAL(&lock);
        return false;
    }
    return true;
}
#else
bool lw_weather_start(lw_services_t *services) { (void)services; return false; }
void lw_weather_get(lw_weather_snapshot_t *out)
{
    if (out) { memset(out,0,sizeof(*out)); out->status=LW_WEATHER_DISABLED; }
}
#endif
