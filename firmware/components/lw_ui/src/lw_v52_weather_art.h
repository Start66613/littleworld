/* SD-backed weather backgrounds. All image operations belong to LVGL's owner. */
#pragma once
#include "lvgl.h"
#include "lw_environment.h"
#include "lw_storage.h"

void lw_v52_weather_art_start(const char *root);
/* Detach scene leases without waiting for an in-flight card read. */
void lw_v52_weather_art_stop(void);
/* True application shutdown only, before unmounting the resource root. */
void lw_v52_weather_art_shutdown(void);
/* Independently budget the alternate dry plate and optional rain motion. */
lw_file_cache_t *lw_v52_weather_art_courtyard_cache(void);
void lw_v52_weather_art_release(const lv_image_dsc_t *image);
void lw_v52_weather_art_clear(void);
/* NULL means either an optional asset is not ready yet or it is unavailable.
 * The worker does all card reads; the previous background can stay visible. */
const lv_image_dsc_t *lw_v52_weather_art_yard(lw_env_art_t weather, bool night, bool *loading);
/* While a room plate is queued/retrying, its cache must not be churned by old effects. */
const lv_image_dsc_t *lw_v52_weather_art_room(lw_env_art_t weather, bool night, bool *loading);
const lv_image_dsc_t *lw_v52_weather_art_snow(bool courtyard, bool night, bool *loading);
/* CRC-pinned, optional empty-bench snow art. Never blocks the dry fallback. */
const lv_image_dsc_t *lw_v52_weather_art_bench_snow(bool night);
bool lw_v52_weather_art_is_snow(const lv_image_dsc_t *image);
bool lw_v52_weather_art_is_loaded(const lv_image_dsc_t *image);
lw_file_cache_t *lw_v52_weather_art_cache(void);
lw_file_cache_stats_t lw_v52_weather_art_stats(void);
/* An explicit card contract when present. Missing/malformed legacy cards
 * return false; a declared but mismatched paint returns UNKNOWN. */
typedef enum {
    LW_V52_WET_UNKNOWN, LW_V52_WET_BAKED, LW_V52_WET_LIVE, LW_V52_WET_LIVE_ALIGNED
} lw_v52_wet_layout_t;
bool lw_v52_weather_art_wet_layout(const lv_image_dsc_t *image, lw_v52_wet_layout_t *layout);
