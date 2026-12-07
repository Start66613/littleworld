/* SPDX-License-Identifier: MIT */
#include "lw_environment.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static int checks;

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            return 1;                                                          \
        }                                                                      \
        checks++;                                                              \
    } while (0)

static lw_env_settings_t settings(lw_env_mode_t mode, lw_env_art_t manual, bool night)
{
    lw_env_settings_t s;
    memset(&s, 0, sizeof(s));
    s.mode = mode;
    s.manual_art = manual;
    s.quality = LW_ENV_QUALITY_FULL;
    s.night = night;
    return s;
}

static lw_env_weather_input_t observed(int wmo)
{
    lw_env_weather_input_t in;
    memset(&in, 0, sizeof(in));
    in.valid = true;
    in.wmo = wmo;
    in.is_day = true;
    in.wind_dir_deg = -1;
    return in;
}

static int test_wmo_classification(void)
{
    /* The five states V5.2 ships must be reachable from real WMO codes. */
    CHECK(lw_env_sky_from_wmo(0) == LW_ENV_SKY_CLEAR);
    CHECK(lw_env_sky_from_wmo(1) == LW_ENV_SKY_PARTLY_CLOUDY);
    CHECK(lw_env_sky_from_wmo(2) == LW_ENV_SKY_CLOUDY);
    CHECK(lw_env_sky_from_wmo(3) == LW_ENV_SKY_OVERCAST);
    CHECK(lw_env_sky_from_wmo(51) == LW_ENV_SKY_DRIZZLE);
    CHECK(lw_env_sky_from_wmo(61) == LW_ENV_SKY_RAIN);
    CHECK(lw_env_sky_from_wmo(63) == LW_ENV_SKY_RAIN);
    CHECK(lw_env_sky_from_wmo(80) == LW_ENV_SKY_RAIN);
    CHECK(lw_env_sky_from_wmo(65) == LW_ENV_SKY_HEAVY_RAIN);
    CHECK(lw_env_sky_from_wmo(82) == LW_ENV_SKY_HEAVY_RAIN);
    CHECK(lw_env_sky_from_wmo(95) == LW_ENV_SKY_THUNDERSTORM);
    CHECK(lw_env_sky_from_wmo(96) == LW_ENV_SKY_THUNDERSTORM);
    CHECK(lw_env_sky_from_wmo(99) == LW_ENV_SKY_THUNDERSTORM);
    /* Conditions with no artwork still classify honestly. */
    CHECK(lw_env_sky_from_wmo(45) == LW_ENV_SKY_FOG);
    CHECK(lw_env_sky_from_wmo(48) == LW_ENV_SKY_FOG);
    CHECK(lw_env_sky_from_wmo(66) == LW_ENV_SKY_FREEZING);
    CHECK(lw_env_sky_from_wmo(71) == LW_ENV_SKY_SNOW);
    CHECK(lw_env_sky_from_wmo(86) == LW_ENV_SKY_SNOW);
    /* Anything unrecognised must not become "clear". */
    CHECK(lw_env_sky_from_wmo(100) == LW_ENV_SKY_UNKNOWN);
    CHECK(lw_env_sky_from_wmo(-1) == LW_ENV_SKY_UNKNOWN);
    CHECK(lw_env_sky_from_wmo(4) == LW_ENV_SKY_UNKNOWN);
    return 0;
}

