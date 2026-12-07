/* SPDX-License-Identifier: MIT */
#include "lw_v52_weather_art.h"
#include "lw_pixel_utils.h"
#include "lw_storage.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <stdio.h>
#include <string.h>

enum { WIDTH = 1024, HEIGHT = 600, HEADER = 16, FILE_BYTES = HEADER + WIDTH * HEIGHT * 2 };
typedef struct { const uint8_t *pin; lv_image_dsc_t image; char name[80]; } slot_t;
static struct {
    lw_file_cache_t *cache;
    slot_t slots[2];
    char pending[80];
    uint32_t requested;
    unsigned attempts;
} art;

void lw_v52_weather_art_start(const char *root)
{
    if (art.cache != NULL || root == NULL || root[0] == '\0') return;
    /* One displayed file plus at most one replacement. This budget does not
     * allocate pixels up front. All reads and allocations occur in the worker. */
    art.cache = lw_file_cache_open(root, 2u * FILE_BYTES + 1536u * 1024u);
}

lw_file_cache_t *lw_v52_weather_art_cache(void) { return art.cache; }
lw_file_cache_stats_t lw_v52_weather_art_stats(void) { return lw_file_cache_stats(art.cache); }

void lw_v52_weather_art_release(const lv_image_dsc_t *image)
{
    if (!image) return;
    for (unsigned i = 0; i < 2; ++i) {
        slot_t *slot = &art.slots[i];
        if (image != &slot->image || slot->pin == NULL) continue;
        lv_image_cache_drop(&slot->image);
        lw_file_cache_unborrow(art.cache, slot->pin);
        memset(slot, 0, sizeof(*slot));
        return;
    }
}

void lw_v52_weather_art_clear(void)
{
    for (unsigned i = 0; i < 2; ++i) lw_v52_weather_art_release(&art.slots[i].image);
    if (art.cache != NULL) lw_file_cache_invalidate(art.cache);
    art.pending[0] = '\0';
    art.attempts = 0;
}

void lw_v52_weather_art_stop(void)
{
    lw_v52_weather_art_clear();
    if (art.cache != NULL) lw_file_cache_close(art.cache);
    memset(&art, 0, sizeof(art));
}

lw_env_art_t lw_v52_visible_weather(const lw_env_state_t *env)
{
    if (env == NULL) return LW_ENV_ART_CLEAR;
    if (env->art >= LW_ENV_ART_RAIN && env->rain < 0.12f)
        return env->cloud_cover > 0.55f ? LW_ENV_ART_OVERCAST : LW_ENV_ART_CLOUDY;
    if (env->art < LW_ENV_ART_RAIN && env->rain >= 0.12f) return LW_ENV_ART_RAIN;
    return env->art;
}

const lv_image_dsc_t *lw_v52_weather_art_get(bool courtyard, lw_env_art_t weather, bool night)
{
    static const char *const names[] = {"clear", "cloudy", "overcast", "rain", "storm"};
    if (!art.cache || weather <= LW_ENV_ART_CLEAR || weather > LW_ENV_ART_STORM) return NULL;
    char name[80];
    snprintf(name, sizeof(name), "weather/%s-%s-%s.lwr", courtyard ? "courtyard" : "room",
             names[weather], night ? "night" : "day");
    slot_t *free_slot = NULL;
    for (unsigned i = 0; i < 2; ++i) {
        slot_t *slot = &art.slots[i];
        if (slot->pin && strcmp(slot->name, name) == 0) return &slot->image;
        if (!slot->pin) free_slot = slot;
    }
    if (!free_slot) return NULL;
    const uint8_t *file = lw_file_cache_borrow_ready(art.cache, name, 0, FILE_BYTES);
    if (file != NULL) {
        if (memcmp(file, "LWSR0001", 8) != 0 || file[8] + file[9] * 256u != WIDTH ||
            file[10] + file[11] * 256u != HEIGHT) {
            lw_file_cache_unborrow(art.cache, file);
            return NULL;
        }
        free_slot->pin = file;
        free_slot->image = lw_pixel_rgb565_image(file + HEADER, WIDTH, HEIGHT, false);
        snprintf(free_slot->name, sizeof(free_slot->name), "%s", name);
        return &free_slot->image;
    }
    if (strcmp(name, art.pending) != 0) {
        snprintf(art.pending, sizeof(art.pending), "%s", name);
        art.attempts = 0;
    }
    if (art.attempts < 2 && (art.attempts == 0 || lv_tick_elaps(art.requested) >= 3000)) {
        if (lw_file_cache_prefetch(art.cache, name, 0, FILE_BYTES)) {
            art.requested = lv_tick_get();
            ++art.attempts;
        }
    }
    return NULL;
}
