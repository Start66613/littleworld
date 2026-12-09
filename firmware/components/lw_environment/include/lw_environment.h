/* Unified Little World environment state. SPDX-License-Identifier: MIT
 *
 * Pure C: no LVGL, no I/O, no allocation, no wall clock. The renderer reads the
 * state; the weather service and the UI clock feed it. This is the single place
 * where "what the weather is" becomes "what the world looks like", so the room
 * and the courtyard can never disagree about it.
 *
 * All continuous values are 0..1000 normalised, matching lw_ecology's input
 * contract, so the ecology model can consume them without conversion.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* What the observation actually says. Kept separate from the art state so a
 * condition with no artwork can still be reported honestly. */
typedef enum {
    LW_ENV_SKY_CLEAR,
    LW_ENV_SKY_PARTLY_CLOUDY,
    LW_ENV_SKY_CLOUDY,
    LW_ENV_SKY_OVERCAST,
    LW_ENV_SKY_FOG,
    LW_ENV_SKY_DRIZZLE,
    LW_ENV_SKY_RAIN,
    LW_ENV_SKY_HEAVY_RAIN,
    LW_ENV_SKY_FREEZING,
    LW_ENV_SKY_SNOW,
    LW_ENV_SKY_THUNDERSTORM,
    LW_ENV_SKY_UNKNOWN
} lw_env_sky_t;

/* The five art states V5.2 actually ships. */
typedef enum {
    LW_ENV_ART_CLEAR,     /* 晴 */
    LW_ENV_ART_CLOUDY,    /* 多云 */
    LW_ENV_ART_OVERCAST,  /* 阴天 */
    LW_ENV_ART_RAIN,      /* 雨天 */
    LW_ENV_ART_STORM,     /* 雷雨 */
    LW_ENV_ART_COUNT
} lw_env_art_t;

typedef enum {
    LW_ENV_MODE_OFF,     /* no network weather at all */
    LW_ENV_MODE_AUTO,    /* follow the live observation */
    LW_ENV_MODE_MANUAL   /* user picked the weather */
} lw_env_mode_t;

typedef enum {
    LW_ENV_QUALITY_FULL,
    LW_ENV_QUALITY_REDUCED,
    LW_ENV_QUALITY_OFF
} lw_env_quality_t;

#define LW_ENV_DIR_UNKNOWN 0xFFFFu
/* Catch-up cap. A standby gap must not replay hours of rain in one step. */
#define LW_ENV_MAX_CATCHUP_SECONDS 600u

/* One observation, already reduced to what the model needs. */
typedef struct {
    bool  valid;              /* snapshot valid AND not stale */
    int   wmo;                /* raw WMO code; ignored when !valid */
    bool  is_day;
    float temperature_c;
    float wind_kmh;
    float wind_gust_kmh;      /* <= 0 means not reported */
    float precipitation_mm;
    int   wind_dir_deg;       /* < 0 means not reported */
} lw_env_weather_input_t;

typedef struct {
    lw_env_mode_t    mode;
    lw_env_art_t     manual_art;   /* used unless mode == AUTO */
    lw_env_quality_t quality;
    bool             night;        /* from the UI clock, not from the observation */
    bool             manual_snow;  /* a dry winter variant of the overcast baseline */
} lw_env_settings_t;

typedef struct {
    lw_env_sky_t sky;               /* honest classification */
    lw_env_art_t art;               /* what to render */
    bool         night;
    uint16_t     cloud_cover;       /* 0..1000 */
    uint16_t     wind_speed;        /* 0..1000 */
    uint16_t     wind_gust;         /* 0..1000 */
    uint16_t     wind_dir_deg;      /* 0..359 or LW_ENV_DIR_UNKNOWN */
    uint16_t     rain;              /* 0..1000 */
    uint16_t     light;             /* 0..1000 ambient light */
    uint16_t     warmth;            /* 0..1000, 1000 = warmest */
    uint16_t     wetness;           /* 0..1000 ground wetness */
    uint16_t     puddles;           /* 0..1000 standing water */
    bool         thunder;           /* storm is active */
    uint16_t     thunder_level;     /* 0..1000 */
    lw_env_quality_t quality;
    uint32_t     seconds_since_art_change;
    uint32_t     seconds_since_rain;
} lw_env_state_t;

/* Deterministic: the same seed and the same inputs give the same state. */
void lw_env_init(lw_env_state_t *env, uint32_t seed);

/* Advance by whole seconds. elapsed_seconds is clamped to
 * LW_ENV_MAX_CATCHUP_SECONDS; 0 is a no-op. */
void lw_env_step(lw_env_state_t *env, const lw_env_weather_input_t *in,
                 const lw_env_settings_t *settings, uint32_t elapsed_seconds);

/* WMO code -> honest sky classification. Never returns CLEAR for a code it
 * does not recognise. */
lw_env_sky_t lw_env_sky_from_wmo(int wmo);

/* Sky -> art state. Fog, freezing rain and snow have no artwork yet, so they
 * fall back to OVERCAST: neutral, and never a false "sunny". */
lw_env_art_t lw_env_art_for_sky(lw_env_sky_t sky);

/* True when the sky has no shipped artwork and the art state is a fallback. */
bool lw_env_art_is_fallback(lw_env_sky_t sky);

const char *lw_env_sky_name(lw_env_sky_t sky);
const char *lw_env_art_name(lw_env_art_t art);

/* The session's one live state. The UI does not own the weather; it reads
 * this. Tests keep driving their own lw_env_state_t through lw_env_step(). */
lw_env_state_t *lw_environment_shared(void);

/* A fully formed, rain-free, calm starting point. Useful for tests and for the
 * very first frame before any observation exists. */
void lw_env_neutral(lw_env_state_t *env);

#ifdef __cplusplus
}
#endif
