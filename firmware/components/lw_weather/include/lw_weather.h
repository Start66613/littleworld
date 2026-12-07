/* Little World weather snapshot. SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct lw_services lw_services_t;

typedef enum {
    LW_WEATHER_UNKNOWN, LW_WEATHER_CLEAR, LW_WEATHER_CLOUDY,
    LW_WEATHER_FOG, LW_WEATHER_RAIN, LW_WEATHER_SNOW, LW_WEATHER_STORM
} lw_weather_kind_t;
typedef enum {
    LW_WEATHER_DISABLED, LW_WEATHER_WAIT_NETWORK, LW_WEATHER_WAIT_CLOCK,
    LW_WEATHER_LOCATING, LW_WEATHER_FETCHING, LW_WEATHER_READY,
    LW_WEATHER_ERROR_LOCATION, LW_WEATHER_ERROR_FORECAST, LW_WEATHER_ERROR_MEMORY
} lw_weather_status_t;
typedef struct {
    lw_weather_status_t status;
    lw_weather_kind_t kind;
    bool valid, stale, online, is_day;
    bool approximate_location;
    double latitude, longitude;
    char city[96];
    char observation_utc[24];
    float temperature_c, feels_like_c, humidity_percent, wind_kmh, precipitation_mm;
    int weather_code;
    uint64_t fetched_ms;
} lw_weather_snapshot_t;

/* Board service: start once with a permanent services instance. No LVGL calls.
 * Automatic IP lookup contacts a third-party service; never a GPS fix. */
bool lw_weather_start(lw_services_t *services);
/* Thread-safe copy. valid=false means the UI must not invent weather. */
void lw_weather_get(lw_weather_snapshot_t *out);
lw_weather_kind_t lw_weather_classify(int wmo);
bool lw_weather_coordinates_valid(double latitude, double longitude);
bool lw_weather_is_stale(uint64_t now_ms, uint64_t fetched_ms);
