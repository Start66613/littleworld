/* Courtyard ambience. SPDX-License-Identifier: MIT */
#include "lw_v52_scene_audio.h"
#include "lw_sfx.h"

#include <string.h>

enum { DETAIL_NONE, DETAIL_BIRDS, DETAIL_RAIN };
enum { MIN_DETAIL_GAP = 4200, MIN_PUDDLE_GAP = 2300, MIN_THUNDER_GAP = 9000 };

static struct {
    uint32_t next_detail, last_detail, last_puddle, last_thunder, random;
    unsigned detail;
    bool active, full, wet, standing_water, has_detail, has_puddle, has_thunder, struck;
} sound;
static bool user_enabled = true;

static uint32_t delay_seconds(unsigned detail, bool first)
{
    sound.random = sound.random * 1664525u + 1013904223u;
    const unsigned spread = (sound.random >> 24) % 8;
    if (detail == DETAIL_BIRDS) return (first ? 11u : 22u) + spread;
    if (detail == DETAIL_RAIN) return (first ? 5u : 10u) + spread;
    return (first ? 7u : 15u) + spread;
}

static bool after(uint32_t now, uint32_t start, uint32_t interval)
{
    return now - start >= interval;
}

static bool detail_clear(uint32_t now)
{
    return (!sound.has_detail || after(now, sound.last_detail, MIN_DETAIL_GAP)) &&
           (!sound.has_puddle || after(now, sound.last_puddle, MIN_PUDDLE_GAP)) &&
           (!sound.has_thunder || after(now, sound.last_thunder, MIN_DETAIL_GAP));
}

void lw_v52_scene_audio_tick(const lw_env_state_t *env, bool night, uint32_t now)
{
    const lw_env_art_t art = env ? env->art : LW_ENV_ART_CLEAR;
    /* Match the visible rain threshold used by lw_v52_effects_update.
     * The caller has already reconciled this sample with the presented plate. */
    const bool snow = env && env->sky == LW_ENV_SKY_SNOW;
    sound.wet = env && !snow && env->rain >= 100u &&
                (art == LW_ENV_ART_RAIN || art == LW_ENV_ART_STORM);
    sound.full = !env || env->quality == LW_ENV_QUALITY_FULL;
    sound.standing_water = env && !snow && env->puddles >= 100u;
    const bool enabled = user_enabled && (!env || env->quality != LW_ENV_QUALITY_OFF);
    if (!enabled) {
        if (sound.active) lw_v52_scene_audio_stop();
        return;
    }
    if (!sound.active) {
        sound.active = true;
        sound.random = now ^ 0x87be76d5u;
    }
    lw_sfx_loop(sound.wet ? "rain" : "wind");

    const bool thunder = sound.wet && art == LW_ENV_ART_STORM && env->thunder_level > 0;
    if (thunder && !sound.struck &&
        (!sound.has_thunder || after(now, sound.last_thunder, MIN_THUNDER_GAP))) {
        /* Weather details are invalidated by a loop change or scene exit.
         * A normal action request would continue in the dry scene. */
        if (lw_sfx_play_detail("thunder")) {
            sound.struck = true;
            sound.last_thunder = now;
            sound.has_thunder = true;
        }
    }
    if (!thunder) sound.struck = false;

    unsigned detail = DETAIL_NONE;
    if (sound.full) {
        if (sound.wet) detail = DETAIL_RAIN;
        else if (!night && (art == LW_ENV_ART_CLEAR || art == LW_ENV_ART_CLOUDY)) detail = DETAIL_BIRDS;
    }
    if (detail != sound.detail) {
        sound.detail = detail;
        sound.next_detail = now + delay_seconds(detail, true) * 1000u;
    }
    if (detail == DETAIL_NONE || (int32_t)(now - sound.next_detail) < 0) return;
    sound.next_detail = now + delay_seconds(detail, false) * 1000u;
    if (!detail_clear(now)) return;
    const char *name = detail == DETAIL_RAIN ? "rain-drop" : "birds";
    if (lw_sfx_play_detail(name)) {
        sound.last_detail = now;
        sound.has_detail = true;
    }
}

void lw_v52_scene_audio_puddle(bool splash, uint32_t now)
{
    if (!sound.active || !sound.full || !sound.standing_water || !detail_clear(now)) return;
    if (lw_sfx_play_detail(splash ? "splash" : "step-water")) {
        sound.last_puddle = now;
        sound.has_puddle = true;
    }
}

void lw_v52_scene_audio_stop(void)
{
    lw_sfx_stop_loop();
    memset(&sound, 0, sizeof(sound));
}

void lw_v52_scene_audio_set_enabled(bool enabled)
{
    user_enabled = enabled;
    if (!enabled && sound.active) lw_v52_scene_audio_stop();
}
