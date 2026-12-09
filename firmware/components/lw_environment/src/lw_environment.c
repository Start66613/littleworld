/* SPDX-License-Identifier: MIT */
#include "lw_environment.h"

#include <stddef.h>

/* Per-art-state baselines for a daytime scene. Everything is 0..1000. */
typedef struct {
    uint16_t cloud, wind, gust, rain, light, warmth;
} baseline_t;

static const baseline_t k_day[LW_ENV_ART_COUNT] = {
    /* CLEAR    */ { 100, 200,  300,    0, 1000, 800 },
    /* CLOUDY   */ { 500, 300,  450,    0,  850, 650 },
    /* OVERCAST */ { 900, 350,  500,    0,  600, 450 },
    /* RAIN     */ { 950, 500,  700,  700,  450, 350 },
    /* STORM    */ {1000, 800, 1000, 1000,  300, 250 },
};

/* Night is darker and a little calmer, but the weather still reads. */
#define NIGHT_LIGHT_SCALE  35   /* percent */
#define NIGHT_WARMTH_SCALE 80
#define NIGHT_WIND_SCALE   80

/* Linear rate limits in units per second, split so that things which build up
 * slowly also drain slowly. */
typedef struct { uint16_t up, down; } rate_t;

static const rate_t k_rate_cloud   = {  50,  50 };
static const rate_t k_rate_wind    = { 100,  60 };
static const rate_t k_rate_gust    = { 150,  90 };
static const rate_t k_rate_rain    = {  80,  40 };
static const rate_t k_rate_light   = {  25,  25 };
static const rate_t k_rate_warmth  = {  20,  20 };
static const rate_t k_rate_wet     = {  40,   4 };
static const rate_t k_rate_puddle  = {  15,   1 };
static const rate_t k_rate_thunder = {  60,  30 };

/* Observation scaling. 60 km/h and 10 mm/h both read as "full". */
#define WIND_FULL_KMH  60.0f
#define RAIN_FULL_MM   10.0f

static uint16_t clamp1000(int32_t v)
{
    if (v < 0) return 0;
    if (v > 1000) return 1000;
    return (uint16_t)v;
}

static uint16_t approach(uint16_t value, uint16_t target, rate_t rate, uint32_t seconds)
{
    if (seconds == 0) return value;
    const int32_t delta = (int32_t)target - (int32_t)value;
    if (delta == 0) return value;
    const uint32_t step = (uint32_t)(delta > 0 ? rate.up : rate.down) * seconds;
    if (step >= (uint32_t)(delta > 0 ? delta : -delta)) return target;
    return clamp1000((int32_t)value + (delta > 0 ? (int32_t)step : -(int32_t)step));
}

static uint16_t scale_percent(uint16_t value, uint16_t percent)
{
    return clamp1000((int32_t)value * (int32_t)percent / 100);
}

static uint16_t from_float(float value, float full)
{
    if (!(value > 0.0f) || !(full > 0.0f)) return 0;
    const float scaled = value / full * 1000.0f;
    if (scaled >= 1000.0f) return 1000;
    return (uint16_t)scaled;
}

lw_env_sky_t lw_env_sky_from_wmo(int wmo)
{
    switch (wmo) {
    case 0: return LW_ENV_SKY_CLEAR;
    case 1: return LW_ENV_SKY_PARTLY_CLOUDY;
    case 2: return LW_ENV_SKY_CLOUDY;
    case 3: return LW_ENV_SKY_OVERCAST;
    case 45: case 48: return LW_ENV_SKY_FOG;
    case 51: case 53: case 55: return LW_ENV_SKY_DRIZZLE;
    case 56: case 57: case 66: case 67: return LW_ENV_SKY_FREEZING;
    case 61: case 63: case 80: case 81: return LW_ENV_SKY_RAIN;
    case 65: case 82: return LW_ENV_SKY_HEAVY_RAIN;
    case 71: case 73: case 75: case 77: case 85: case 86: return LW_ENV_SKY_SNOW;
    case 95: case 96: case 99: return LW_ENV_SKY_THUNDERSTORM;
    default: return LW_ENV_SKY_UNKNOWN;
    }
}

