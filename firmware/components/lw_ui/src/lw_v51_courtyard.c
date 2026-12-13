/* Little World courtyard. SPDX-License-Identifier: MIT */
#include "lw_v51_courtyard.h"
#include "lw_lwfa.h"
#include "lw_v52_pet_habits.h"
#include "lw_v52_cat_life.h"
#include "lw_v52_pet_shadow.h"
#include "lw_sfx.h"
#include "lw_v52_effects.h"
#include "lw_v52_lighting.h"
#include "lw_v52_scene_audio.h"
#include "lw_v52_weather_art.h"
#include "lw_v52_scene_nav.h"
#include "lw_v52_yard_breath.h"
#include "lw_v52_yard_idle.h"
#include "lw_v52_wardrobe.h"
#include "lw_weather.h"
#include "lw_pixel_utils.h"
#include "lw_v6_runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "lw_path.h"
#include "src/misc/cache/instance/lv_image_cache.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <stdatomic.h>
#endif
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#elif !defined(_WIN32)
#include <pthread.h>
#endif

LV_FONT_DECLARE(lw_font_18);
LV_FONT_DECLARE(lw_font_22);

enum {
    WIDTH = 1024, HEIGHT = 600, ROOM_HEADER = 16,
    ROOM_SIZE = ROOM_HEADER + WIDTH * HEIGHT * 2,
    PACK_LIMIT = 8 * 1024 * 1024, PACK_CLIPS = 48,
    READ_CHUNK = 16 * 1024,
    PATH_LIMIT = 512, AMBIENT_TICK_MS = 32, MOTION_TICK_MS = 16
};

typedef enum { DOG, CAT, SLIME, PETS, DRAGON = PETS, COUPLE, ACTORS } actor_id_t;
typedef enum { WET_NONE, WET_BAKED_UNKNOWN, WET_BAKED, WET_LIVE, WET_LIVE_ALIGNED } wet_plate_t;
enum { SHELTER_DURATION = 1520 };
static const int shelter_x[PETS] = {684, 382, 546};
static const int shelter_y[PETS] = {408, 410, 416};

static const char *const backgrounds[] = {"courtyard-day.lwr", "courtyard-night.lwr"};
static const char *const empty_bench[] = {
    "weather/courtyard-bench-empty-day.lwr", "weather/courtyard-bench-empty-night.lwr"
};

/* Integer 4x scaling. Pixels stay in flash; the loader never opens an
 * extra file, takes a full-resolution buffer, or waits for this illustration. */
enum { LOAD_ART_W = 256, LOAD_ART_H = 150, WEATHER_REVEAL_MS = 1800, LOADER_FAILURE_MS = 10000 };
static const uint16_t loading_pixels[] = {
#include "lw_v52_courtyard_loading.inc"
};
_Static_assert(sizeof(loading_pixels) == LOAD_ART_W * LOAD_ART_H * 2u, "loading art size");
static const lv_image_dsc_t loading_art = {
    .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565,
               .w = LOAD_ART_W, .h = LOAD_ART_H, .stride = LOAD_ART_W * 2},
    .data_size = sizeof(loading_pixels), .data = (const uint8_t *)loading_pixels,
};

typedef struct {
    int x, y;
    unsigned rest_ms;
} perch_t;

/* Foot contacts in the finished 1024x600 artwork. */
static const perch_t dog_route[] = {
    {286, 450, 3600}, {329, 464, 1300}, {440, 491, 2200},
    {344, 459, 650}, {371, 319, 2400}, {344, 459, 650},
    {359, 484, 1700}, {298, 472, 2450},
};
static const perch_t cat_route[] = {
    {775, 450, 1400}, {701, 454, 650}, {696, 319, 2600},
    {702, 451, 1400}, {521, 466, 950}, {372, 451, 750}, {253, 442, 600},
    {234, 223, 2900}, {253, 442, 850}, {411, 469, 1000},
    {591, 466, 1450}, {747, 464, 600},
};
static const perch_t slime_route[] = {
    {659, 504, 4500}, {578, 527, 2000}, {505, 485, 2000},
    {368, 460, 920}, {371, 319, 2100}, {370, 463, 1550}, {525, 518, 2000},
};

static const struct {
    const char *name;
    const perch_t *route;
    unsigned count;
} pets[PETS] = {
    {"dog", dog_route, sizeof(dog_route) / sizeof(dog_route[0])},
    {"cat", cat_route, sizeof(cat_route) / sizeof(cat_route[0])},
    {"slime", slime_route, sizeof(slime_route) / sizeof(slime_route[0])},
};

/* The cat's window approach runs behind the dog's paving route. */
static const actor_id_t pet_layers[PETS] = {CAT, DOG, SLIME};

typedef struct {
    const uint8_t *pixels;
    unsigned width, height, anchor_x, anchor_y, frames, frame_ms;
} clip_t;

typedef struct {
    unsigned x, y, width, height;
} frame_bounds_t;

/* The Windows simulator uses the same asynchronous pipeline without needing
 * MSVC's experimental C11 atomics support. */
#ifdef _WIN32
typedef volatile LONG loader_atomic_t;
static void loader_init(loader_atomic_t *value, unsigned n) { *value = (LONG)n; }
static unsigned loader_get(loader_atomic_t *value) { return (unsigned)InterlockedCompareExchange(value, 0, 0); }
static unsigned loader_set(loader_atomic_t *value, unsigned n) { return (unsigned)InterlockedExchange(value, (LONG)n); }
static unsigned loader_drop_ref(loader_atomic_t *value) { return (unsigned)InterlockedDecrement(value); }
#else
typedef atomic_uint loader_atomic_t;
static void loader_init(loader_atomic_t *value, unsigned n) { atomic_init(value, n); }
static unsigned loader_get(loader_atomic_t *value) { return atomic_load_explicit(value, memory_order_acquire); }
static unsigned loader_set(loader_atomic_t *value, unsigned n) { return atomic_exchange_explicit(value, n, memory_order_acq_rel); }
static unsigned loader_drop_ref(loader_atomic_t *value) { return atomic_fetch_sub_explicit(value, 1, memory_order_acq_rel) - 1u; }
#endif

typedef enum {
    LOAD_PENDING, LOAD_FIRST_BACKDROP, LOAD_COMPLETE, LOAD_FAILED
} load_stage_t;

typedef struct {
    char root[PATH_LIMIT];
    uint8_t *backdrop[2];
    struct {
        char name[13];
        clip_t clip;
        uint32_t offset;
    } clips[PACK_CLIPS];
    unsigned clip_count;
    size_t motion_bytes, largest_clip;
    bool requested_night, first_night, independent;
    loader_atomic_t refs, stage, canceled;
} request_t;

typedef enum {
    PET_STANDING, PET_LYING, PET_RISING, PET_LOWERING,
    PET_EXITING, PET_AWAY, PET_ENTERING
} pet_phase_t;

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t picture;
    clip_t idle, idle_left, walk, walk_left, tap;
    clip_t stand, stand_left, rest, rest_left, rise, rise_left, jump, jump_left;
    const clip_t *shown;
    uint8_t *frame_pixels;
    size_t frame_capacity, failed_capacity;
    unsigned frame, perch, travel_ms;
    int x, y, contact_x, contact_y, light_x, light_y;
    lw_pet_shadow_t shadow;
    const clip_t *shadow_jump_clip;
    unsigned shadow_jump_frame;
    uint32_t shadow_sampled;
    bool shadow_night;
    int shadow_lift, shadow_last_lift, shadow_jump_lift;
    uint32_t last_motion, light_updated;
    uint32_t habit_rng, excursion_started, excursion_wait, pause_ms;
    unsigned light_buffer;
    bool normal_buffer;
    pet_phase_t phase;
    bool left, shown_mirrored, reacting, settle, ready_to_move, react_after_rise, completed_first_tour;
} actor_t;

static loader_atomic_t loader_busy;

static struct {
    char root[PATH_LIMIT];
    lv_obj_t *scene, *backdrop, *message, *return_label, *heart;
    lv_obj_t *loading, *loading_picture, *loading_dots[3];
    unsigned loading_phase;
    bool weather_pending, weather_procedural;
    uint32_t loading_started;
    lv_timer_t *timer;
    request_t *request;
    struct {
        const uint8_t *pin, *normals;
        const clip_t *active;
        uint32_t last_request[2];
        unsigned requests[2];
        bool invalid[2];
    } walk_normals[PETS];
    lv_image_dsc_t backgrounds[2];
    actor_t actor[ACTORS];
    actor_t face[2], shelter_patch;
    struct {
        const uint8_t *pin;
        unsigned w, h, frames, frame_ms, shown, advances, requests, queued;
        uint32_t last_frame, last_request, last_prefetch;
        bool active, night, valid, failed;
    } shelter;
    frame_bounds_t slime_bounds[32];
    clip_t breathing[2];
    yard_breath_t winter_breath;
    yard_idle_t winter_idle;
    struct {
        const uint8_t *pin;
        lv_image_dsc_t image;
        uint32_t asked[2];
        unsigned attempts[2];
        bool invalid[2], night;
    } lounge;
    clip_t faces[2][2], rain_faces[2][2], rain_breathing[2];
    unsigned rain_head_mask;
    const lv_image_dsc_t *waiting_wet;
    lw_env_art_t waiting_art, shown_art;
    wet_plate_t wet;
    int approach_x[PETS], approach_y[PETS];
    uint32_t shelter_started;
    bool approaching, waiting_night, shown_night, wet_assets;
    bool nap_legacy_plate, nap_legacy_night;
    lw_env_art_t nap_legacy_art;
    lw_file_cache_t *rain_cache;
    const uint8_t *rain_pin;
    uint32_t rain_requested, alternate_requested;
    unsigned rain_attempts, alternate_attempts;
    const uint8_t *alternate_pin;
    void (*return_room)(void);
    lv_point_t pressed;
    uint32_t dragon_started, dragon_wait, heart_started, breath_started;
    int heart_y;
    bool night, backdrop_ready, ready, failed, tracking, flying, heart_visible, fast_timer;
    bool weather_started, alternate_invalid;
} court;

static unsigned u16(const uint8_t *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static bool request_canceled(request_t *request)
{
    return loader_get(&request->canceled) != 0;
}

/* Validate the same wire-format and payload spans as the room/embedded
 * readers, but retain the courtyard's texture alignment and clip limits. */
static bool pack_record(const uint8_t *record, lwfa_header_t header, clip_t *clip, uint32_t *offset)
{
    const lwfa_record_t r = lwfa_record_read(record);
    uint32_t frame_bytes;
    if (r.width == 0 || r.width > 512 || r.height == 0 || r.height > 384 ||
        r.anchor_x < 0 || r.anchor_x > (int)r.width || r.anchor_y < 0 || r.anchor_y > (int)r.height ||
        r.frames == 0 || r.frames > 32 || r.duration < 20 || r.duration > 2000 ||
        (r.offset & 1u) != 0 || (r.frames > 1 && (r.width * r.height & 1u) != 0) ||
        lwfa_frame_span(header, r, &frame_bytes) != LWFA_OK) return false;
    *clip = (clip_t){NULL, r.width, r.height, (unsigned)r.anchor_x, (unsigned)r.anchor_y,
                     r.frames, r.duration};
    *offset = r.offset;
    return true;
}

static bool read_pixels(request_t *request, FILE *file, uint8_t *dst, size_t offset, size_t bytes)
{
    if (request_canceled(request) || fseek(file, (long)offset, SEEK_SET) != 0) return false;
    for (size_t done = 0; done < bytes;) {
        size_t chunk = READ_CHUNK - (offset + done) % READ_CHUNK;
        if (chunk > bytes - done) chunk = bytes - done;
        if (request_canceled(request) || fread(dst + done, 1, chunk, file) != chunk) return false;
        done += chunk;
    }
    return !request_canceled(request);
}

static FILE *open_asset(request_t *request, const char *name, size_t *bytes)
{
    char path[PATH_LIMIT + 32];
    if (request_canceled(request) || !lw_path_join(path, sizeof(path), request->root, name)) return NULL;
    FILE *file = fopen(path, "rb");
    if (file == NULL) return NULL;
    const long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    if (size < LWFA_HEADER_BYTES || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    *bytes = (size_t)size;
    return file;
}

static bool valid_backdrop(const uint8_t *header)
{
    return memcmp(header, "LWSR0001", 8) == 0 && u16(header + 8) == WIDTH && u16(header + 10) == HEIGHT;
}

static uint8_t *read_backdrop(request_t *request, const char *name)
{
    size_t size;
    FILE *file = open_asset(request, name, &size);
    if (file == NULL) return NULL;
    uint8_t header[ROOM_HEADER];
    uint8_t *data = NULL;
    if (size == ROOM_SIZE && fread(header, 1, sizeof(header), file) == sizeof(header) &&
        valid_backdrop(header) && !request_canceled(request)) {
        data = lw_pixel_alloc(size);
        if (data != NULL) {
            memcpy(data, header, sizeof(header));
            if (!read_pixels(request, file, data + sizeof(header), sizeof(header), size - sizeof(header))) {
                free(data);
                data = NULL;
            }
        }
    }
    fclose(file);
    return data;
}

/* Read only the ranges consumed by the renderer. In particular, never hold
 * all three generations of the dragon at once (one is selected at runtime),
 * and the corrected dry daytime girl has no independent blink overlay. */
static bool used_dry_clip(const char *name)
{
    static const char *const fixed[] = {"couple.day", "couple.night", "boy.day", "boy.night", "girl.night"};
    static const char *const suffix[] = {
        "", ".walk", ".left", ".idleL", ".tap", ".stand", ".standL",
        ".rest", ".restL", ".rise", ".riseL", ".jump", ".jumpL",
    };
    for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); ++i)
        if (strcmp(name, fixed[i]) == 0) return true;
    for (unsigned i = 0; i < PETS; ++i) {
        const size_t length = strlen(pets[i].name);
        if (strncmp(name, pets[i].name, length) != 0) continue;
        for (size_t j = 0; j < sizeof(suffix) / sizeof(suffix[0]); ++j)
            if (strcmp(name + length, suffix[j]) == 0) return true;
    }
    return false;
}

