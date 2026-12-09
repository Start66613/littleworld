/* Deterministic scene scheduling; not a speaker/codec test. SPDX-License-Identifier: MIT */
#undef NDEBUG
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lw_v52_scene_audio.h"
#include "lw_sfx.h"

static char ambience[24], cue[24];
static unsigned birds, rain, drip, step, splash, thunder, stops;

bool lw_sfx_play(const char *name)
{
    assert(strcmp(name, "thunder") == 0);
    ++thunder;
    return true;
}

bool lw_sfx_play_detail(const char *name)
{
    strcpy(cue, name);
    if (strcmp(name, "birds") == 0) ++birds;
    else if (strcmp(name, "rain-drop") == 0) ++rain;
    else if (strcmp(name, "water-drop") == 0) ++drip;
    else if (strcmp(name, "step-water") == 0) ++step;
    else if (strcmp(name, "splash") == 0) ++splash;
    else assert(!"unexpected ambient detail");
    return true;
}

bool lw_sfx_loop(const char *name)
{
    strcpy(ambience, name);
    return true;
}

void lw_sfx_stop_loop(void)
{
    ambience[0] = '\0';
    ++stops;
}

static void tick(const lw_env_state_t *env, bool night, uint32_t start, uint32_t amount)
{
    for (uint32_t elapsed = 0; elapsed <= amount; elapsed += 25)
        lw_v52_scene_audio_tick(env, night, start + elapsed);
}

int main(void)
{
    lw_env_state_t env = {.art = LW_ENV_ART_CLEAR, .quality = LW_ENV_QUALITY_FULL};
    tick(&env, false, 0, 22000);
    assert(strcmp(ambience, "wind") == 0 && birds == 1 && rain == 0);
    tick(&env, true, 22025, 60000);
    assert(birds == 1);
    lw_v52_scene_audio_puddle(true, 82300);
    assert(splash == 0);

    env.art = LW_ENV_ART_STORM;
    env.thunder_level = 100;
    env.puddles = 500;
    tick(&env, true, 83000, 8000);
    assert(strcmp(ambience, "rain") == 0 && thunder == 1);
    env.thunder_level = 0;
    lw_v52_scene_audio_tick(&env, true, 91025);
    env.thunder_level = 250;
    lw_v52_scene_audio_tick(&env, true, 91050);
    assert(thunder == 1); /* visual jitter does not create repeated cracks */
    env.thunder_level = 0;
    lw_v52_scene_audio_tick(&env, true, 92050);
    env.thunder_level = 250;
    tick(&env, true, 93000, 60000);
    assert(thunder == 2 && rain >= 2 && rain <= 6);
    lw_v52_scene_audio_puddle(false, 156000);
    lw_v52_scene_audio_puddle(true, 156025);
    assert(step == 1 && splash == 0);
    lw_v52_scene_audio_puddle(true, 159000);
    assert(splash == 1 && strcmp(cue, "splash") == 0);

    env.art = LW_ENV_ART_OVERCAST;
    env.wetness = 300;
    env.seconds_since_rain = 10;
    tick(&env, true, 160000, 18000);
    assert(strcmp(ambience, "wind") == 0 && drip == 1 && birds == 1);
    env.art = LW_ENV_ART_RAIN;
    env.quality = LW_ENV_QUALITY_REDUCED;
    const unsigned details_before = rain;
    tick(&env, false, 179000, 60000);
    assert(strcmp(ambience, "rain") == 0 && rain == details_before);
    env.quality = LW_ENV_QUALITY_OFF;
    tick(&env, false, 239025, 2500);
    assert(ambience[0] == '\0' && stops == 1);
    lw_v52_scene_audio_puddle(false, 242000);
    assert(step == 1);

    /* A timer wrap or a large catch-up renders at most the next scheduled cue. */
    env = (lw_env_state_t){.art = LW_ENV_ART_CLOUDY, .quality = LW_ENV_QUALITY_FULL};
    tick(&env, false, UINT32_MAX - 1000, 22000);
    assert(birds == 2);
    lw_v52_scene_audio_tick(&env, false, 400000000u);
    assert(birds == 3);
    lw_v52_scene_audio_stop();
    assert(ambience[0] == '\0' && stops == 2);
    env = (lw_env_state_t){.art = LW_ENV_ART_STORM, .quality = LW_ENV_QUALITY_FULL,
                           .thunder_level = 100, .puddles = 500};
    lw_v52_scene_audio_tick(&env, true, 400100000u);
    assert(strcmp(ambience, "rain") == 0 && thunder == 3);
    lw_v52_scene_audio_set_enabled(false);
    tick(&env, true, 400101000u, 22000u);
    lw_v52_scene_audio_puddle(true, 400124000u);
    assert(ambience[0] == '\0' && stops == 3 && thunder == 3 && splash == 1);
    lw_v52_scene_audio_set_enabled(true);
    lw_v52_scene_audio_tick(&env, true, 400125000u);
    assert(strcmp(ambience, "rain") == 0 && thunder == 4);
    lw_v52_scene_audio_stop();
    puts("v52 audio: transitions, daylight birds, rain drip, cooldowns, timer wrap and stop");
    return 0;
}
