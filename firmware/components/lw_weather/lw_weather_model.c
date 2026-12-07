/* SPDX-License-Identifier: MIT */
#include "lw_weather.h"
#include <math.h>
#include <string.h>
lw_weather_kind_t lw_weather_classify(int wmo)
{
    switch (wmo) {
    case 0: return LW_WEATHER_CLEAR;
    case 1: case 2: case 3: return LW_WEATHER_CLOUDY;
    case 45: case 48: return LW_WEATHER_FOG;
    case 51: case 53: case 55: case 56: case 57:
    case 61: case 63: case 65: case 66: case 67:
    case 80: case 81: case 82: return LW_WEATHER_RAIN;
    case 71: case 73: case 75: case 77:
    case 85: case 86: return LW_WEATHER_SNOW;
    case 95: case 96: case 99: return LW_WEATHER_STORM;
    default: return LW_WEATHER_UNKNOWN;
    }
}
bool lw_weather_coordinates_valid(double lat, double lon)
{
    return isfinite(lat) && isfinite(lon) && lat >= -90 && lat <= 90 &&
           lon >= -180 && lon <= 180;
}
bool lw_weather_is_stale(uint64_t now, uint64_t fetched)
{
    return now < fetched || now - fetched >= 3600000ULL;
}
bool lw_weather_manual_location_valid(double latitude, double longitude, const char *city)
{
    if (!lw_weather_coordinates_valid(latitude, longitude)) return false;
    if (city == NULL) return false;
    const size_t length = strlen(city);
    if (length == 0 || length >= LW_WEATHER_CITY_MAX) return false;
    /* A name made only of blanks would render as an empty city line. */
    for (size_t i = 0; i < length; i++) {
        if (city[i] != ' ' && city[i] != '\t' && city[i] != '\n' && city[i] != '\r') return true;
    }
    return false;
}