/* The generated standing and rising clips disagree with the authored
 * resting coat even in daylight. Grade saturated orange fur against the
 * resting reference, before the shared lantern/rain lighting stage.
 * The walk clips are included to avoid a second color jump on departure.
 * Recolor the loader's own copy once; there is no extra buffer/frame work.
 * Exact stock clip fingerprints leave custom packs of the same size alone. */
static bool match_dog_coat(request_t *request, const char *name, const clip_t *clip, uint8_t *data)
{
    const bool stand = clip->frames == 16 && clip->width == 124 && clip->height == 94 &&
                       strcmp(name, "dog.stand") == 0;
    const bool rise = clip->frames == 15 && clip->width == 136 && clip->height == 95 &&
                      strcmp(name, "dog.rise") == 0;
    const bool stride = clip->frames == 5 && clip->width == 120 && clip->height == 88 &&
                        (strcmp(name, "dog.walk") == 0 || strcmp(name, "dog.left") == 0);
    if (!stand && !rise && !stride) return true;
    const uint32_t stock = stand ? UINT32_C(0x1b283a81) : rise ? UINT32_C(0x463ae12a) :
                           strcmp(name, "dog.walk") == 0 ? UINT32_C(0xed030823) : UINT32_C(0x62f91285);
    const size_t pixels = (size_t)clip->width * clip->height;
    const size_t bytes = pixels * 3u * clip->frames;
    uint32_t digest = UINT32_C(2166136261);
    for (size_t i = 0; i < bytes; ++i) {
        if (i % READ_CHUNK == 0 && request_canceled(request)) return false;
        digest = (digest ^ data[i]) * UINT32_C(16777619);
    }
    if (digest != stock) return true;

    for (unsigned frame = 0; frame < clip->frames; ++frame) {
        if (request_canceled(request)) return false;
        if (rise && frame == 0) continue; /* This frame already matches dog.rest. */
        const bool crouched = rise && frame <= 6;
        const int red_bias = crouched || (stride && frame == 2) ? 0 : -1;
        const int green_bias = stride ? (frame == 0 ? -2 : -1) :
                               crouched ? (frame <= 3 ? 2 : 1) : 0;
        const int blue_bias = stride ? (frame == 1 || frame == 3 ? 1 : 0) : crouched ? 2 : 1;
        uint8_t *rgb = data + (size_t)frame * pixels * 3u;
        const uint8_t *alpha = rgb + pixels * 2u;
        for (size_t i = 0; i < pixels; ++i) {
            if (alpha[i] == 0) continue;
            const unsigned value = u16(rgb + 2u * i);
            int r = (int)(value >> 11);
            int g = (int)((value >> 5) & 63u);
            int b = (int)(value & 31u);
            /* Reject white fur, black outlines and pink tongue. Feather
             * by chroma so the correction retains the coat's shading. */
            if (r < 10 || r - g / 2 < 4 || g / 2 - b < 4) continue;
            const int chroma = r - b;
            const int weight = chroma <= 8 ? 0 : chroma < 16 ? chroma - 8 : 8;
            r += (weight * red_bias - 4) / 8;
            g += (weight * green_bias + (green_bias < 0 ? -4 : 4)) / 8;
            b += (weight * blue_bias + 4) / 8;
            const unsigned graded = (unsigned)(r << 11 | g << 5 | b);
            rgb[2u * i] = (uint8_t)graded;
            rgb[2u * i + 1] = (uint8_t)(graded >> 8);
        }
    }
    return true;
}

static bool load_clip(request_t *request, FILE *file, unsigned i, size_t *budget)
{
    clip_t *clip = &request->clips[i].clip;
    if (clip->pixels != NULL || clip->frames == 0 || request_canceled(request)) return false;
    const size_t bytes = (size_t)clip->width * clip->height * clip->frames * 3u;
    /* Reject a malformed index which duplicates oversized spans. All selected
     * ranges together are bounded by the original container's file size. */
    if (bytes > *budget) return false;
    uint8_t *data = lw_pixel_alloc(bytes);
    if (data == NULL) return false;
    if (!read_pixels(request, file, data, request->clips[i].offset, bytes) ||
        !match_dog_coat(request, request->clips[i].name, clip, data)) {
        free(data);
        return false;
    }
    *budget -= bytes;
    request->motion_bytes += bytes;
    if (bytes > request->largest_clip) request->largest_clip = bytes;
    clip->pixels = data;
    return true;
}

static void read_motion_pack(request_t *request)
{
    size_t size;
    FILE *file = open_asset(request, "courtyard.lwfa", &size);
    if (file == NULL) return;
    uint8_t header[LWFA_HEADER_BYTES];
    lwfa_header_t info;
    if (size <= PACK_LIMIT && fread(header, 1, sizeof(header), file) == sizeof(header) &&
        lwfa_header(header, sizeof(header), size, PACK_CLIPS, &info) == LWFA_OK) {
        request->clip_count = info.records;
        for (unsigned i = 0; i < request->clip_count && !request_canceled(request); ++i) {
            uint8_t record[LWFA_RECORD_BYTES];
            if (fread(record, 1, sizeof(record), file) != sizeof(record)) {
                request->clip_count = 0;
                break;
            }
            memcpy(request->clips[i].name, record, sizeof(request->clips[i].name) - 1u);
            (void)pack_record(record, info, &request->clips[i].clip,
                              &request->clips[i].offset);
        }
        size_t budget = size - LWFA_HEADER_BYTES - request->clip_count * LWFA_RECORD_BYTES;
        for (unsigned i = 0; i < request->clip_count && !request_canceled(request); ++i) {
            if (used_dry_clip(request->clips[i].name)) (void)load_clip(request, file, i, &budget);
        }
        static const char *const dragons[] = {"dragon.flap", "dragon.glide", "dragon"};
        for (unsigned v = 0; v < sizeof(dragons) / sizeof(dragons[0]) && !request_canceled(request); ++v)
            for (unsigned i = 0; i < request->clip_count; ++i)
                if (strcmp(request->clips[i].name, dragons[v]) == 0 && load_clip(request, file, i, &budget))
                    goto done;
    }
done:
    fclose(file);
}

static void request_release(request_t *request)
{
    if (request == NULL) return;
    if (loader_drop_ref(&request->refs) != 0) return;
    for (unsigned i = 0; i < 2; ++i) free(request->backdrop[i]);
    for (unsigned i = 0; i < request->clip_count; ++i) free((void *)request->clips[i].clip.pixels);
    free(request);
}

static void load_assets(request_t *request)
{
    /* Publish one visible full-resolution plate before opening motion.
     * The other time of day is only requested when it is needed. */
    const bool night = request->requested_night;
    request->first_night = night;
    const char *const *plates=request->independent?empty_bench:backgrounds;
    request->backdrop[night] = read_backdrop(request, plates[night]);
    if (request->backdrop[night] == NULL) {
        request->first_night = !night;
        request->backdrop[!night] = read_backdrop(request, plates[!night]);
        if (request->backdrop[!night] == NULL) {
            loader_set(&request->stage, LOAD_FAILED);
            return;
        }
    }
    loader_set(&request->stage, LOAD_FIRST_BACKDROP);
    read_motion_pack(request);
    loader_set(&request->stage, LOAD_COMPLETE);
}