lw_env_art_t lw_env_art_for_sky(lw_env_sky_t sky)
{
    switch (sky) {
    case LW_ENV_SKY_CLEAR:
        return LW_ENV_ART_CLEAR;
    case LW_ENV_SKY_PARTLY_CLOUDY:
    case LW_ENV_SKY_CLOUDY:
        return LW_ENV_ART_CLOUDY;
    case LW_ENV_SKY_OVERCAST:
        return LW_ENV_ART_OVERCAST;
    case LW_ENV_SKY_DRIZZLE:
    case LW_ENV_SKY_RAIN:
    case LW_ENV_SKY_HEAVY_RAIN:
        return LW_ENV_ART_RAIN;
    case LW_ENV_SKY_THUNDERSTORM:
        return LW_ENV_ART_STORM;
    /* No artwork yet. Neutral, and never a false "sunny". */
    case LW_ENV_SKY_FOG:
    case LW_ENV_SKY_FREEZING:
    case LW_ENV_SKY_SNOW:
    case LW_ENV_SKY_UNKNOWN:
    default:
        return LW_ENV_ART_OVERCAST;
    }
}

bool lw_env_art_is_fallback(lw_env_sky_t sky)
{
    switch (sky) {
    case LW_ENV_SKY_FOG:
    case LW_ENV_SKY_FREEZING:
    case LW_ENV_SKY_SNOW:
    case LW_ENV_SKY_UNKNOWN:
        return true;
    default:
        return false;
    }
}

const char *lw_env_sky_name(lw_env_sky_t sky)
{
    switch (sky) {
    case LW_ENV_SKY_CLEAR: return "clear";
    case LW_ENV_SKY_PARTLY_CLOUDY: return "partly-cloudy";
    case LW_ENV_SKY_CLOUDY: return "cloudy";
    case LW_ENV_SKY_OVERCAST: return "overcast";
    case LW_ENV_SKY_FOG: return "fog";
    case LW_ENV_SKY_DRIZZLE: return "drizzle";
    case LW_ENV_SKY_RAIN: return "rain";
    case LW_ENV_SKY_HEAVY_RAIN: return "heavy-rain";
    case LW_ENV_SKY_FREEZING: return "freezing";
    case LW_ENV_SKY_SNOW: return "snow";
    case LW_ENV_SKY_THUNDERSTORM: return "thunderstorm";
    case LW_ENV_SKY_UNKNOWN:
    default: return "unknown";
    }
}

const char *lw_env_art_name(lw_env_art_t art)
{
    switch (art) {
    case LW_ENV_ART_CLEAR: return "clear";
    case LW_ENV_ART_CLOUDY: return "cloudy";
    case LW_ENV_ART_OVERCAST: return "overcast";
    case LW_ENV_ART_RAIN: return "rain";
    case LW_ENV_ART_STORM: return "storm";
    case LW_ENV_ART_COUNT:
    default: return "invalid";
    }
}

static lw_env_state_t s_shared;
static bool s_shared_ready;

lw_env_state_t *lw_environment_shared(void)
{
    if (!s_shared_ready) {
        lw_env_init(&s_shared, 0x5702u);   /* v5.2 */
        s_shared_ready = true;
    }
    return &s_shared;
}

void lw_env_neutral(lw_env_state_t *env)
{
    if (env == NULL) return;
    const baseline_t *base = &k_day[LW_ENV_ART_OVERCAST];
    env->sky = LW_ENV_SKY_UNKNOWN;
    env->art = LW_ENV_ART_OVERCAST;
    env->night = false;
    env->cloud_cover = base->cloud;
    env->wind_speed = base->wind;
    env->wind_gust = base->gust;
    env->wind_dir_deg = LW_ENV_DIR_UNKNOWN;
    env->rain = 0;
    env->light = base->light;
    env->warmth = base->warmth;
    env->wetness = 0;
    env->puddles = 0;
    env->thunder = false;
    env->thunder_level = 0;
    env->quality = LW_ENV_QUALITY_FULL;
    env->seconds_since_art_change = 0;
    env->seconds_since_rain = 0;
}

void lw_env_init(lw_env_state_t *env, uint32_t seed)
{
    /* The seed exists so callers can vary nothing today and still get a stable
     * state; the model itself has no randomness. Keeping the parameter makes
     * the API forward compatible with per-world variation. */
    (void)seed;
    lw_env_neutral(env);
}

static void resolve_art(lw_env_state_t *env, const lw_env_weather_input_t *in,
                        const lw_env_settings_t *settings)
{
    lw_env_sky_t sky = LW_ENV_SKY_UNKNOWN;
    lw_env_art_t art;

    if (settings->mode == LW_ENV_MODE_AUTO) {
        if (in != NULL && in->valid) {
            sky = lw_env_sky_from_wmo(in->wmo);
            art = lw_env_art_for_sky(sky);
        } else {
            /* No usable observation: neutral ambience, never a false sunny. */
            art = LW_ENV_ART_OVERCAST;
        }
    } else {
        /* OFF and MANUAL both render what the user chose. The difference is
         * that OFF never lets the weather service reach the network. */
        art = settings->manual_art;
        if (settings->manual_snow) { sky = LW_ENV_SKY_SNOW; art = LW_ENV_ART_OVERCAST; }
        if (art >= LW_ENV_ART_COUNT) art = LW_ENV_ART_OVERCAST;
    }

    env->sky = sky;
    if (art != env->art) {
        env->art = art;
        env->seconds_since_art_change = 0;
    }
}