static int test_art_mapping(void)
{
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_CLEAR) == LW_ENV_ART_CLEAR);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_PARTLY_CLOUDY) == LW_ENV_ART_CLOUDY);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_CLOUDY) == LW_ENV_ART_CLOUDY);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_OVERCAST) == LW_ENV_ART_OVERCAST);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_DRIZZLE) == LW_ENV_ART_RAIN);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_RAIN) == LW_ENV_ART_RAIN);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_HEAVY_RAIN) == LW_ENV_ART_RAIN);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_THUNDERSTORM) == LW_ENV_ART_STORM);

    /* The rule that matters: no artwork must never be reported as sunny. */
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_FOG) == LW_ENV_ART_OVERCAST);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_FREEZING) == LW_ENV_ART_OVERCAST);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_SNOW) == LW_ENV_ART_OVERCAST);
    CHECK(lw_env_art_for_sky(LW_ENV_SKY_UNKNOWN) == LW_ENV_ART_OVERCAST);
    CHECK(lw_env_art_is_fallback(LW_ENV_SKY_FOG));
    CHECK(lw_env_art_is_fallback(LW_ENV_SKY_SNOW));
    CHECK(lw_env_art_is_fallback(LW_ENV_SKY_UNKNOWN));
    CHECK(!lw_env_art_is_fallback(LW_ENV_SKY_CLEAR));
    CHECK(!lw_env_art_is_fallback(LW_ENV_SKY_RAIN));

    CHECK(strcmp(lw_env_art_name(LW_ENV_ART_STORM), "storm") == 0);
    CHECK(strcmp(lw_env_sky_name(LW_ENV_SKY_HEAVY_RAIN), "heavy-rain") == 0);
    CHECK(strcmp(lw_env_art_name(LW_ENV_ART_COUNT), "invalid") == 0);
    return 0;
}

static int test_modes(void)
{
    lw_env_state_t env;
    lw_env_neutral(&env);
    CHECK(env.art == LW_ENV_ART_OVERCAST);
    CHECK(env.sky == LW_ENV_SKY_UNKNOWN);

    /* OFF renders the user's choice and never consults an observation. */
    const lw_env_settings_t off = settings(LW_ENV_MODE_OFF, LW_ENV_ART_CLEAR, false);
    const lw_env_weather_input_t storm = observed(99);
    lw_env_step(&env, &storm, &off, 1);
    CHECK(env.art == LW_ENV_ART_CLEAR);
    CHECK(env.sky == LW_ENV_SKY_UNKNOWN);

    /* MANUAL does the same. */
    const lw_env_settings_t manual = settings(LW_ENV_MODE_MANUAL, LW_ENV_ART_RAIN, false);
    lw_env_step(&env, &storm, &manual, 1);
    CHECK(env.art == LW_ENV_ART_RAIN);
    CHECK(env.sky == LW_ENV_SKY_UNKNOWN);

    /* AUTO follows the observation. */
    const lw_env_settings_t auto_ = settings(LW_ENV_MODE_AUTO, LW_ENV_ART_CLEAR, false);
    lw_env_step(&env, &storm, &auto_, 1);
    CHECK(env.art == LW_ENV_ART_STORM);
    CHECK(env.sky == LW_ENV_SKY_THUNDERSTORM);

    /* AUTO with no usable observation is neutral, not sunny. */
    lw_env_weather_input_t invalid = observed(0);
    invalid.valid = false;
    lw_env_step(&env, &invalid, &auto_, 1);
    CHECK(env.art == LW_ENV_ART_OVERCAST);
    CHECK(env.sky == LW_ENV_SKY_UNKNOWN);
    lw_env_step(&env, NULL, &auto_, 1);
    CHECK(env.art == LW_ENV_ART_OVERCAST);

    /* An out-of-range manual art must not escape the enum. */
    const lw_env_settings_t broken = settings(LW_ENV_MODE_MANUAL, LW_ENV_ART_COUNT, false);
    lw_env_step(&env, NULL, &broken, 1);
    CHECK(env.art == LW_ENV_ART_OVERCAST);
    return 0;
}