#ifdef ESP_PLATFORM
static void courtyard_loader(void *context)
#elif defined(_WIN32)
static DWORD WINAPI courtyard_loader(void *context)
#else
static void *courtyard_loader(void *context)
#endif
{
    request_t *request = context;
    load_assets(request);
    request_release(request);
    loader_set(&loader_busy, 0);
#ifdef ESP_PLATFORM
    vTaskDeleteWithCaps(NULL);
#elif defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}

static void start_request(void)
{
    if (court.request != NULL) return;
    if (loader_set(&loader_busy, 1) != 0) return;
    request_t *request = calloc(1, sizeof(*request));
    if (request == NULL) {
        loader_set(&loader_busy, 0);
        court.failed = true;
        return;
    }
    memcpy(request->root, court.root, strlen(court.root) + 1);
    request->requested_night = court.night;
    request->independent = lw_v6_active();
    loader_init(&request->refs, 2);
    loader_init(&request->stage, LOAD_PENDING);
    loader_init(&request->canceled, 0);
    court.request = request;
#ifdef ESP_PLATFORM
    /* As for book I/O, keep transient SD worker stacks out of internal RAM. */
    if (xTaskCreateWithCaps(courtyard_loader, "lw_courtyard", 6144, request, 3, NULL,
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS) return;
    ESP_LOGE("lw_scene", "worker creation failed: lw_v51_courtyard");
#elif defined(_WIN32)
    HANDLE worker = CreateThread(NULL, 0, courtyard_loader, request, 0, NULL);
    if (worker != NULL) { CloseHandle(worker); return; }
#else
    pthread_t worker;
    if (pthread_create(&worker, NULL, courtyard_loader, request) == 0) {
        (void)pthread_detach(worker);
        return;
    }
#endif
    loader_set(&request->stage, LOAD_FAILED);
    request_release(request);
    loader_set(&loader_busy, 0);
}

static clip_t find_pack_clip(const uint8_t *pack, size_t size, const char *name)
{
    lwfa_header_t header;
    if (lwfa_header(pack, size, size, PACK_CLIPS, &header) != LWFA_OK) return (clip_t){0};
    const uint8_t *record = lwfa_record_find(pack + LWFA_HEADER_BYTES,
                                            size - LWFA_HEADER_BYTES, header.records, name);
    clip_t clip;
    uint32_t offset;
    if (!record || !pack_record(record, header, &clip, &offset)) return (clip_t){0};
    clip.pixels = pack + offset;
    return clip;
}

static clip_t find_clip(const request_t *request, const char *name)
{
    for (unsigned i = 0; i < request->clip_count; ++i)
        if (strcmp(request->clips[i].name, name) == 0)
            return request->clips[i].clip.pixels ? request->clips[i].clip : (clip_t){0};
    return (clip_t){0};
}

/* The only moving outdoor light interaction is the existing lantern control.
 * Its source coincides with the glass center in the 1024x600 night paintings.
 * The art already includes light on the wall and paving; light only the
 * independent moving sprites, not the whole image or the baked umbrella. */
static const lw_light_scene_t courtyard_lantern = {
    .ambient_r = 78, .ambient_g = 88, .ambient_b = 116,
    .lamp = {{.x = 781, .y = 84, .depth = 195, .radius = 470,
              .intensity = 630, .r = 255, .g = 176, .b = 94}},
    .lamp_count = 1,
};

static const lw_light_scene_t courtyard_rain_light = {
    .ambient_r = 173, .ambient_g = 185, .ambient_b = 200
};

static int light_cell(int value)
{
    /* Contact-point grid: geometry changes with movement, not just per clip.
     * Keep CPU work bounded when an actor changes screen position at 60Hz. */
    enum { LIGHT_GRID = 8 };
    return (value < 0 ? value - LIGHT_GRID / 2 : value + LIGHT_GRID / 2) / LIGHT_GRID * LIGHT_GRID;
}

static void mirror_frame(uint8_t *dst, const uint8_t *src, unsigned w, unsigned h)
{
    const size_t pixels = (size_t)w * h;
    const uint16_t *src_color = (const uint16_t *)src;
    uint16_t *dst_color = (uint16_t *)dst;
    const uint8_t *src_alpha = src + pixels * 2u;
    uint8_t *dst_alpha = dst + pixels * 2u;
    for (unsigned row = 0; row < h; ++row) {
        const size_t offset = (size_t)row * w;
        for (unsigned col = 0; col < w; ++col) {
            const size_t pixel = offset + w - 1u - col;
            dst_color[offset + col] = src_color[pixel];
            dst_alpha[offset + col] = src_alpha[pixel];
        }
    }
}

static void compact_frame(uint8_t *dst, const uint8_t *src, unsigned w, unsigned h, frame_bounds_t bounds)
{
    const uint8_t *src_alpha = src + (size_t)w * h * 2u;
    uint8_t *dst_alpha = dst + (size_t)bounds.width * bounds.height * 2u;
    /* Relighting writes the full planar surface. Collapse all color rows
     * before the alpha rows so compaction also works in-place after lighting. */
    for (unsigned row = 0; row < bounds.height; ++row) {
        const size_t src_row = (size_t)(bounds.y + row) * w + bounds.x;
        const size_t dst_row = (size_t)row * bounds.width;
        memmove(dst + dst_row * 2u, src + src_row * 2u, bounds.width * 2u);
    }
    for (unsigned row = 0; row < bounds.height; ++row) {
        const size_t src_row = (size_t)(bounds.y + row) * w + bounds.x;
        const size_t dst_row = (size_t)row * bounds.width;
        memmove(dst_alpha + dst_row, src_alpha + src_row, bounds.width);
    }
}

/* Optional artist-authored map must match every original sprite frame. Do
 * not try to line up one map by hand on other clips or mirrored artwork.
 * The art cache owns SD reads; a card without this file still works. */
static const uint8_t *walk_normal(const clip_t *clip, unsigned frame)
{
    static const char *const paths[PETS][2] = {
        {"lighting/dog.walk.lwn", "lighting/dog.left.lwn"},
        {"lighting/cat.walk.lwn", "lighting/cat.left.lwn"},
        {"lighting/slime.walk.lwn", NULL},
    };
    unsigned id = 0, direction = 0;
    for (; id < PETS; ++id) {
        if (clip == &court.actor[id].walk) break;
        if (clip == &court.actor[id].walk_left) { direction = 1; break; }
    }
    if (id == PETS || !paths[id][direction] || court.walk_normals[id].invalid[direction]) return NULL;
    lw_file_cache_t *cache = lw_v52_weather_art_cache();
    if (cache == NULL) return NULL;
    if (court.walk_normals[id].active != clip) {
        if (court.walk_normals[id].pin != NULL)
            lw_file_cache_unborrow(cache, court.walk_normals[id].pin);
        court.walk_normals[id].pin = court.walk_normals[id].normals = NULL;
        court.walk_normals[id].active = clip;
    }
    if (court.walk_normals[id].normals == NULL) {
        const char *path = paths[id][direction];
        const size_t bytes = lw_lighting_normal_pack_size(clip->width, clip->height, clip->frames);
        /* Largest shipped pack is slime.walk, 340,096 bytes. At most one
         * orientation per animal is pinned so wind/backdrop reads still fit. */
        if (bytes == 0 || bytes > 352u * 1024u) return NULL;
        const uint8_t *pin = lw_file_cache_borrow_ready(cache, path, 0, bytes);
        if (pin != NULL) {
            const uint8_t *normals = lw_lighting_normal_pack(pin, bytes, clip->width, clip->height, clip->frames);
            if (!normals) {
                court.walk_normals[id].invalid[direction] = true;
                lw_file_cache_unborrow(cache, pin);
                return NULL;
            }
            court.walk_normals[id].pin = pin;
            court.walk_normals[id].normals = normals;
        } else {
            uint32_t *last_request = &court.walk_normals[id].last_request[direction];
            unsigned *requests = &court.walk_normals[id].requests[direction];
            if ((*requests == 0 || lv_tick_elaps(*last_request) >= (*requests == 1 ? 3500u : 15000u)) &&
                lw_file_cache_prefetch(cache, path, 0, bytes)) {
                if (*requests < 2u) ++*requests;
                *last_request = lv_tick_get();
            }
            return NULL;
        }
    }
    return court.walk_normals[id].normals + (size_t)frame * clip->width * clip->height * 3u;
}

static const lw_light_scene_t courtyard_day_shadow = {
    .lamp = {{.x = 216, .y = 6, .depth = 270, .radius = 1230, .intensity = 250}},
    .lamp_count = 1,
};

static void courtyard_pet_shadow(actor_t *actor, const clip_t *clip, unsigned frame, int x, int y)
{
    if (!actor->shadow.object) return;
    const int ground_y = y + actor->shadow_lift;
    /* High perches belong to the painted bench/window, not the ground plane.
     * Only the open paving receives dynamic decals; some rain plates already
     * paint their own shelter shadows so do not darken the shelter twice. */
    if (ground_y < 426 || court.wet != WET_NONE) {
        lw_pet_shadow_hide(&actor->shadow);
        return;
    }
    int lift = actor->shadow_lift;
    if (clip == &actor->jump || clip == &actor->jump_left) {
        if (actor->shadow_jump_clip != clip || actor->shadow_jump_frame != frame) {
            actor->shadow_jump_clip = clip;
            actor->shadow_jump_frame = frame;
            const size_t pixels = (size_t)clip->width * clip->height;
            const uint8_t *alpha = clip->pixels + pixels * (3u * frame + 2u);
            int foot = (int)clip->height - 1;
            for (; foot >= 0; --foot) {
                bool solid = false;
                for (unsigned u = 1; u < clip->width; u += 3)
                    if (alpha[(size_t)foot * clip->width + u] >= 156u) { solid = true; break; }
                if (solid) break;
            }
            actor->shadow_jump_lift = foot >= 0 && (int)clip->anchor_y > foot + 3 ?
                                     (int)clip->anchor_y - foot - 3 : 0;
        }
        lift += actor->shadow_jump_lift;
    }
    const bool dog = actor == &court.actor[DOG];
    const bool slime = actor == &court.actor[SLIME];
    const bool lying = clip == &actor->rest || clip == &actor->rest_left || actor->phase == PET_LYING;
    const int width = dog ? (lying ? 30 : 25) : slime ? 17 : (lying ? 22 : 19);
    const lw_light_scene_t *scene = court.night ? &courtyard_lantern : &courtyard_day_shadow;
    const int contact = court.night ? 64 : 70;
    /* Merge small sub-foot updates. Large translations, lamp switches
     * and airborne poses keep immediately following the animal. */
    const int sx = (x + 1) & ~1, sy = (ground_y - 1) & ~1;
    const uint32_t now = lv_tick_get();
    if (!lift && !actor->shadow_last_lift && actor->shadow.visible &&
        actor->shadow_night == court.night && now - actor->shadow_sampled < 75u &&
        abs(actor->shadow.x - sx) < 6 && abs(actor->shadow.y - sy) < 4) return;
    actor->shadow_sampled = now;
    actor->shadow_night = court.night;
    lw_pet_shadow_update(&actor->shadow, sx, sy, width, lying ? 8 : 6, lift,
                         ground_y < 443 ? contact * (ground_y - 425) / 18 : contact, scene, 1u);
}

static void pose(actor_t *actor, const clip_t *clip, unsigned frame, int x, int y)
{
    if (actor->object == NULL || clip->pixels == NULL) return;
    const bool animal = actor == &court.actor[DOG] || actor == &court.actor[CAT] ||
                        actor == &court.actor[SLIME] || actor == &court.actor[DRAGON];
    const bool wet_day = animal && (court.wet == WET_LIVE || court.wet == WET_LIVE_ALIGNED);
    const unsigned light_mode = animal && court.night ? 1u : wet_day ? 2u : 0u;
    const size_t pixels = (size_t)clip->width * clip->height;
    uint8_t *replacement = NULL;
    if (light_mode != 0 && pixels * 3u > actor->frame_capacity &&
        pixels * 3u > actor->failed_capacity) {
        /* Most pets reuse the same buffer needed for mirror or walking crop.
         * Single-frame packs and the dragon have no day buffer; allocate one
         * only when first needed. Never repeatedly retry a failing allocation. */
        replacement = lw_pixel_alloc(pixels * 3u);
        if (replacement == NULL) actor->failed_capacity = pixels * 3u;
    }
    const bool has_buffer = replacement != NULL || actor->frame_capacity >= pixels * 3u;
    const bool mirror = actor != &court.actor[SLIME] && actor->left && has_buffer &&
                        (clip == &actor->stand || clip == &actor->rest ||
                         clip == &actor->rise || clip == &actor->jump);
    const bool compact = actor == &court.actor[SLIME] && clip == &actor->walk &&
                         has_buffer && court.slime_bounds[frame].width > 0;
    const frame_bounds_t bounds = compact ? court.slime_bounds[frame] :
                                  (frame_bounds_t){0, 0, clip->width, clip->height};
    const unsigned light = has_buffer ? light_mode : 0u;
    const uint8_t *normals = light ? walk_normal(clip, frame) : NULL;
    const int anchor_x = mirror ? (int)clip->width - 1 - (int)clip->anchor_x : (int)clip->anchor_x;
    const int anchor_y = (int)clip->anchor_y;
    bool new_position_light = false;
    if (light) {
        const int lx = light_cell(x), ly = light_cell(y);
        if (actor->light_buffer != light || ((lx != actor->light_x || ly != actor->light_y) &&
                                     lv_tick_elaps(actor->light_updated) >= 96u)) {
            actor->light_x = lx;
            actor->light_y = ly;
            actor->light_updated = lv_tick_get();
            new_position_light = true;
        }
    }
    if (actor->shown != clip || actor->frame != frame || actor->shown_mirrored != mirror ||
        actor->light_buffer != light || actor->normal_buffer != (normals != NULL) ||
        new_position_light || replacement != NULL) {
        if (actor->picture.data != NULL) lv_image_cache_drop(&actor->picture);
        uint8_t *old_buffer = NULL;
        if (replacement != NULL) {
            old_buffer = actor->frame_pixels;
            actor->frame_pixels = replacement;
            actor->frame_capacity = pixels * 3u;
        }
        const uint8_t *source = clip->pixels + pixels * 3u * frame;
        const bool shaded = light &&
            lw_lighting_rgb565a8(actor->frame_pixels, source, normals, clip->width,
                                 clip->height, actor->light_x - anchor_x,
                                 actor->light_y - anchor_y, mirror,
                                 light == 1u ? &courtyard_lantern : &courtyard_rain_light);
        if (shaded) {
            source = actor->frame_pixels;
        } else if (mirror) {
            mirror_frame(actor->frame_pixels, source, clip->width, clip->height);
            source = actor->frame_pixels;
        }
        if (compact) {
            compact_frame(actor->frame_pixels, source, clip->width, clip->height, bounds);
            source = actor->frame_pixels;
        }
        actor->picture = lw_pixel_rgb565_image(source, bounds.width, bounds.height, true);
        lv_image_set_src(actor->object, &actor->picture);
        free(old_buffer);
        lv_obj_invalidate(actor->object);
        actor->shown = clip;
        actor->frame = frame;
        actor->shown_mirrored = mirror;
        actor->light_buffer = light;
        actor->normal_buffer = shaded && normals != NULL;
    }
    courtyard_pet_shadow(actor, clip, frame, x, y);
    actor->shadow_last_lift = actor->shadow_lift;
    actor->contact_x = x;
    actor->contact_y = y;
    x -= anchor_x - (int)bounds.x;
    y -= anchor_y - (int)bounds.y;
    if (x != actor->x || y != actor->y) {
        lv_obj_set_pos(actor->object, x, y);
        actor->x = x;
        actor->y = y;
    }
}

static void pose_pet_lift(actor_t *actor, const clip_t *clip, unsigned frame, int x, int y, int lift)
{
    actor->shadow_lift = lift;
    pose(actor, clip, frame, x, y - lift);
    actor->shadow_lift = 0;
}

/* Sampled signatures of the six shipped wet LWRs. Unknown backgrounds are
 * never overpainted with a second set of heads or pets. The V52 storm plates
 * are byte-identical to the original rain animation's source art. */
static wet_plate_t identify_wet_plate(const lv_image_dsc_t *image)
{
    lw_v52_wet_layout_t layout;
    if (lw_v52_weather_art_wet_layout(image, &layout)) {
        switch (layout) {
        case LW_V52_WET_BAKED: return WET_BAKED;
        case LW_V52_WET_LIVE: return WET_LIVE;
        case LW_V52_WET_LIVE_ALIGNED: return WET_LIVE_ALIGNED;
        case LW_V52_WET_UNKNOWN: return WET_BAKED_UNKNOWN;
        }
    }
    uint32_t hash = UINT32_C(2166136261);
    for (unsigned y = 19; y < HEIGHT; y += 23) for (unsigned x = 11; x < WIDTH; x += 17) {
        hash = (hash ^ u16(image->data + ((size_t)y * WIDTH + x) * 2u)) * UINT32_C(16777619);
    }
    switch (hash) {
    case 0x82a5afa9u: case 0x573431eeu: return WET_BAKED;
    case 0x767487e5u: case 0x64f00f0bu: return WET_LIVE;
    case 0x880ff3e2u: case 0x4249ac20u: return WET_LIVE_ALIGNED;
    default: return WET_BAKED_UNKNOWN;
    }
}

static bool umbrella_scene(void) { return court.wet != WET_NONE; }

static void breathe(void)
{
    if (lw_v6_active()) return;
    actor_t *couple = &court.actor[COUPLE];
    const lv_image_dsc_t *plate = lv_image_get_src(court.backdrop);
    const bool snow = lw_v52_weather_art_is_snow(plate);
    const lw_env_state_t *env = lw_v52_environment();
    const bool full=court.ready && env && env->quality==LW_ENV_QUALITY_FULL;
    const bool authored=yard_idle_step(&court.winter_idle,court.scene,court.backdrop,
                                      snow ? plate : NULL,court.shown_night,full,lv_tick_get());
    yard_breath_step(&court.winter_breath, court.scene, court.backdrop, snow && !authored ? plate : NULL,
                     court.shown_night, full && !authored,
                     lv_tick_elaps(court.breath_started));
    if (couple->object == NULL) return;
    if (snow || plate == &court.lounge.image) {
        lv_obj_add_flag(couple->object, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const bool rain = court.wet == WET_LIVE_ALIGNED && court.shown_night == court.night;
    const clip_t *clip = rain ? &court.rain_breathing[court.shown_night] : &court.breathing[court.night];
    if ((!rain && (umbrella_scene() || court.backgrounds[court.night].data == NULL)) || clip->pixels == NULL) {
        lv_obj_add_flag(couple->object, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const unsigned frame = (lv_tick_elaps(court.breath_started) / clip->frame_ms) % clip->frames;
    pose(couple, clip, frame, 533, 278);
    lv_obj_remove_flag(couple->object, LV_OBJ_FLAG_HIDDEN);
}

static void animate_faces(void)
{
    if (lw_v6_active()) return;
    static const struct {
        int x, y, rain_x, rain_y;
        unsigned period, offset;
    } people[] = {
        {420, 145, 420, 140, 5700, 1000},
        {532, 150, 542, 146, 7300, 3400},
    };
    const bool base_plate = lv_image_get_src(court.backdrop) == &court.backgrounds[court.night];
    const bool rain = court.wet == WET_LIVE_ALIGNED && court.shown_night == court.night;
    court.rain_head_mask = 0;
    const uint32_t elapsed = lv_tick_elaps(court.breath_started);
    for (unsigned i = 0; i < 2; ++i) {
        actor_t *face = &court.face[i];
        const clip_t *clip = rain ? &court.rain_faces[i][court.shown_night] : &court.faces[i][court.night];
        if (face->object == NULL) continue;
        const unsigned time = (elapsed + people[i].offset) % people[i].period;
        /* Weather overlays never touch a different painting. Preserve the
         * original open eyes between blinks and the corrected dry day face. */
        if ((!rain && (!base_plate || (i == 1 && !court.night))) || clip->pixels == NULL ||
            time < clip->frame_ms || time >= clip->frames * clip->frame_ms) {
            lv_obj_add_flag(face->object, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        pose(face, clip, time / clip->frame_ms, rain ? people[i].rain_x : people[i].x,
             rain ? people[i].rain_y : people[i].y);
        if (rain) court.rain_head_mask |= 1u << i;
        lv_obj_remove_flag(face->object, LV_OBJ_FLAG_HIDDEN);
    }
}

/* The authored courtyard always arrives as a complete matched portrait on
 * an empty-bench base. Never alpha-overlay it over the baked default couple. */
static void release_lounge(void)
{
    if (!court.lounge.pin) return;
    lv_image_cache_drop(&court.lounge.image);
    lw_file_cache_unborrow(lw_v52_weather_art_cache(), court.lounge.pin);
    court.lounge.pin = NULL;
    court.lounge.image = (lv_image_dsc_t){0};
}

static const lv_image_dsc_t *cool_dry_lounge(const lw_env_state_t *env, bool night)
{
    static const char *const files[] = {
        "weather/courtyard-lounge-day.lwr", "weather/courtyard-lounge-night.lwr",
    };
    /* CRC validates the exact published, real empty-bench composite. It is
     * calculated by the SD worker, not in the UI loop. */
    static const uint32_t expected[] = {UINT32_C(0xe3347ecb), UINT32_C(0x66e98337)};
    const unsigned choices = LW_OUTFIT_BIT(LW_OUTFIT_BASE) | LW_OUTFIT_BIT(LW_OUTFIT_LOUNGE);
    if (!court.ready || !env || env->art != LW_ENV_ART_CLEAR || env->rain ||
        env->sky == LW_ENV_SKY_SNOW || court.lounge.invalid[night]) return NULL;
    lw_weather_snapshot_t weather = {0};
    if (lw_weather_is_enabled()) lw_weather_get(&weather);
    const lw_wardrobe_context_t context = lw_wardrobe_context(env, true,
        weather.valid && !weather.stale, weather.temperature_c);
    if (lw_wardrobe_local(context, choices) != LW_OUTFIT_LOUNGE) return NULL;
    lw_file_cache_t *cache = lw_v52_weather_art_cache();
    if (!cache) return NULL;

    /* If the lighting phase changed, let the caller switch the backdrop and
     * release the old pin before borrowing the new phase. Keep the old art's
     * memory valid until it is no longer referenced by the visible image. */
    if (court.lounge.pin && court.lounge.night != night) return NULL;
    const uint32_t now = lv_tick_get();
    if (!court.lounge.pin) {
        uint32_t crc = 0;
        const uint8_t *pin = lw_file_cache_borrow_ready_crc(cache, files[night], 0, ROOM_SIZE, &crc);
        if (!pin) {
            const unsigned attempts = court.lounge.attempts[night];
            const uint32_t elapsed = now - court.lounge.asked[night];
            if (attempts >= 2 && elapsed >= 2000u) court.lounge.invalid[night] = true;
            else if ((attempts == 0 || (attempts < 2 && elapsed >= 2000u)) &&
                     lw_file_cache_prefetch_crc(cache, files[night], 0, ROOM_SIZE)) {
                ++court.lounge.attempts[night];
                court.lounge.asked[night] = now;
            }
            return NULL;
        }
        if (crc != expected[night] || !valid_backdrop(pin)) {
            lw_file_cache_unborrow(cache, pin);
            court.lounge.invalid[night] = true;
            return NULL;
        }
        court.lounge.pin = pin;
        court.lounge.night = night;
        court.lounge.attempts[night] = 0;
        court.lounge.image = lw_pixel_rgb565_image(pin + ROOM_HEADER, WIDTH, HEIGHT, false);
    }

    /* Expose the candidate only after validation. A split result cannot
     * select half of a jointly composed pose; use the locally suitable pair. */
    const lw_outfit_t a = lw_v52_wardrobe_pick(0, true, choices, now);
    const lw_outfit_t b = lw_v52_wardrobe_pick(1, true, choices, now);
    return (a == b ? a : lw_wardrobe_local(context, choices)) == LW_OUTFIT_LOUNGE ?
            &court.lounge.image : NULL;
}

#include "lw_v51_yard_sash.inc"

static void refresh_backdrop(bool night)
{
    const lw_env_state_t *env = lw_v52_environment();
    const lw_env_art_t art = env != NULL ? env->art : LW_ENV_ART_CLEAR;
    const bool wet_requested = art == LW_ENV_ART_RAIN || art == LW_ENV_ART_STORM;
    if (court.waiting_wet && (court.waiting_art != art || court.waiting_night != night)) {
        lw_v52_weather_art_release(court.waiting_wet);
        court.waiting_wet = NULL;
    }
    if (!wet_requested) court.approaching = false;
    const lv_image_dsc_t *previous = lv_image_get_src(court.backdrop);
    const bool snow = env != NULL && env->sky == LW_ENV_SKY_SNOW;
    const bool home_cat = lw_cat_at_home_bed();
    if (!home_cat || !wet_requested || art != court.nap_legacy_art || night != court.nap_legacy_night)
        court.nap_legacy_plate = false;
    court.weather_pending = false;
    const bool independent=lw_v6_active();
    const lv_image_dsc_t *weather = independent ?
        (snow ? lw_v52_weather_art_bench_snow(night) : NULL) :
        court.nap_legacy_plate ? NULL : snow ?
        lw_v52_weather_art_snow(true, night, &court.weather_pending) :
        lw_v52_weather_art_yard(art, night, &court.weather_pending);
    /* Overlap the exact weather read with the base/motion load. Don't bind
     * unfinished scene objects or pin an unused file on this preflight tick. */
    if (!court.ready) {
        lw_v52_weather_art_release(weather);
        return;
    }
    if (court.weather_procedural && (court.shown_art != art || court.shown_night != night))
        court.weather_procedural = false;
    if (court.weather_pending &&
        ((court.loading && lv_tick_elaps(court.loading_started) < WEATHER_REVEAL_MS) ||
         (!court.loading && previous != NULL && court.shown_art != art && !court.approaching))) return;
    if (home_cat && wet_requested && weather) {
        const wet_plate_t kind = identify_wet_plate(weather);
        if (kind == WET_BAKED || kind == WET_BAKED_UNKNOWN) {
            /* Legacy plates have a cat painted into the shelter. Stay on
             * procedural rain until this particular indoors nap ends. */
            court.nap_legacy_plate = true;
            court.nap_legacy_art = art;
            court.nap_legacy_night = night;
            if (weather != previous && weather != court.waiting_wet) lw_v52_weather_art_release(weather);
            weather = NULL;
        }
    }
    const lv_image_dsc_t *lounge = independent?NULL:cool_dry_lounge(env, night);
    const lv_image_dsc_t *backdrop = lounge ? lounge : weather;
    lw_env_art_t shown_art = art;
    bool shown_night = night;
    if (court.nap_legacy_plate) {
        if (court.waiting_wet && court.waiting_wet != previous)
            lw_v52_weather_art_release(court.waiting_wet);
        court.waiting_wet = NULL;
        court.approaching = false;
        backdrop = &court.backgrounds[night];
        if (!backdrop->data) backdrop = &court.backgrounds[!night];
        shown_night = backdrop == &court.backgrounds[1];
    } else if (!court.loading && wet_requested && (weather || independent) && court.wet == WET_NONE) {
        if (!court.approaching) {
            for (unsigned i = 0; i < PETS; ++i) {
                actor_t *pet = &court.actor[i];
                if (pet->shown == NULL || pet->phase == PET_AWAY || (i == CAT && home_cat)) continue;
                court.approaching = true;
                court.approach_x[i] = pet->contact_x;
                court.approach_y[i] = pet->contact_y;
                pet->reacting = pet->react_after_rise = false;
                pet->travel_ms = 0;
                pet->phase = PET_STANDING;
            }
            court.shelter_started = lv_tick_get();
        }
        if (court.approaching && lv_tick_elaps(court.shelter_started) < SHELTER_DURATION) {
            court.waiting_wet = weather;
            court.waiting_art = art;
            court.waiting_night = night;
            backdrop = NULL;
            if (previous != &court.backgrounds[0] && previous != &court.backgrounds[1] &&
                previous != &court.lounge.image) {
                backdrop = previous;
                shown_art = court.shown_art;
                shown_night = court.shown_night;
            }
        } else {
            court.waiting_wet = NULL;
            court.approaching = false;
        }
    } else if (wet_requested && weather == NULL && court.approaching &&
               lv_tick_elaps(court.shelter_started) >= 2600u) {
        court.approaching = false;
    } else if (!independent && wet_requested && weather == NULL && court.wet != WET_NONE) {
        /* Keep the current wet scene alive while another wet variant loads. */
        backdrop = previous;
        shown_art = court.shown_art;
        shown_night = court.shown_night;
    }
    if (backdrop == NULL) {
        backdrop = &court.backgrounds[night];
        if (backdrop->data == NULL) backdrop = &court.backgrounds[!night];
        /* The original card's dry painting is the deliberate fallback
         * after an optional weather plate fails or exceeds the wait budget. */
        court.weather_procedural |= court.loading && court.weather_pending;
        shown_art = independent || court.weather_procedural ? art : LW_ENV_ART_CLEAR;
        shown_night = backdrop == &court.backgrounds[1];
    }
    if (backdrop->data == NULL) return;
    if (weather == backdrop) court.weather_procedural = false;
    if (previous != backdrop || court.shown_art != shown_art || court.shown_night != shown_night ||
        (independent && wet_requested && !court.approaching && court.wet==WET_NONE)) {
        const wet_plate_t old_wet = court.wet;
        court.wet = independent && wet_requested && !court.approaching ? WET_LIVE :
                    !court.nap_legacy_plate && shown_art >= LW_ENV_ART_RAIN &&
                    backdrop != &court.backgrounds[0] && backdrop != &court.backgrounds[1] ?
                    identify_wet_plate(backdrop) : WET_NONE;
        court.shown_art = shown_art;
        court.shown_night = shown_night;
        if (previous != backdrop) {
            lv_image_set_src(court.backdrop, backdrop);
            lw_v52_weather_art_release(previous);
        }
        if (old_wet != WET_NONE && court.wet == WET_NONE) {
            /* Restart the dry route from its closest ground perch rather
             * than fast-forwarding through movements during the shower. */
            for (unsigned i = 0; i < PETS; ++i) {
                actor_t *pet = &court.actor[i];
                pet->excursion_started = lv_tick_get();
                if (pet->phase == PET_AWAY) continue;
                int best = INT32_MAX;
                for (unsigned j = 0; j < pets[i].count; ++j) {
                    const perch_t *at = &pets[i].route[j];
                    if (at->y < 430) continue;
                    const int distance = abs(at->x - shelter_x[i]) + abs(at->y - shelter_y[i]);
                    if (distance < best) { best = distance; pet->perch = j; }
                }
                pet->phase = PET_STANDING;
                pet->travel_ms = pet->pause_ms = 0;
                pet->reacting = pet->settle = pet->ready_to_move = false;
                pet->last_motion = lv_tick_get();
            }
        }
    }
    const bool overcast=independent && env && (snow || art>=LW_ENV_ART_CLOUDY);
    const lv_opa_t opacity = shown_night != night ? LV_OPA_40 : !overcast ? LV_OPA_TRANSP :
        night?24:snow?48:art==LW_ENV_ART_STORM?89:wet_requested?64:art==LW_ENV_ART_OVERCAST?42:24;
    const lv_color_t tint = lv_color_hex(overcast?(snow?0xc8dbef:0x3b5278):night?0x253354:0xffca92);
    if (lv_obj_get_style_image_recolor_opa(court.backdrop, 0) != opacity) {
        lv_obj_set_style_image_recolor(court.backdrop, tint, 0);
        lv_obj_set_style_image_recolor_opa(court.backdrop, opacity, 0);
    }
    lw_v52_effects_courtyard_plate(backdrop, shown_art, tint, opacity);
    sash_sync(independent, shown_night, previous != backdrop);
    /* A validated but rejected wardrobe can stay cached while this same
     * context is active. On a scene/phase transition, unpin retired pixels. */
    if (court.lounge.pin && backdrop != &court.lounge.image &&
        (!lounge && (previous == &court.lounge.image || court.lounge.night != night ||
         art != LW_ENV_ART_CLEAR || snow))) release_lounge();
}

lw_light_scene_t lw_v6_yard_light(void)
{
    if (court.shown_night) return courtyard_lantern;
    if (court.shown_art>=LW_ENV_ART_RAIN) return courtyard_rain_light;
    return (lw_light_scene_t){.ambient_r=226,.ambient_g=222,.ambient_b=211,
        .lamp={{.x=232,.y=8,.depth=274,.radius=1050,.intensity=143,.r=255,.g=216,.b=177}},
        .lamp_count=1};
}

static void set_light(bool night)
{
    court.night = night;
    refresh_backdrop(night);
    for (unsigned i = 0; i <= DRAGON; ++i) {
        actor_t *actor = &court.actor[i];
        if (actor->shown != NULL && !lv_obj_has_flag(actor->object, LV_OBJ_FLAG_HIDDEN))
            pose_pet_lift(actor, actor->shown, actor->frame, actor->contact_x,
                          actor->contact_y + actor->shadow_last_lift, actor->shadow_last_lift);
    }
    breathe();
    animate_faces();
}

static lv_obj_t *actor_image(void)
{
    lv_obj_t *image = lv_image_create(court.scene);
    lv_obj_remove_flag(image, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_image_set_antialias(image, false);
    return image;
}

static clip_t pet_clip(const request_t *request, actor_id_t id, const char *suffix)
{
    char name[13];
    snprintf(name, sizeof(name), "%s%s", pets[id].name, suffix);
    return find_clip(request, name);
}

static void prepare_slime_frames(actor_t *actor)
{
    const clip_t *clip = &actor->walk;
    if (clip->pixels == NULL) return;
    const size_t pixels = (size_t)clip->width * clip->height;
    actor->frame_pixels = lw_pixel_alloc(pixels * 3u);
    if (actor->frame_pixels != NULL) actor->frame_capacity = pixels * 3u;
    for (unsigned frame = 0; frame < clip->frames; ++frame) {
        const uint8_t *alpha = clip->pixels + pixels * (3u * frame + 2u);
        unsigned left = clip->width, top = clip->height, right = 0, bottom = 0;
        for (unsigned y = 0; y < clip->height; ++y) {
            for (unsigned x = 0; x < clip->width; ++x) {
                if (alpha[(size_t)y * clip->width + x] == 0) continue;
                if (x < left) left = x;
                if (y < top) top = y;
                if (x + 1 > right) right = x + 1;
                if (y + 1 > bottom) bottom = y + 1;
            }
        }
        court.slime_bounds[frame] = right > left && bottom > top ?
            (frame_bounds_t){left, top, right - left, bottom - top} :
            (frame_bounds_t){0, 0, 1, 1};
    }
}

static void install_backdrop(const request_t *request, bool night)
{
    if (court.backgrounds[night].data == NULL && request->backdrop[night] != NULL) {
        court.backgrounds[night] =
            lw_pixel_rgb565_image(request->backdrop[night] + ROOM_HEADER, WIDTH, HEIGHT, false);
    }
}

/* The lantern keeps the fallback plate tinted while this exact alternate
 * loads; no read (even stat) is done on the LVGL thread. */
static void poll_alternate_backdrop(void)
{
    const unsigned night = court.night;
    const char *file = lw_v6_active()?empty_bench[night]:backgrounds[night];
    if (court.backgrounds[night].data || court.alternate_invalid) return;
    lw_file_cache_t *cache = lw_v52_weather_art_courtyard_cache();
    if (!cache) return;
    const uint8_t *pin = lw_file_cache_borrow_ready(cache, file, 0, ROOM_SIZE);
    if (pin != NULL) {
        if (valid_backdrop(pin)) {
            court.alternate_pin = pin;
            court.backgrounds[night] = lw_pixel_rgb565_image(pin + ROOM_HEADER, WIDTH, HEIGHT, false);
        } else {
            lw_file_cache_unborrow(cache, pin);
            court.alternate_invalid = true;
        }
    } else if (court.alternate_attempts < 2 &&
               (court.alternate_attempts == 0 || lv_tick_elaps(court.alternate_requested) >= 2200u) &&
               lw_file_cache_prefetch(cache, file, 0, ROOM_SIZE)) {
        ++court.alternate_attempts;
        court.alternate_requested = lv_tick_get();
    }
}

static void install_wet_assets(const uint8_t *pack, size_t bytes)
{
    static const char *const heads[2][2] = {
        {"boy.rainD", "boy.rainN"}, {"girl.rainD", "girl.rainN"},
    };
    court.wet_assets = true;
    for (unsigned i = 0; i < 2; ++i) {
        court.rain_breathing[i] = find_pack_clip(pack, bytes,
                                                i ? "couple.rainN" : "couple.rainD");
        for (unsigned j = 0; j < 2; ++j) {
            court.rain_faces[i][j] = find_pack_clip(pack, bytes, heads[i][j]);
        }
        if (!court.face[i].object && (court.rain_faces[i][0].pixels || court.rain_faces[i][1].pixels))
            court.face[i].object = actor_image();
    }
    if (!court.actor[COUPLE].object && (court.rain_breathing[0].pixels || court.rain_breathing[1].pixels))
        court.actor[COUPLE].object = actor_image();
}

/* This optional pack exceeds a single weather frame. Load it only when
 * its exact compatible art is visible, in an independent store so it cannot
 * displace leaves, puddles or the next full backdrop. The dry path does no
 * rain-pack I/O and holds no rain pixels. */
static void poll_rain_assets(void)
{
    enum { RAIN_PACK_BYTES = 1359184 };
    static const char file[] = "weather/rain.lwfa";
    if (court.wet_assets || court.wet != WET_LIVE_ALIGNED) return;
    if (!court.rain_cache) {
        court.rain_cache = lw_v52_weather_art_courtyard_cache();
        if (!court.rain_cache) { court.wet_assets = true; return; }
    }
    court.rain_pin = lw_file_cache_borrow_ready(court.rain_cache, file, 0, RAIN_PACK_BYTES);
    if (court.rain_pin != NULL) {
        install_wet_assets(court.rain_pin, RAIN_PACK_BYTES);
    } else if (court.rain_attempts < 2 &&
               (court.rain_attempts == 0 || lv_tick_elaps(court.rain_requested) >= 2200u) &&
               lw_file_cache_prefetch(court.rain_cache, file, 0, RAIN_PACK_BYTES)) {
        ++court.rain_attempts;
        court.rain_requested = lv_tick_get();
    }
}

static void install_assets(const request_t *request)
{
    lw_v52_effects_mount(court.scene, true);
    court.breathing[0] = find_clip(request, "couple.day");
    court.breathing[1] = find_clip(request, "couple.night");
    if (court.breathing[0].pixels != NULL || court.breathing[1].pixels != NULL) {
        court.actor[COUPLE].object = actor_image();
    }
    court.breath_started = lv_tick_get();
    static const char *const face_names[2][2] = {
        {"boy.day", "boy.night"}, {"girl.day", "girl.night"}
    };
    for (unsigned i = 0; i < 2; ++i) {
        for (unsigned j = 0; j < 2; ++j) court.faces[i][j] = find_clip(request, face_names[i][j]);
        if (court.faces[i][0].pixels != NULL || court.faces[i][1].pixels != NULL) {
            court.face[i].object = actor_image();
        }
    }
    actor_t *dragon = &court.actor[DRAGON];
    dragon->idle = find_clip(request, "dragon.flap");
    if (dragon->idle.pixels == NULL) dragon->idle = find_clip(request, "dragon.glide");
    if (dragon->idle.pixels == NULL) dragon->idle = find_clip(request, "dragon");
    if (dragon->idle.pixels != NULL) {
        dragon->object = actor_image();
        lv_obj_add_flag(dragon->object, LV_OBJ_FLAG_HIDDEN);
    }
    for (unsigned i = 0; i < PETS; ++i) {
        const actor_id_t id = pet_layers[i];
        actor_t *actor = &court.actor[id];
        actor->idle = pet_clip(request, id, "");
        if (actor->idle.pixels == NULL) continue;
        actor->walk = pet_clip(request, id, ".walk");
        actor->walk_left = pet_clip(request, id, ".left");
        actor->idle_left = pet_clip(request, id, ".idleL");
        actor->tap = pet_clip(request, id, ".tap");
        actor->stand = pet_clip(request, id, ".stand");
        actor->stand_left = pet_clip(request, id, ".standL");
        actor->rest = pet_clip(request, id, ".rest");
        actor->rest_left = pet_clip(request, id, ".restL");
        actor->rise = pet_clip(request, id, ".rise");
        actor->rise_left = pet_clip(request, id, ".riseL");
        actor->jump = pet_clip(request, id, ".jump");
        actor->jump_left = pet_clip(request, id, ".jumpL");
        if (id != SLIME) {
            const clip_t *directions[] = {
                &actor->stand, &actor->stand_left, &actor->rest, &actor->rest_left,
                &actor->rise, &actor->rise_left, &actor->jump, &actor->jump_left,
                &actor->idle, &actor->idle_left, &actor->walk, &actor->walk_left, &actor->tap,
            };
            size_t largest = 0;
            for (unsigned j = 0; j < sizeof(directions) / sizeof(directions[0]); ++j) {
                const size_t bytes = (size_t)directions[j]->width * directions[j]->height * 3u;
                if (bytes > largest) largest = bytes;
            }
            if (largest > 0) actor->frame_pixels = lw_pixel_alloc(largest);
            if (actor->frame_pixels != NULL) actor->frame_capacity = largest;
        } else {
            prepare_slime_frames(actor);
        }
        lw_pet_shadow_mount(&actor->shadow, court.scene);
        if (actor->shadow.object) lv_obj_move_to_index(actor->shadow.object, 1);
        actor->object = actor_image();
        actor->last_motion = lv_tick_get();
        actor->habit_rng = lw_pet_seed(actor->last_motion, 0x73a848bu * ((unsigned)id + 1u));
        actor->excursion_started = actor->last_motion;
        actor->excursion_wait = lw_pet_range(&actor->habit_rng, 38000u, 89000u) + (unsigned)id * 9000u;
        if (id == CAT && lw_cat_at_home_bed()) {
            lv_obj_add_flag(actor->object, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        const perch_t *where = pets[id].route;
        const lw_pet_yard_life_t *saved = &lw_v52_cat_life.yard[id];
        if (saved->valid && saved->perch < pets[id].count && saved->phase <= PET_ENTERING) {
            actor->phase = (pet_phase_t)saved->phase;
            actor->perch = saved->perch;
            actor->left = saved->left;
            actor->settle = saved->settle;
            actor->ready_to_move = saved->ready_to_move;
            actor->reacting = saved->reacting;
            actor->react_after_rise = saved->react_after_rise;
            actor->completed_first_tour = saved->completed_first_tour;
            actor->travel_ms = saved->travel_ms;
            actor->habit_rng = saved->rng;
            actor->last_motion -= saved->phase_age;
            actor->excursion_started -= saved->excursion_age;
            actor->excursion_wait = saved->excursion_wait;
            actor->pause_ms = saved->pause_ms;
            if (actor->phase == PET_AWAY) {
                lv_obj_add_flag(actor->object, LV_OBJ_FLAG_HIDDEN);
                continue;
            }
            const clip_t *initial = actor->phase == PET_LYING && actor->rest.pixels ?
                &actor->rest : actor->stand.pixels ? &actor->stand : &actor->idle;
            pose(actor, initial, 0, saved->x, saved->y);
        } else if (id == DOG && actor->rest.pixels != NULL && actor->rise.pixels != NULL) {
            actor->phase = PET_LYING;
            pose(actor, &actor->rest, 0, where->x, where->y);
        } else {
            const clip_t *initial = actor->stand.pixels != NULL ? &actor->stand : &actor->idle;
            pose(actor, initial, 0, where->x, where->y);
        }
    }
    lv_obj_move_to_index(court.heart, -1);
    lv_obj_move_to_index(court.return_label, -1);
    set_light(court.night);
    court.dragon_wait = lv_tick_get();
    court.ready = true;
}

static void motion_period(bool fast)
{
    if (court.timer == NULL || fast == court.fast_timer) return;
    court.fast_timer = fast;
    lv_timer_set_period(court.timer, fast ? MOTION_TICK_MS : AMBIENT_TICK_MS);
    if (fast) lv_timer_ready(court.timer);
}

static void start_flight(void)
{
    if (court.flying || court.actor[DRAGON].object == NULL) return;
    court.flying = true;
    court.dragon_started = lv_tick_get();
    lv_obj_remove_flag(court.actor[DRAGON].object, LV_OBJ_FLAG_HIDDEN);
    motion_period(true);
}

static void animate_flight(void)
{
    static const struct { unsigned at; int x, y; } path[] = {
        {0, 1175, 160}, {1150, 1020, 162}, {2250, 925, 160},
        {3350, 866, 158}, {4350, 830, 152}, {5700, 805, -170},
    };
    actor_t *dragon = &court.actor[DRAGON];
    if (dragon->object == NULL) return;
    if (!court.flying) {
        if (lv_tick_elaps(court.dragon_wait) >= (court.night ? 87000u : 65000u)) start_flight();
        return;
    }
    uint32_t elapsed = lv_tick_elaps(court.dragon_started);
    if (elapsed >= path[sizeof(path) / sizeof(path[0]) - 1].at) {
        lv_obj_add_flag(dragon->object, LV_OBJ_FLAG_HIDDEN);
        court.flying = false;
        court.dragon_wait = lv_tick_get();
        return;
    }
    unsigned leg = 0;
    while (elapsed >= path[leg + 1].at) ++leg;
    const int duration = (int)(path[leg + 1].at - path[leg].at);
    const int passed = (int)(elapsed - path[leg].at);
    const int x = path[leg].x + (path[leg + 1].x - path[leg].x) * passed / duration;
    const unsigned phase = elapsed % 740u;
    const int bob = (int)(phase < 370u ? phase : 740u - phase) / 66;
    const int y = path[leg].y + (path[leg + 1].y - path[leg].y) * passed / duration - bob;
    const unsigned frame = dragon->idle.frames > 3 ?
                           (elapsed / dragon->idle.frame_ms) % dragon->idle.frames :
                           (elapsed > 3300u ? (elapsed - 3300u) / dragon->idle.frame_ms : 0u);
    pose(dragon, &dragon->idle, frame < dragon->idle.frames ? frame : dragon->idle.frames - 1, x, y);
}

static const clip_t *pet_idle(const actor_t *actor)
{
    if (actor->left && actor->stand_left.pixels != NULL) return &actor->stand_left;
    if (actor->stand.pixels != NULL) return &actor->stand;
    return actor->left && actor->idle_left.pixels != NULL ? &actor->idle_left : &actor->idle;
}

static const clip_t *pet_rest(const actor_t *actor)
{
    if (actor->left && actor->rest_left.pixels != NULL) return &actor->rest_left;
    return actor->rest.pixels != NULL ? &actor->rest : pet_idle(actor);
}

static const clip_t *pet_rise(const actor_t *actor)
{
    return actor->left && actor->rise_left.pixels != NULL ? &actor->rise_left : &actor->rise;
}

static const clip_t *pet_jump(const actor_t *actor)
{
    return actor->left && actor->jump_left.pixels != NULL ? &actor->jump_left : &actor->jump;
}

static unsigned loop_frame(const clip_t *clip, uint32_t elapsed)
{
    return (elapsed / clip->frame_ms) % clip->frames;
}

static void animate_shelter(actor_id_t id)
{
    actor_t *pet = &court.actor[id];
    if (pet->phase == PET_AWAY || court.wet == WET_BAKED || court.wet == WET_BAKED_UNKNOWN) {
        /* The baked painting already contains these three silhouettes; an
         * absent pet also stays absent on rain plates with live silhouettes. */
        lv_obj_add_flag(pet->object, LV_OBJ_FLAG_HIDDEN);
        lw_pet_shadow_hide(&pet->shadow);
        return;
    }
    lv_obj_remove_flag(pet->object, LV_OBJ_FLAG_HIDDEN);
    const uint32_t elapsed = lv_tick_elaps(court.shelter_started);
    const int from_x = court.approach_x[id], from_y = court.approach_y[id];
    const int to_x = shelter_x[id], to_y = shelter_y[id];
    if (court.approaching) {
        const unsigned offset = (unsigned)id * 65u;
        unsigned t = elapsed <= offset ? 0u : elapsed - offset;
        t = t > SHELTER_DURATION - offset ? SHELTER_DURATION - offset : t;
        const int phase = (int)(t * 256u / (SHELTER_DURATION - offset));
        const int ease = phase * phase * (768 - 2 * phase) / 65536;
        const int lane[PETS] = {58, 28, 46};
        const int x = from_x + (to_x - from_x) * ease / 256;
        const int y = from_y + (to_y - from_y) * ease / 256 + lane[id] * phase * (256 - phase) / 16384;
        pet->left = to_x < from_x;
        const clip_t *stride = pet->left && pet->walk_left.pixels ? &pet->walk_left : &pet->walk;
        if (!stride->pixels) stride = pet_idle(pet);
        pose_pet_lift(pet, stride, loop_frame(stride, (uint32_t)t), x, y,
                      id == SLIME ? (int)(t % 220u) / 25 : 0);
        return;
    }
    pet->left = id == DOG;
    const clip_t *rest = pet_rest(pet);
    pose(pet, rest, loop_frame(rest, elapsed + id * 230u), to_x, to_y);
}

static void clear_shelter_patch(void)
{
    if (court.shelter_patch.object) {
        lv_image_set_src(court.shelter_patch.object, NULL);
        lv_obj_add_flag(court.shelter_patch.object, LV_OBJ_FLAG_HIDDEN);
        lv_image_cache_drop(&court.shelter_patch.picture);
    }
    if (court.shelter.pin)
        lw_file_cache_unborrow(lw_v52_weather_art_cache(), court.shelter.pin);
    memset(&court.shelter, 0, sizeof(court.shelter));
}

static void animate_shelter_patch(void)
{
    enum { HEADER = LWFA_HEADER_BYTES + LWFA_RECORD_BYTES };
    const bool applicable = court.wet == WET_BAKED && court.night == court.shown_night;
    if (court.shelter.active && (!applicable || court.shelter.night != court.shown_night))
        clear_shelter_patch();
    if (!applicable || court.shelter.failed) return;
    court.shelter.active = true;
    court.shelter.night = court.shown_night;
    const char *file = court.shown_night ? "weather/shelter-night.lwfa" : "weather/shelter-day.lwfa";
    lw_file_cache_t *cache = lw_v52_weather_art_cache();
    if (!cache) return;
    if (!court.shelter.valid) {
        if (court.shelter.requests >= 2 && lv_tick_elaps(court.shelter.last_request) > 3200u) return;
        const uint8_t *header = lw_file_cache_borrow_ready(cache, file, 0, HEADER);
        if (!header) {
            if (court.shelter.requests < 2 &&
                (court.shelter.requests == 0 || lv_tick_elaps(court.shelter.last_request) >= 3000u) &&
                lw_file_cache_prefetch(cache, file, 0, HEADER)) {
                ++court.shelter.requests;
                court.shelter.last_request = lv_tick_get();
            }
            return;
        }
        const uint8_t *record = header + LWFA_HEADER_BYTES;
        const lwfa_record_t patch = lwfa_record_read(record);
        const unsigned n = patch.frames, w = patch.width, h = patch.height, ms = patch.duration;
        const char *key = court.shown_night ? "shelter.N" : "shelter.D";
        lwfa_header_t info;
        const bool valid = n >= 3 && n <= 16 && w == 390 && h == 104 && ms >= 100 && ms <= 600 &&
            patch.anchor_x == 0 && patch.anchor_y == 0 && patch.offset == HEADER &&
            lwfa_header(header, HEADER, HEADER + (size_t)n * w * h * 3u, 1, &info) == LWFA_OK &&
            lwfa_record_find(record, LWFA_RECORD_BYTES, info.records, key) != NULL;
        lw_file_cache_unborrow(cache, header);
        if (!valid) {
            court.shelter.requests = 2;
            court.shelter.last_request = lv_tick_get() - 4000u;
            return;
        }
        court.shelter.w = w; court.shelter.h = h;
        court.shelter.frames = n; court.shelter.frame_ms = ms;
        court.shelter.valid = true;
        court.shelter.queued = UINT32_MAX;
        court.shelter.last_frame = lv_tick_get();
    }
    const size_t bytes = (size_t)court.shelter.w * court.shelter.h * 3u;
    const unsigned next = court.shelter.pin ? (court.shelter.shown + 1u) % court.shelter.frames : 0;
    if (!court.shelter.pin || lv_tick_elaps(court.shelter.last_frame) >= court.shelter.frame_ms) {
        const uint8_t *pixels = lw_file_cache_borrow_ready(cache, file, HEADER + bytes * next, bytes);
        if (pixels) {
            if (!court.shelter_patch.object) {
                court.shelter_patch.object = actor_image();
                lv_obj_move_to_index(court.shelter_patch.object, 1);
                lv_obj_set_pos(court.shelter_patch.object, 350, 325);
            }
            const uint8_t *old = court.shelter.pin;
            if (old) lv_image_cache_drop(&court.shelter_patch.picture);
            court.shelter_patch.picture = lw_pixel_rgb565_image(pixels, court.shelter.w, court.shelter.h, true);
            lv_image_set_src(court.shelter_patch.object, &court.shelter_patch.picture);
            lv_obj_remove_flag(court.shelter_patch.object, LV_OBJ_FLAG_HIDDEN);
            court.shelter.pin = pixels;
            court.shelter.shown = next;
            court.shelter.last_frame = lv_tick_get();
            ++court.shelter.advances;
            if (old) lw_file_cache_unborrow(cache, old);
        }
    }
    if (lv_tick_elaps(court.shelter.last_frame) >= 2700u) {
        /* Malformed/truncated optional art must leave the still painting
         * behind instead of causing endless SD reads or a frozen overlay. */
        clear_shelter_patch();
        court.shelter.active = true;
        court.shelter.night = court.shown_night;
        court.shelter.failed = true;
        return;
    }
    const unsigned ahead = court.shelter.pin ? (court.shelter.shown + 1u) % court.shelter.frames : 0;
    if ((court.shelter.queued != ahead || lv_tick_elaps(court.shelter.last_prefetch) >= 160u) &&
        lw_file_cache_prefetch(cache, file, HEADER + bytes * ahead, bytes)) {
        court.shelter.queued = ahead;
        court.shelter.last_prefetch = lv_tick_get();
    }
}

/* Ground perches with clear routes to the foreground edge. Walking to
 * the nearest edge from an arbitrary perch would cut through the furniture. */
static const unsigned pet_exit_perch[PETS] = {[DOG] = 2, [CAT] = 0, [SLIME] = 0};
static const int pet_exit_x[PETS] = {[DOG] = 366, [CAT] = 850, [SLIME] = 692};
enum { PET_EXIT_Y = HEIGHT + 105 };

static void pet_edge(actor_id_t id, actor_t *actor, uint32_t now)
{
    const perch_t *ground = &pets[id].route[pet_exit_perch[id]];
    uint32_t age = now - actor->last_motion;
    if (actor->phase == PET_AWAY) {
        if (age < actor->pause_ms) return;
        actor->phase = PET_ENTERING;
        actor->left = ground->x < pet_exit_x[id];
        actor->last_motion = now;
        age = 0;
        lv_obj_remove_flag(actor->object, LV_OBJ_FLAG_HIDDEN);
    }
    const unsigned crossing = id == DOG ? 2600u : id == CAT ? 3000u : 3400u;
    const bool returning = actor->phase == PET_ENTERING;
    if (age >= crossing) {
        actor->last_motion = now;
        if (!returning) {
            actor->phase = PET_AWAY;
            actor->pause_ms = lw_pet_range(&actor->habit_rng, 15000u, 42000u);
            lv_obj_add_flag(actor->object, LV_OBJ_FLAG_HIDDEN);
            lw_pet_shadow_hide(&actor->shadow);
        } else {
            actor->phase = PET_STANDING;
            actor->pause_ms = 0;
            actor->excursion_started = now;
            actor->excursion_wait = lw_pet_range(&actor->habit_rng, 56000u, 124000u);
            pose(actor, pet_idle(actor), 0, ground->x, ground->y);
        }
        return;
    }
    const int portion = returning ? (int)(crossing - age) : (int)age;
    const int x = ground->x + (pet_exit_x[id] - ground->x) * portion / (int)crossing;
    const int y = ground->y + (PET_EXIT_Y - ground->y) * portion / (int)crossing;
    const int hop = (int)(age % 360u);
    const int lift = id == SLIME ? 42 * hop * (360 - hop) / (360 * 360) : 0;
    const clip_t *stride = actor->left && actor->walk_left.pixels ? &actor->walk_left : &actor->walk;
    if (!stride->pixels) stride = pet_idle(actor);
    pose_pet_lift(actor, stride, loop_frame(stride, age), x, y, lift);
}

static void animate_pet(actor_id_t id)
{
    actor_t *actor = &court.actor[id];
    if (actor->object == NULL) return;
    if (id == CAT && lw_cat_at_home_bed()) {
        lv_obj_add_flag(actor->object, LV_OBJ_FLAG_HIDDEN);
        lw_pet_shadow_hide(&actor->shadow);
        actor->last_motion = actor->excursion_started = lv_tick_get();
        return;
    }
    if (court.approaching || umbrella_scene()) {
        animate_shelter(id);
        return;
    }
    const uint32_t now = lv_tick_get();
    if (actor->phase == PET_AWAY || actor->phase == PET_ENTERING || actor->phase == PET_EXITING) {
        pet_edge(id, actor, now);
        return;
    }
    lv_obj_remove_flag(actor->object, LV_OBJ_FLAG_HIDDEN);
    const perch_t *route = pets[id].route;
    unsigned next = (actor->perch + 1u) % pets[id].count;
    const perch_t *from = &route[actor->perch];
    const perch_t *to = &route[next];
    uint32_t elapsed = now - actor->last_motion;
    if (actor->reacting) {
        const clip_t *clip = pet_jump(actor);
        if (clip->pixels == NULL && id == SLIME) clip = &actor->walk;
        if (clip->pixels == NULL && !actor->left) clip = &actor->tap;
        const bool authored = clip->pixels != NULL;
        const unsigned duration = authored ? clip->frames * clip->frame_ms : 460u;
        if (elapsed < duration) {
            const int phase = (int)elapsed * 256 / (int)duration;
            const int lift = authored ? 0 : (id == SLIME ? 23 : 7) * phase * (256 - phase) / 16384;
            pose_pet_lift(actor, authored ? clip : pet_idle(actor), authored ? elapsed / clip->frame_ms : 0,
                          from->x, from->y, lift);
            return;
        }
        actor->reacting = false;
        actor->last_motion = now;
        elapsed = 0;
    }
    if (actor->phase == PET_LYING) {
        const clip_t *rest = pet_rest(actor);
        if (elapsed < from->rest_ms + actor->pause_ms +
            (court.night ? (actor->completed_first_tour ? 800u : 340u) : 0u)) {
            pose(actor, rest, loop_frame(rest, elapsed), from->x, from->y);
            return;
        }
        actor->phase = PET_RISING;
        actor->last_motion = now;
        elapsed = 0;
    }
    if (actor->phase == PET_RISING || actor->phase == PET_LOWERING) {
        const clip_t *rise = pet_rise(actor);
        const unsigned duration = rise->frames * rise->frame_ms;
        if (rise->pixels != NULL && elapsed < duration) {
            const unsigned step = elapsed / rise->frame_ms;
            const unsigned frame = actor->phase == PET_LOWERING ? rise->frames - 1u - step : step;
            pose(actor, rise, frame, from->x, from->y);
            return;
        }
        if (actor->phase == PET_LOWERING) {
            actor->phase = PET_LYING;
            actor->last_motion = now;
            pose(actor, pet_rest(actor), 0, from->x, from->y);
            return;
        }
        actor->phase = PET_STANDING;
        actor->ready_to_move = true;
        actor->last_motion = now;
        if (actor->react_after_rise) {
            actor->react_after_rise = false;
            actor->reacting = true;
            actor->ready_to_move = false;
        }
        pose(actor, pet_idle(actor), 0, from->x, from->y);
        return;
    }
    const int dx = to->x - from->x;
    const int dy = to->y - from->y;
    const bool climbing = abs(dy) > 45;
    if (actor->travel_ms == 0) {
        if (actor->perch == pet_exit_perch[id] &&
            now - actor->excursion_started >= actor->excursion_wait) {
            actor->phase = PET_EXITING;
            actor->left = pet_exit_x[id] < from->x;
            actor->last_motion = now;
            actor->settle = actor->ready_to_move = false;
            pet_edge(id, actor, now);
            return;
        }
        const unsigned wait = actor->ready_to_move ? 200u : actor->settle ? 350u :
                              from->rest_ms + actor->pause_ms +
                              (court.night ? (actor->completed_first_tour ? 500u : 340u) : 0u);
        if (elapsed < wait) {
            const clip_t *idle = pet_idle(actor);
            pose(actor, idle, loop_frame(idle, elapsed), from->x, from->y);
            return;
        }
        if (actor->settle) {
            actor->settle = false;
            actor->phase = PET_LOWERING;
            actor->last_motion = now;
            return;
        }
        actor->travel_ms = climbing ? (dy < -160 ? 1000u : 800u) :
                           280u + (unsigned)abs(dx) * (id == DOG ? 9u : 7u);
        actor->last_motion = now;
        actor->ready_to_move = false;
        if (dx != 0) actor->left = dx < 0;
        elapsed = 0;
    }
    if (elapsed >= actor->travel_ms) {
        actor->perch = next;
        /* Dog naps longer, cat lingers on favored high spots, and slime
         * rests in bursts. The authored route and contact points stay fixed. */
        const bool favored = (id == DOG && (next == 2u || next == 7u)) ||
                             (id == CAT && (next == 2u || next == 7u)) ||
                             (id == SLIME && next == 0u);
        if (next == 0) actor->completed_first_tour = true;
        actor->pause_ms = !actor->completed_first_tour ? 0u : favored ?
            lw_pet_range(&actor->habit_rng, 700u, id == DOG ? 3000u : 2100u) :
            lw_pet_range(&actor->habit_rng, 60u, 650u);
        actor->travel_ms = 0;
        actor->last_motion = now;
        actor->settle = pet_rise(actor)->pixels != NULL && pet_rest(actor) != pet_idle(actor) &&
                        ((id == DOG && (next == 2u || next == 7u)) || (id == CAT && next == 7u));
        pose(actor, pet_idle(actor), 0, to->x, to->y);
        return;
    }
    const int phase = (int)elapsed * 256 / (int)actor->travel_ms;
    int stride = phase;
    int lift = 0;
    if (climbing) {
        lift = (abs(dy) / 3 + 20) * phase * (256 - phase) / 16384;
    } else if (id == SLIME) {
        const int cycles = abs(dx) >= 100 ? 3 : 2;
        stride = (phase * cycles) % 256;
        lift = 15 * stride * (256 - stride) / 16384;
    }
    const clip_t *walk = climbing && id != SLIME ? pet_jump(actor) :
                         actor->left && id != SLIME ? &actor->walk_left : &actor->walk;
    if (walk->pixels == NULL) walk = actor->left && id != SLIME ? &actor->walk_left : &actor->walk;
    unsigned frame = 0;
    if (walk->pixels == NULL) {
        walk = pet_idle(actor);
    } else if (id == SLIME || climbing) {
        frame = (unsigned)stride * walk->frames / 256u;
    } else {
        frame = (elapsed / walk->frame_ms) % walk->frames;
    }
    pose_pet_lift(actor, walk, frame, from->x + dx * phase / 256, from->y + dy * phase / 256, lift);
}

static void draw_heart(lv_event_t *event)
{
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(lv_event_get_target_obj(event), &area);
    lv_draw_rect_dsc_t lobe;
    lv_draw_rect_dsc_init(&lobe);
    lobe.radius = LV_RADIUS_CIRCLE;
    lobe.bg_color = lv_color_hex(0xcc777b);
    lobe.bg_opa = LV_OPA_90;
    const lv_area_t left = {area.x1 + 1, area.y1 + 1, area.x1 + 10, area.y1 + 10};
    const lv_area_t right = {area.x1 + 8, area.y1 + 1, area.x1 + 17, area.y1 + 10};
    lv_draw_rect(layer, &lobe, &left);
    lv_draw_rect(layer, &lobe, &right);
    lv_draw_triangle_dsc_t point;
    lv_draw_triangle_dsc_init(&point);
    point.color = lobe.bg_color;
    point.opa = lobe.bg_opa;
    point.p[0] = (lv_point_precise_t){area.x1 + 2, area.y1 + 8};
    point.p[1] = (lv_point_precise_t){area.x1 + 16, area.y1 + 8};
    point.p[2] = (lv_point_precise_t){area.x1 + 9, area.y1 + 16};
    lv_draw_triangle(layer, &point);
}

static void show_heart(void)
{
    court.heart_started = lv_tick_get();
    court.heart_visible = true;
    court.heart_y = 132;
    lv_obj_set_y(court.heart, court.heart_y);
    lv_obj_remove_flag(court.heart, LV_OBJ_FLAG_HIDDEN);
    motion_period(true);
}

static void loading_failure(void)
{
    lv_label_set_text(court.message, "资源无法读取");
    for (unsigned i = 0; i < 3; ++i) lv_obj_add_flag(court.loading_dots[i], LV_OBJ_FLAG_HIDDEN);
}

static void tick(lv_timer_t *timer)
{
    (void)timer;
    if (!court.ready && !court.failed && lv_tick_elaps(court.loading_started) >= LOADER_FAILURE_MS) {
        if (court.request != NULL) loader_set(&court.request->canceled, 1);
        loading_failure();
        court.failed = true;
    }
    if (!court.ready && !court.failed) {
        start_request();
        if (!court.weather_started) {
            lw_v52_weather_art_start(court.root);
            court.weather_started = true;
        }
        request_t *request = court.request;
        if (request == NULL) {
            if (court.failed) loading_failure();
        } else {
            const unsigned stage = loader_get(&request->stage);
            if (stage == LOAD_FAILED) {
                loading_failure();
                court.failed = true;
            } else {
                if (stage >= LOAD_FIRST_BACKDROP) {
                    install_backdrop(request, request->first_night);
                    court.backdrop_ready = true;
                    poll_alternate_backdrop();
                }
                if (stage >= LOAD_COMPLETE) {
                    install_assets(request);
                    /* Assets and effects create new siblings. Keep the
                     * cover above them and the cancel route above the cover. */
                    lv_obj_move_to_index(court.loading, -1);
                    lv_obj_move_to_index(court.return_label, -1);
                } else {
                    refresh_backdrop(court.night);
                }
            }
        }
    }
    if (court.loading && !court.failed) {
        const unsigned phase = (lv_tick_elaps(court.loading_started) / 180u) % 3u;
        if (phase != court.loading_phase) {
            court.loading_phase = phase;
            for (unsigned i = 0; i < 3; ++i)
                lv_obj_set_style_bg_opa(court.loading_dots[i], i == phase ? LV_OPA_COVER : LV_OPA_40, 0);
        }
    }
    if (!court.ready) {
        if (court.failed) motion_period(false);
        return;
    }
    {
        poll_alternate_backdrop();
        refresh_backdrop(court.night);
        if (court.loading && !lv_image_get_src(court.backdrop)) return;
        const bool reveal = court.loading != NULL;
        if (!lw_v52_effects_mounted()) lw_v52_effects_mount(court.scene, true);
        /* The shelter approach may anticipate the requested rain, but
         * moving weather overlays and sound only follow the committed plate. */
        const lw_env_state_t presented = lw_v52_effects_present_weather(lw_v52_environment(), court.shown_art,
                                                                        court.shown_night);
        lw_v52_effects_snow_plate(lw_v52_weather_art_is_snow(lv_image_get_src(court.backdrop)));
        lw_v52_effects_courtyard_wet_layout(court.wet != WET_NONE,
                                              court.wet == WET_BAKED || court.wet == WET_LIVE_ALIGNED);
        lw_v52_effects_update(&presented, true, true);
        if (reveal) {
            lv_obj_delete(court.loading);
            court.loading = court.loading_picture = court.message = NULL;
            lw_sfx_play("door-open");
        }
        lw_v52_scene_audio_tick(&presented, presented.night, lv_tick_get());
    }
    if (!lw_v6_active()) poll_rain_assets();
    animate_flight();
    breathe();
    animate_faces();
    animate_shelter_patch();
    bool animating = court.approaching;
    for (unsigned i = 0; i < PETS; ++i) {
        animate_pet((actor_id_t)i);
        animating |= court.actor[i].reacting || court.actor[i].travel_ms != 0 ||
                     court.actor[i].phase == PET_RISING || court.actor[i].phase == PET_LOWERING ||
                     court.actor[i].phase == PET_ENTERING || court.actor[i].phase == PET_EXITING;
    }
    if (court.heart_visible) {
        const uint32_t elapsed = lv_tick_elaps(court.heart_started);
        if (elapsed >= 700u) {
            lv_obj_add_flag(court.heart, LV_OBJ_FLAG_HIDDEN);
            court.heart_visible = false;
        } else {
            const int y = 132 - (int)(elapsed / 45u);
            if (court.heart_y != y) {
                court.heart_y = y;
                lv_obj_set_y(court.heart, y);
            }
        }
    }
    motion_period(court.flying || court.heart_visible || animating);
}

static bool in_box(lv_point_t at, int x, int y, int w, int h)
{
    return at.x >= x && at.x < x + w && at.y >= y && at.y < y + h;
}

static bool in_actor(lv_point_t at, actor_id_t id)
{
    const actor_t *actor = &court.actor[id];
    if (actor->object == NULL || actor->shown == NULL ||
        lv_obj_has_flag(actor->object, LV_OBJ_FLAG_HIDDEN)) return false;
    return in_box(at, actor->x - 8, actor->y - 8, (int)actor->picture.header.w + 16,
                  (int)actor->picture.header.h + 16);
}

static void react(actor_t *actor)
{
    if (!actor->reacting && actor->travel_ms == 0) {
        if (actor->phase == PET_LYING) {
            actor->phase = PET_RISING;
            actor->react_after_rise = true;
        } else if (actor->phase == PET_STANDING) {
            actor->reacting = true;
            actor->settle = false;
        } else {
            return;
        }
        actor->last_motion = lv_tick_get();
        motion_period(true);
    }
}

static void back_to_room(lv_event_t *event)
{
    (void)event;
    lw_sfx_play("door-close");
    if (court.return_room != NULL) court.return_room();
}

static void tap(lv_point_t at)
{
    if (in_box(at, 744, 21, 82, 121)) {
        lw_sfx_play("click");
        set_light(!court.night);
        return;
    }
    if (court.ready) {
        for (unsigned i = PETS; i > 0; --i) {
            const actor_id_t id = pet_layers[i - 1];
            if (in_actor(at, id)) {
                /* Each creature answers in its own voice; the clip is one shot,
                 * so a second tap restarts it instead of stacking. */
                lw_sfx_play(id == DOG ? "dog-bark" : (id == CAT ? "cat-meow" : "slime-hop"));
                if (!umbrella_scene() && !court.approaching) react(&court.actor[id]);
                return;
            }
        }
    }
    if (!court.ready) return;
    if (in_box(at, 909, 183, 98, 166) || in_box(at, 904, 0, 120, 169)) {
        start_flight();
        return;
    }
    /* Only the currently displayed wet plates have this fixed puddle
     * on the paving. A tap disturbs the water without faking pet footsteps. */
    if (court.wet >= WET_BAKED && in_box(at, 425, 463, 82, 20)) {
        lw_v52_scene_audio_puddle(true, lv_tick_get());
        return;
    }
    if (in_box(at, 346, 145, 394, 261)) show_heart();
}

static void input(lv_event_t *event)
{
    if (court.loading) return;
    lv_indev_t *device = lv_indev_active();
    if (device == NULL) return;
    lv_point_t point;
    lv_indev_get_point(device, &point);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        court.pressed = point;
        court.tracking = true;
        break;
    case LV_EVENT_PRESS_LOST:
        court.tracking = false;
        break;
    case LV_EVENT_RELEASED:
        if (court.tracking) {
            court.tracking = false;
            if (abs(point.x - court.pressed.x) < 18 && abs(point.y - court.pressed.y) < 18) tap(point);
        }
        break;
    default:
        break;
    }
}

static void detach(lv_event_t *event)
{
    (void)event;
    if (court.ready && !court.approaching && !umbrella_scene()) {
        const uint32_t now = lv_tick_get();
        for (unsigned id = 0; id < PETS; ++id) {
            const actor_t *pet = &court.actor[id];
            if (!pet->object || (id == CAT && lw_cat_at_home_bed())) continue;
            lw_v52_cat_life.yard[id] = (lw_pet_yard_life_t){
                .valid = true, .left = pet->left, .settle = pet->settle,
                .ready_to_move = pet->ready_to_move, .completed_first_tour = pet->completed_first_tour,
                .reacting = pet->reacting, .react_after_rise = pet->react_after_rise,
                .phase = (unsigned)pet->phase, .perch = pet->perch, .travel_ms = pet->travel_ms,
                .rng = pet->habit_rng, .phase_age = now - pet->last_motion,
                .excursion_age = now - pet->excursion_started, .excursion_wait = pet->excursion_wait,
                .pause_ms = pet->pause_ms, .x = pet->contact_x, .y = pet->contact_y,
            };
        }
    }
    if (court.request != NULL) loader_set(&court.request->canceled, 1);
    if (court.timer != NULL) lv_timer_delete(court.timer);
    lw_v52_scene_audio_stop();
    lw_v52_effects_unmount();
    sash_release();
    lw_v52_weather_art_release(court.waiting_wet);
    clear_shelter_patch();
    yard_idle_release(&court.winter_idle);
    yard_breath_release(&court.winter_breath);
    if (court.backdrop != NULL) {
        const void *previous = lv_image_get_src(court.backdrop);
        lv_image_set_src(court.backdrop, NULL);
        lw_v52_weather_art_release(previous);
    }
    for (unsigned i = 0; i < 2; ++i) {
        if (court.backgrounds[i].data != NULL) lv_image_cache_drop(&court.backgrounds[i]);
    }
    for (unsigned i = 0; i < ACTORS; ++i) {
        actor_t *actor = &court.actor[i];
        if (actor->object != NULL) lv_image_set_src(actor->object, NULL);
        if (actor->picture.data != NULL) lv_image_cache_drop(&actor->picture);
        lw_pet_shadow_release(&actor->shadow);
        free(actor->frame_pixels);
    }
    for (unsigned i = 0; i < 2; ++i) {
        actor_t *face = &court.face[i];
        if (face->object != NULL) lv_image_set_src(face->object, NULL);
        if (face->picture.data != NULL) lv_image_cache_drop(&face->picture);
    }
    release_lounge();
    request_release(court.request);
    if (court.rain_pin != NULL) lw_file_cache_unborrow(court.rain_cache, court.rain_pin);
    for (unsigned id = 0; id < PETS; ++id) {
        if (court.walk_normals[id].pin)
            lw_file_cache_unborrow(lw_v52_weather_art_cache(), court.walk_normals[id].pin);
    }
    if (court.alternate_pin) lw_file_cache_unborrow(lw_v52_weather_art_courtyard_cache(), court.alternate_pin);
    lw_v52_weather_art_stop();
    memset(&court, 0, sizeof(court));
}

static lv_obj_t *label(lv_obj_t *parent, const char *value, const lv_font_t *font)
{
    lv_obj_t *object = lv_label_create(parent);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_font(object, font, 0);
    lv_obj_set_style_text_color(object, lv_color_hex(0xffebd4), 0);
    lv_label_set_text(object, value);
    return object;
}

static void create_loading_scene(void)
{
    court.loading = lv_obj_create(court.scene);
    lv_obj_remove_style_all(court.loading);
    lv_obj_remove_flag(court.loading, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(court.loading, lv_color_hex(0x3d3030), 0);
    lv_obj_set_style_bg_opa(court.loading, LV_OPA_COVER, 0);
    lv_obj_set_size(court.loading, WIDTH, HEIGHT);

    lv_obj_t *picture = lv_image_create(court.loading);
    lv_obj_remove_flag(picture, LV_OBJ_FLAG_CLICKABLE);
    lv_image_set_src(picture, &loading_art);
    court.loading_picture = picture;
    lv_image_set_pivot(picture, 0, 0);
    lv_image_set_antialias(picture, false);
    lv_image_set_scale(picture, LV_SCALE_NONE * 4u);
    lv_obj_set_pos(picture, 0, 0);

    lv_obj_t *caption = lv_obj_create(court.loading);
    lv_obj_remove_style_all(caption);
    lv_obj_remove_flag(caption, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(caption, 194, 66);
    lv_obj_align(caption, LV_ALIGN_BOTTOM_MID, 0, -28);
    lv_obj_set_style_radius(caption, 7, 0);
    lv_obj_set_style_bg_color(caption, lv_color_hex(0x231c19), 0);
    lv_obj_set_style_bg_opa(caption, LV_OPA_80, 0);
    lv_obj_set_style_border_width(caption, 1, 0);
    lv_obj_set_style_border_color(caption, lv_color_hex(0xba8e63), 0);
    lv_obj_set_style_border_opa(caption, LV_OPA_70, 0);
    court.message = label(caption, "正在加载", &lw_font_22);
    lv_obj_align(court.message, LV_ALIGN_TOP_MID, 0, 9);
    court.loading_started = lv_tick_get();
    court.loading_phase = 0;
    for (unsigned i = 0; i < 3; ++i) {
        lv_obj_t *dot = lv_obj_create(caption);
        court.loading_dots[i] = dot;
        lv_obj_remove_style_all(dot);
        lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(dot, 5, 5);
        lv_obj_align(dot, LV_ALIGN_BOTTOM_MID, (int32_t)i * 13 - 13, -11);
        lv_obj_set_style_radius(dot, 1, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(0xffc98a), 0);
        lv_obj_set_style_bg_opa(dot, i == 0 ? LV_OPA_COVER : LV_OPA_40, 0);
    }
}

bool lw_v51_courtyard_available(const char *root)
{
    char path[PATH_LIMIT + 32];
    struct stat info;
    if (root == NULL || strlen(root) >= PATH_LIMIT) return false;
    for (unsigned i = 0; i < 2; ++i) {
        if (lw_path_join(path, sizeof(path), root, backgrounds[i]) &&
            stat(path, &info) == 0 && info.st_size == ROOM_SIZE) return true;
    }
    return false;
}

bool lw_v51_courtyard_open(lv_obj_t *parent, const char *root, bool night, void (*return_room)(void))
{
    if (parent == NULL || root == NULL || root[0] == '\0' || strlen(root) >= PATH_LIMIT ||
        court.scene != NULL) return false;
    memcpy(court.root, root, strlen(root) + 1);
    lw_sfx_init(court.root);
    court.return_room = return_room;
    court.night = night;
    court.scene = lv_obj_create(parent);
    lv_obj_remove_style_all(court.scene);
    lv_obj_remove_flag(court.scene, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(court.scene, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_set_size(court.scene, WIDTH, HEIGHT);
    lv_obj_set_pos(court.scene, 0, 0);
    lv_obj_set_style_bg_color(court.scene, lv_color_hex(0x3d3030), 0);
    lv_obj_set_style_bg_opa(court.scene, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(court.scene, detach, LV_EVENT_DELETE, NULL);
    lv_obj_add_event_cb(court.scene, input, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(court.scene, input, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(court.scene, input, LV_EVENT_RELEASED, NULL);
    court.backdrop = lv_image_create(court.scene);
    lv_obj_remove_flag(court.backdrop, LV_OBJ_FLAG_CLICKABLE);
    create_loading_scene();
    court.heart = lv_obj_create(court.scene);
    lv_obj_remove_style_all(court.heart);
    lv_obj_remove_flag(court.heart, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(court.heart, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(court.heart, 20, 18);
    lv_obj_set_pos(court.heart, 533, 132);
    lv_obj_add_event_cb(court.heart, draw_heart, LV_EVENT_DRAW_MAIN, NULL);
    court.return_label = lw_scene_nav_create(court.scene, true, back_to_room);
    court.fast_timer = true;
    court.timer = lv_timer_create(tick, MOTION_TICK_MS, NULL);
    if (court.timer == NULL) {
        lw_v51_courtyard_close();
        return false;
    }
    tick(NULL);
    return true;
}

void lw_v51_courtyard_close(void)
{
    if (court.scene == NULL) return;
    lv_obj_delete(court.scene);
}

lw_v51_courtyard_assets_t lw_v51_courtyard_asset_stats(void)
{
    lw_v51_courtyard_assets_t stats = {0};
    stats.backdrop_bytes = ROOM_SIZE * (unsigned)((court.backgrounds[0].data != NULL) +
                                                   (court.backgrounds[1].data != NULL));
    stats.requested_plate_ready = court.backgrounds[court.night].data != NULL;
    if (court.ready && court.request) {
        stats.motion_bytes = court.request->motion_bytes;
        stats.largest_motion_clip = court.request->largest_clip;
    }
    return stats;
}

bool lw_v51_courtyard_backdrop_ready(void) { return court.backdrop_ready; }
bool lw_v51_courtyard_ready(void) { return court.ready && court.loading == NULL; }
bool lw_v51_courtyard_is_night(void) { return court.night; }
int lw_v51_courtyard_winter_breath_level(unsigned person)
{
    if (person >= YARD_BREATH_PATCHES || !court.winter_breath.actor[person].visible) return -1;
    return court.winter_breath.actor[person].level;
}
int lw_v51_courtyard_winter_idle_frame(void)
{
    return court.winter_idle.pin ? (int)court.winter_idle.frame : -1;
}
bool lw_v51_courtyard_sheltered(void)
{
    if (!umbrella_scene() || court.approaching) return false;
    const bool live = court.wet == WET_LIVE || court.wet == WET_LIVE_ALIGNED;
    for (unsigned i = 0; i < PETS; ++i) {
        const actor_t *pet = &court.actor[i];
        if (pet->object == NULL) continue;
        if (live == lv_obj_has_flag(pet->object, LV_OBJ_FLAG_HIDDEN)) return false;
        if (live && (pet->contact_x != shelter_x[i] || pet->contact_y != shelter_y[i])) return false;
    }
    return true;
}

bool lw_v51_courtyard_approaching_shelter(void) { return court.approaching; }
unsigned lw_v51_courtyard_rain_head_mask(void) { return court.rain_head_mask; }
unsigned lw_v51_courtyard_shelter_frames(void) { return court.shelter.advances; }

bool lw_v51_courtyard_dragon_visible(void) { return court.flying; }


bool lw_v51_courtyard_pet_position(lw_v51_yard_pet_t pet, int *x, int *y)
{
    if ((unsigned)pet >= PETS) return false;
    const actor_t *actor = &court.actor[(unsigned)pet];
    if (!actor->object || !actor->shown || lv_obj_has_flag(actor->object, LV_OBJ_FLAG_HIDDEN)) return false;
    if (x) *x = actor->contact_x;
    if (y) *y = actor->contact_y;
    return true;
}

bool lw_v51_courtyard_cat_position(int *x, int *y)
{
    return lw_v51_courtyard_pet_position(LW_V51_YARD_CAT, x, y);
}

bool lw_v51_courtyard_cat_has_normal_map(void)
{
    return lw_v51_courtyard_cat_position(NULL, NULL) && court.actor[CAT].normal_buffer;
}
