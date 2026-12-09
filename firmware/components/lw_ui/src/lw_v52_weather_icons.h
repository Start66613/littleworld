/* Tiny baked weather-settings icons. See tools/bake_weather_panel_icons.py. */
#pragma once

#include "lvgl.h"

enum { LW_WEATHER_ICON_SIDE = 54, LW_WEATHER_ICON_BYTES = 54 * 54 * 3 };
_Alignas(4) static const uint8_t weather_auto[LW_WEATHER_ICON_BYTES] = {
#include "weather_icons/auto.inc"
};
_Alignas(4) static const uint8_t weather_clear[LW_WEATHER_ICON_BYTES] = {
#include "weather_icons/clear.inc"
};
_Alignas(4) static const uint8_t weather_cloudy[LW_WEATHER_ICON_BYTES] = {
#include "weather_icons/cloudy.inc"
};
_Alignas(4) static const uint8_t weather_overcast[LW_WEATHER_ICON_BYTES] = {
#include "weather_icons/overcast.inc"
};
_Alignas(4) static const uint8_t weather_rain[LW_WEATHER_ICON_BYTES] = {
#include "weather_icons/rain.inc"
};
_Alignas(4) static const uint8_t weather_storm[LW_WEATHER_ICON_BYTES] = {
#include "weather_icons/storm.inc"
};

#define WEATHER_ICON(key) {                                                 \
    .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565A8, \
               .w = LW_WEATHER_ICON_SIDE, .h = LW_WEATHER_ICON_SIDE,           \
               .stride = LW_WEATHER_ICON_SIDE * 2},                         \
    .data_size = sizeof(weather_##key), .data = weather_##key                 \
}

static const lv_image_dsc_t lw_weather_icons[] = {
    WEATHER_ICON(auto), WEATHER_ICON(clear), WEATHER_ICON(cloudy),
    WEATHER_ICON(overcast), WEATHER_ICON(rain), WEATHER_ICON(storm),
};
#undef WEATHER_ICON
