/* Little World weather snapshot. SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct lw_services lw_services_t;

/* Longest city name the snapshot and the manual override accept. */
#define LW_WEATHER_CITY_MAX 96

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
    char city[LW_WEATHER_CITY_MAX];
    char observation_utc[24];
    float temperature_c, feels_like_c, humidity_percent, wind_kmh, precipitation_mm;
    int weather_code;
    uint64_t fetched_ms;
    /* Optional observations. The service may not report them, so a negative
     * value means "not reported", never "calm" or "north". */
    float wind_gust_kmh;
    int wind_direction_deg;
} lw_weather_snapshot_t;

/* Board service: start once with a permanent services instance. No LVGL calls.
 * Automatic IP lookup contacts a third-party service; never a GPS fix. */
bool lw_weather_start(lw_services_t *services);
/* Thread-safe copy. valid=false means the UI must not invent weather. */
void lw_weather_get(lw_weather_snapshot_t *out);
lw_weather_kind_t lw_weather_classify(int wmo);
bool lw_weather_coordinates_valid(double latitude, double longitude);
bool lw_weather_is_stale(uint64_t now_ms, uint64_t fetched_ms);
/* Pure check for a user-supplied location, so it is host testable. */
bool lw_weather_manual_location_valid(double latitude, double longitude, const char *city);

/* Opt-in gate. Default is disabled: until the user turns this on, the worker
 * makes no request at all, so no IP lookup ever reaches a third party. */
void lw_weather_set_enabled(bool enabled);
bool lw_weather_is_enabled(void);

/* Manual location override. While it is active the automatic IP lookup is
 * never performed, and the previous city's data is never presented as the
 * current location. */
bool lw_weather_set_manual_location(double latitude, double longitude, const char *city);
void lw_weather_clear_manual_location(void);
bool lw_weather_manual_location_active(void);
