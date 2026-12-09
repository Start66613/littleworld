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
const lv_image_dsc_t *lw_v52_weather_art_get(bool courtyard, lw_env_art_t weather, bool night);
bool lw_v52_weather_art_is_loaded(const lv_image_dsc_t *image);
lw_file_cache_t *lw_v52_weather_art_cache(void);
lw_file_cache_stats_t lw_v52_weather_art_stats(void);