static int test_transitions_are_gradual(void)
{
    lw_env_state_t env;
    lw_env_neutral(&env);
    const lw_env_settings_t auto_ = settings(LW_ENV_MODE_AUTO, LW_ENV_ART_CLEAR, false);
    const lw_env_weather_input_t rain = observed(63);

    /* One second of rain must not snap the whole world to a storm look. */
    lw_env_step(&env, &rain, &auto_, 1);
    CHECK(env.art == LW_ENV_ART_RAIN);
    CHECK(env.rain > 0);
    CHECK(env.rain < 200);
    CHECK(env.light > 500);          /* still bright-ish after one second */
    CHECK(env.wetness < 100);

    /* Rain keeps building. */
    for (int i = 0; i < 60; i++) lw_env_step(&env, &rain, &auto_, 1);
    CHECK(env.rain == 700);
    /* Normal rain wets the ground to 85%; only a storm saturates it. */
    CHECK(env.wetness == 850);
    CHECK(env.puddles > 0);

    /* Rain stops: the sky clears at once but the ground stays wet. */
    const lw_env_weather_input_t clear = observed(0);
    lw_env_step(&env, &clear, &auto_, 1);
    CHECK(env.art == LW_ENV_ART_CLEAR);
    CHECK(env.rain > 0);             /* still raining visually for a moment */
    for (int i = 0; i < 40; i++) lw_env_step(&env, &clear, &auto_, 1);
    CHECK(env.rain == 0);
    CHECK(env.wetness > 0);          /* ground does not dry instantly */
    CHECK(env.puddles > 0);          /* and the puddles are still there */

    /* Long after the rain the puddles finally drain. */
    for (int i = 0; i < 60; i++) lw_env_step(&env, &clear, &auto_, 60);
    CHECK(env.wetness == 0);
    CHECK(env.puddles == 0);
    CHECK(env.seconds_since_rain > 0);
    return 0;
}

static int test_puddles_outlive_wetness(void)
{
    lw_env_state_t env;
    lw_env_neutral(&env);
    const lw_env_settings_t auto_ = settings(LW_ENV_MODE_AUTO, LW_ENV_ART_CLEAR, false);
    const lw_env_weather_input_t rain = observed(65);
    for (int i = 0; i < 120; i++) lw_env_step(&env, &rain, &auto_, 1);
    CHECK(env.wetness == 850);
    CHECK(env.puddles == 1000);

    const lw_env_weather_input_t clear = observed(0);
    uint32_t wet_zero_at = 0, puddle_zero_at = 0;
    for (uint32_t t = 1; t <= 2000; t++) {
        lw_env_step(&env, &clear, &auto_, 1);
        if (!wet_zero_at && env.wetness == 0) wet_zero_at = t;
        if (!puddle_zero_at && env.puddles == 0) puddle_zero_at = t;
    }
    CHECK(wet_zero_at > 0);
    CHECK(puddle_zero_at > wet_zero_at);
    return 0;
}

static int test_observation_only_pushes_up(void)
{
    lw_env_state_t env;
    lw_env_neutral(&env);
    const lw_env_settings_t auto_ = settings(LW_ENV_MODE_AUTO, LW_ENV_ART_CLEAR, false);
    lw_env_weather_input_t windy = observed(0);
    windy.wind_kmh = 45.0f;          /* 750 normalised */
    windy.wind_gust_kmh = 55.0f;
    windy.wind_dir_deg = 270;
    for (int i = 0; i < 60; i++) lw_env_step(&env, &windy, &auto_, 1);
    CHECK(env.art == LW_ENV_ART_CLEAR);
    CHECK(env.wind_speed >= 700);   /* a clear sky still shows real wind */
    CHECK(env.wind_gust >= 900);
    CHECK(env.wind_dir_deg == 270);

    /* An unknown direction must not overwrite a known one with garbage. */
    lw_env_weather_input_t calm = observed(0);
    calm.wind_dir_deg = -1;
    lw_env_step(&env, &calm, &auto_, 1);
    CHECK(env.wind_dir_deg == 270);

    /* A calm observation must not be able to fake wind that is not there. */
    for (int i = 0; i < 120; i++) lw_env_step(&env, &calm, &auto_, 1);
    CHECK(env.wind_speed <= 200);
    return 0;
}

