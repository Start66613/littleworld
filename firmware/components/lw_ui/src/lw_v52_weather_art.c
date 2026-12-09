/* SPDX-License-Identifier: MIT */
#include "lw_v52_weather_art.h"
#include "lw_pixel_utils.h"
#include "lw_storage.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <stdio.h>
#include <string.h>

enum { WIDTH = 1024, HEIGHT = 600, HEADER = 16, FILE_BYTES = HEADER + WIDTH * HEIGHT * 2,
       RAIN_PACK_BYTES = 1359184 };
typedef struct { const uint8_t *pin; lv_image_dsc_t image; char name[80]; } slot_t;
static struct {
    lw_file_cache_t *cache, *courtyard_cache;
    char root[512];
    bool attached;
    slot_t slots[2];
    char pending[80];
    uint32_t requested;
    unsigned attempts;
} art;

void lw_v52_weather_art_start(const char *root)
{
    if (art.attached || root == NULL || root[0] == '\0' || strlen(root) >= sizeof(art.root)) return;
    /* Within a V5 session the room and courtyard share one immutable root.
     * A new session calls shutdown before binding a different card root. */
    if (art.root[0] != '\0' && strcmp(art.root, root) != 0) return;
    if (art.root[0] == '\0') strcpy(art.root, root);
    art.attached = true;
    /* One displayed file plus at most one replacement. This budget does not
     * allocate pixels up front. All reads and allocations occur in the worker. */
    if (art.cache == NULL) art.cache = lw_file_cache_open_async(root, 2u * FILE_BYTES + 1536u * 1024u);
}

lw_file_cache_t *lw_v52_weather_art_cache(void) { return art.attached ? art.cache : NULL; }

lw_file_cache_t *lw_v52_weather_art_courtyard_cache(void)
{
    if (!art.attached) return NULL;
    if (!art.courtyard_cache) art.courtyard_cache = lw_file_cache_open_async(art.root, FILE_BYTES + RAIN_PACK_BYTES);
    return art.courtyard_cache;
}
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
    if (!art.attached) return;
    lw_v52_weather_art_clear();
    if (art.courtyard_cache != NULL) lw_file_cache_invalidate(art.courtyard_cache);
    art.attached = false;
}

void lw_v52_weather_art_shutdown(void)
{
    lw_v52_weather_art_stop();
    /* Only stop the workers when destroying the entire app, before storage
     * is unmounted. Scene changes only invalidate their generation. */
    lw_file_cache_close(art.cache);
    lw_file_cache_close(art.courtyard_cache);
    memset(&art, 0, sizeof(art));
}

bool lw_v52_weather_art_is_loaded(const lv_image_dsc_t *image)
{
    for (unsigned i = 0; i < 2; ++i)
        if (image == &art.slots[i].image && art.slots[i].pin != NULL) return true;
    return false;
}

const lv_image_dsc_t *lw_v52_weather_art_get(bool courtyard, lw_env_art_t weather, bool night)
{
    static const char *const names[] = {"clear", "cloudy", "overcast", "rain", "storm"};
    if (!art.attached || !art.cache || weather <= LW_ENV_ART_CLEAR || weather > LW_ENV_ART_STORM) return NULL;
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