void lw_env_step(lw_env_state_t *env, const lw_env_weather_input_t *in,
                 const lw_env_settings_t *settings, uint32_t elapsed_seconds)
{
    if (env == NULL || settings == NULL) return;
    if (elapsed_seconds > LW_ENV_MAX_CATCHUP_SECONDS)
        elapsed_seconds = LW_ENV_MAX_CATCHUP_SECONDS;
    if (elapsed_seconds == 0) {
        /* Still resolve the art state so a mode change is visible at once. */
        resolve_art(env, in, settings);
        env->night = settings->night;
        env->quality = settings->quality;
        return;
    }

    resolve_art(env, in, settings);
    env->night = settings->night;
    env->quality = settings->quality;
    env->seconds_since_art_change += elapsed_seconds;

    const baseline_t *base = &k_day[env->art];
    const bool night = settings->night;
    const bool observed = (settings->mode == LW_ENV_MODE_AUTO && in != NULL && in->valid);

    uint16_t cloud = base->cloud;
    uint16_t wind = base->wind;
    uint16_t gust = base->gust;
    uint16_t rain = base->rain;
    uint16_t light = base->light;
    uint16_t warmth = base->warmth;

    /* A real observation can only ever push things further than the art
     * baseline, never back towards calm: a sunny sky with 70 km/h wind must
     * still show strong wind. */
    if (!observed) env->wind_dir_deg = LW_ENV_DIR_UNKNOWN;
    if (observed) {
        const uint16_t observed_wind = from_float(in->wind_kmh, WIND_FULL_KMH);
        const uint16_t observed_rain = from_float(in->precipitation_mm, RAIN_FULL_MM);
        if (observed_wind > wind) wind = observed_wind;
        if (env->art >= LW_ENV_ART_RAIN && observed_rain > rain) rain = observed_rain;
        if (in->wind_gust_kmh > 0.0f) {
            const uint16_t observed_gust = from_float(in->wind_gust_kmh, WIND_FULL_KMH);
            if (observed_gust > gust) gust = observed_gust;
        }
        if (in->wind_dir_deg >= 0 && in->wind_dir_deg < 360)
            env->wind_dir_deg = (uint16_t)in->wind_dir_deg;
    }

    if (night) {
        light = scale_percent(light, NIGHT_LIGHT_SCALE);
        warmth = scale_percent(warmth, NIGHT_WARMTH_SCALE);
        wind = scale_percent(wind, NIGHT_WIND_SCALE);
        gust = scale_percent(gust, NIGHT_WIND_SCALE);
    }

    env->cloud_cover = approach(env->cloud_cover, cloud, k_rate_cloud, elapsed_seconds);
    env->wind_speed = approach(env->wind_speed, wind, k_rate_wind, elapsed_seconds);
    env->wind_gust = approach(env->wind_gust, gust, k_rate_gust, elapsed_seconds);
    env->rain = approach(env->rain, rain, k_rate_rain, elapsed_seconds);
    env->light = approach(env->light, light, k_rate_light, elapsed_seconds);
    env->warmth = approach(env->warmth, warmth, k_rate_warmth, elapsed_seconds);

    /* Ground wetness follows the rain; puddles follow the wetness and outlive
     * it, so a shower leaves standing water that drains over many minutes. */
    const uint16_t wet_target = (uint16_t)(env->rain + (env->rain > 0 ? 150u : 0u));
    env->wetness = approach(env->wetness, clamp1000((int32_t)wet_target),
                            k_rate_wet, elapsed_seconds);
    const uint16_t puddle_target = (env->wetness >= 600) ? 1000u : 0u;
    env->puddles = approach(env->puddles, puddle_target, k_rate_puddle, elapsed_seconds);

    env->thunder = (env->art == LW_ENV_ART_STORM);
    env->thunder_level = approach(env->thunder_level, env->thunder ? 1000u : 0u,
                                  k_rate_thunder, elapsed_seconds);

    if (env->rain > 0) env->seconds_since_rain = 0;
    else env->seconds_since_rain += elapsed_seconds;
}
