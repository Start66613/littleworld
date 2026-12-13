/* SPDX-License-Identifier: MIT */
#include "lw_v52_weather_art.h"
#include "lw_pixel_utils.h"
#include "lw_storage.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include <stdio.h>
#include <string.h>

enum { WIDTH = 1024, HEIGHT = 600, HEADER = 16, FILE_BYTES = HEADER + WIDTH * HEIGHT * 2,
       RAIN_PACK_BYTES = 1359184 };
enum { WET_RECORDS = 4, WET_INDEX_BYTES = 8 + WET_RECORDS * 8 };
typedef struct {
    const uint8_t *pin;
    lv_image_dsc_t image;
    char name[80];
    uint32_t crc;
    unsigned wet_index; /* 1-based; zero is not a wet yard plate. */
} slot_t;
static const char WET_INDEX_FILE[] = "weather/wet-layout.bin";
static struct {
    lw_file_cache_t *cache, *courtyard_cache;
    char root[512];
    bool attached;
    slot_t slots[2];
    char pending[80];
    uint32_t requested;
    unsigned attempts;
    bool index_requested, index_valid, rejected_bench[2];
    uint32_t wet_crc[WET_RECORDS];
    lw_v52_wet_layout_t wet_layout[WET_RECORDS];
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
    art.index_requested = art.index_valid = false;
    art.rejected_bench[0] = art.rejected_bench[1] = false;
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

static void poll_wet_index(lw_file_cache_t *cache)
{
    if (art.index_valid) return;
    const uint8_t *data = lw_file_cache_borrow_ready(cache, WET_INDEX_FILE, 0, WET_INDEX_BYTES);
    if (data == NULL) {
        if (!art.index_requested)
            art.index_requested = lw_file_cache_prefetch(cache, WET_INDEX_FILE, 0, WET_INDEX_BYTES);
        return;
    }
    art.index_valid = memcmp(data, "LWWP0001", 8) == 0;
    for (unsigned i = 0; i < WET_RECORDS && art.index_valid; ++i) {
        const uint8_t *p = data + 8 + i * 8;
        art.index_valid = p[4] <= LW_V52_WET_LIVE_ALIGNED && !p[5] && !p[6] && !p[7];
        art.wet_crc[i] = (uint32_t)p[0] | (uint32_t)p[1] << 8 |
                         (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
        art.wet_layout[i] = (lw_v52_wet_layout_t)p[4];
    }
    lw_file_cache_unborrow(cache, data);
}

bool lw_v52_weather_art_wet_layout(const lv_image_dsc_t *image, lw_v52_wet_layout_t *layout)
{
    if (!art.index_valid || !layout) return false;
    for (unsigned i = 0; i < 2; ++i) {
        const slot_t *slot = &art.slots[i];
        if (image != &slot->image || !slot->pin || !slot->wet_index) continue;
        const unsigned j = slot->wet_index - 1;
        *layout = art.wet_crc[j] == slot->crc ? art.wet_layout[j] : LW_V52_WET_UNKNOWN;
        return true;
    }
    return false;
}

static const lv_image_dsc_t *get_weather_art(bool courtyard, lw_env_art_t weather, bool night,
                                             bool winter, bool empty_bench, bool *loading)
{
    if (loading != NULL) *loading = false;
    static const char *const names[] = {"clear", "cloudy", "overcast", "rain", "storm"};
    if (!art.attached || !art.cache || (!winter && (weather <= LW_ENV_ART_CLEAR || weather > LW_ENV_ART_STORM))) return NULL;
    /* The worker publishes a CRC with the borrowed bytes. Never select
     * the similarly named portrait plate for independent actors, and do
     * not CRC a 1.2 MiB image on the UI thread. */
    static const uint32_t bench_crc[2] = {0xc17ccf67u, 0x03afc63cu};
    if (empty_bench && (!winter || !courtyard || art.rejected_bench[night])) return NULL;
    const bool wet_yard = courtyard && !winter && weather >= LW_ENV_ART_RAIN;
    const bool need_crc = wet_yard || empty_bench;
    if (wet_yard) poll_wet_index(art.cache);
    char name[80];
    snprintf(name, sizeof(name), "weather/%s-%s-%s.lwr", courtyard ? "courtyard" : "room",
             empty_bench ? "bench-snow" : winter ? "snow" : names[weather], night ? "night" : "day");
    slot_t *free_slot = NULL;
    for (unsigned i = 0; i < 2; ++i) {
        slot_t *slot = &art.slots[i];
        if (slot->pin && strcmp(slot->name, name) == 0) return &slot->image;
        if (!slot->pin) free_slot = slot;
    }
    if (!free_slot) {
        if (loading != NULL) *loading = true;
        return NULL;
    }
    if (strcmp(name, art.pending) != 0) {
        snprintf(art.pending, sizeof(art.pending), "%s", name);
        art.attempts = 0;
    }
    uint32_t crc = 0;
    const uint8_t *file = need_crc ? lw_file_cache_borrow_ready_crc(art.cache, name, 0, FILE_BYTES, &crc)
                                  : lw_file_cache_borrow_ready(art.cache, name, 0, FILE_BYTES);
    const bool outstanding = art.attempts != 0 && lw_file_cache_stats(art.cache).pending != 0;
    bool pending = outstanding && art.attempts == 1;
    if (!file && !outstanding && art.attempts != 0) {
        /* No queue/worker activity means this attempt finished. Recheck
         * after the idle snapshot: it may have published between locks. */
        file = need_crc ? lw_file_cache_borrow_ready_crc(art.cache, name, 0, FILE_BYTES, &crc)
                        : lw_file_cache_borrow_ready(art.cache, name, 0, FILE_BYTES);
    }
    if (file != NULL) {
        if (empty_bench && crc != bench_crc[night]) {
            art.rejected_bench[night] = true;
            lw_file_cache_unborrow(art.cache, file);
            return NULL;
        }
        if (memcmp(file, "LWSR0001", 8) != 0 || file[8] + file[9] * 256u != WIDTH ||
            file[10] + file[11] * 256u != HEIGHT) {
            lw_file_cache_unborrow(art.cache, file);
            return NULL;
        }
        free_slot->pin = file;
        free_slot->crc = crc;
        free_slot->wet_index = wet_yard ? ((unsigned)weather - LW_ENV_ART_RAIN) * 2u + (night ? 2u : 1u) : 0u;
        free_slot->image = lw_pixel_rgb565_image(file + HEADER, WIDTH, HEIGHT, false);
        snprintf(free_slot->name, sizeof(free_slot->name), "%s", name);
        return &free_slot->image;
    }
    if (!outstanding && art.attempts < 2 && (art.attempts == 0 || lv_tick_elaps(art.requested) >= 3000)) {
        if (need_crc ? lw_file_cache_prefetch_crc(art.cache, name, 0, FILE_BYTES)
                    : lw_file_cache_prefetch(art.cache, name, 0, FILE_BYTES)) {
            art.requested = lv_tick_get();
            ++art.attempts;
        }
        /* A first attempt now queued (or unable to queue because it is
         * full) is still pending. A background retry must not re-cover
         * a stable legacy scene after the first attempt already failed. */
        pending = art.attempts <= 1;
    }
    if (loading != NULL) *loading = pending;
    return NULL;
}

const lv_image_dsc_t *lw_v52_weather_art_yard(lw_env_art_t weather, bool night, bool *loading)
{
    return get_weather_art(true, weather, night, false, false, loading);
}

const lv_image_dsc_t *lw_v52_weather_art_room(lw_env_art_t weather, bool night, bool *loading)
{
    return get_weather_art(false, weather, night, false, false, loading);
}

const lv_image_dsc_t *lw_v52_weather_art_snow(bool courtyard, bool night, bool *loading)
{
    return get_weather_art(courtyard, LW_ENV_ART_OVERCAST, night, true, false, loading);
}

const lv_image_dsc_t *lw_v52_weather_art_bench_snow(bool night)
{
    /* Keep showing the matching V6 clear plate while loading or if absent. */
    return get_weather_art(true, LW_ENV_ART_OVERCAST, night, true, true, NULL);
}

bool lw_v52_weather_art_is_snow(const lv_image_dsc_t *image)
{
    for (unsigned i = 0; i < 2; ++i)
        if (image == &art.slots[i].image && art.slots[i].pin != NULL)
            return strstr(art.slots[i].name, "-snow-") != NULL;
    return false;
}