static int test_night_and_thunder(void)
{
    lw_env_state_t day, night;
    lw_env_neutral(&day);
    lw_env_neutral(&night);
    const lw_env_weather_input_t clear = observed(0);
    const lw_env_settings_t day_s = settings(LW_ENV_MODE_AUTO, LW_ENV_ART_CLEAR, false);
    const lw_env_settings_t night_s = settings(LW_ENV_MODE_AUTO, LW_ENV_ART_CLEAR, true);
    for (int i = 0; i < 120; i++) {
        lw_env_step(&day, &clear, &day_s, 1);
        lw_env_step(&night, &clear, &night_s, 1);
    }
    CHECK(day.night == false);
    CHECK(night.night == true);
    CHECK(day.light == 1000);
    CHECK(night.light == 350);
    CHECK(night.light < day.light);
    CHECK(night.warmth < day.warmth);
    CHECK(!day.thunder);

    lw_env_state_t storm;
    lw_env_neutral(&storm);
    const lw_env_weather_input_t thunder = observed(95);
    for (int i = 0; i < 60; i++) lw_env_step(&storm, &thunder, &day_s, 1);
    CHECK(storm.art == LW_ENV_ART_STORM);
    CHECK(storm.thunder == true);
    CHECK(storm.thunder_level == 1000);
    CHECK(storm.rain == 1000);
    /* A storm is the only state that saturates the ground. */
    CHECK(storm.wetness == 1000);

    const lw_env_weather_input_t calm = observed(0);
    for (int i = 0; i < 120; i++) lw_env_step(&storm, &calm, &day_s, 1);
    CHECK(storm.thunder == false);
    CHECK(storm.thunder_level == 0);
    return 0;
}

static int test_catchup_and_determinism(void)
{
    lw_env_state_t a, b;
    lw_env_neutral(&a);
    lw_env_neutral(&b);
    const lw_env_settings_t auto_ = settings(LW_ENV_MODE_AUTO, LW_ENV_ART_CLEAR, false);
    const lw_env_weather_input_t rain = observed(63);

    /* A standby gap must be clamped, not replayed. */
    lw_env_step(&a, &rain, &auto_, 100000u);
    CHECK(a.rain == 700);
    CHECK(a.wetness == 850);
    CHECK(a.puddles == 1000);
    CHECK(a.seconds_since_art_change == LW_ENV_MAX_CATCHUP_SECONDS);

    /* Same inputs, same state. Both structs are zeroed first because memcmp
     * would otherwise compare padding bytes that lw_env_init never writes. */
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    lw_env_init(&a, 1);
    lw_env_init(&b, 1);
    for (int i = 0; i < 50; i++) {
        lw_env_step(&a, &rain, &auto_, 3);
        lw_env_step(&b, &rain, &auto_, 3);
    }
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);

    /* Zero elapsed still resolves the art state but moves nothing else. */
    const uint16_t rain_before = a.rain;
    const lw_env_weather_input_t clear = observed(0);
    lw_env_step(&a, &clear, &auto_, 0);
    CHECK(a.art == LW_ENV_ART_CLEAR);
    CHECK(a.rain == rain_before);

    /* NULL guards. */
    lw_env_step(NULL, &rain, &auto_, 1);
    lw_env_step(&a, &rain, NULL, 1);
    lw_env_neutral(NULL);
    lw_env_init(NULL, 0);
    CHECK(a.art == LW_ENV_ART_CLEAR);
    return 0;
}

int main(void)
{
    if (test_wmo_classification()) return 1;
    if (test_art_mapping()) return 1;
    if (test_modes()) return 1;
    if (test_transitions_are_gradual()) return 1;
    if (test_puddles_outlive_wetness()) return 1;
    if (test_observation_only_pushes_up()) return 1;
    if (test_night_and_thunder()) return 1;
    if (test_catchup_and_determinism()) return 1;
    printf("environment model: %d checks passed\n", checks);
    return 0;
}
