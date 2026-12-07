/* Little World courtyard. SPDX-License-Identifier: MIT */
#include "lw_v51_courtyard.h"
#include "lw_pixel_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "lw_path.h"
#include "src/misc/cache/instance/lv_image_cache.h"

#ifdef ESP_PLATFORM
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

LV_FONT_DECLARE(lw_font_18);
LV_FONT_DECLARE(lw_font_22);

enum {
    WIDTH = 1024, HEIGHT = 600, ROOM_HEADER = 16,
    ROOM_SIZE = ROOM_HEADER + WIDTH * HEIGHT * 2,
    PACK_HEADER = 16, PACK_RECORD = 32, PACK_LIMIT = 8 * 1024 * 1024,
    PATH_LIMIT = 512, AMBIENT_TICK_MS = 32, MOTION_TICK_MS = 16
};

typedef enum { DOG, CAT, SLIME, PETS, DRAGON = PETS, COUPLE, ACTORS } actor_id_t;

/* Clear and rain sets, each day then night. The yard opens on the clear pair;
 * the debug strip switches to the rain pair without re-reading the card. */
static const char *const backgrounds[] = {
    "courtyard-day.lwr", "courtyard-night.lwr",
    "courtyard-rain-day.lwr", "courtyard-rain-night.lwr"
};
#define BACKDROP_COUNT 4
#define BACKDROP_RAIN 2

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

/* The painting is still, so the parts of it that should move are cut out at
 * build time (tools/courtyard_wind_pack.py) and slid here by a pixel or two. The
 * alpha border baked into each crop is what hides the seam: the middle is opaque
 * and travels, the rim fades out over the painting underneath. */
#define WIND_COUNT 5

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t picture;
    const uint8_t *pixels;
    int x, y, offset;
    int8_t amplitude;
    uint16_t period;
    uint8_t phase;
} wind_t;

typedef struct {
    const char *key;
    int x, y;
    int8_t amplitude;
    uint16_t period;
    uint8_t phase;
} wind_spec_t;

/* One entry per element in tools/courtyard_wind_pack.py. Longer periods belong
 * to the taller things, so the ivy does not keep time with the grass. */
static const wind_spec_t wind_specs[WIND_COUNT] = {
    {"vine", 296, 0, 2, 5200, 0},
    {"bush", 762, 196, 2, 4300, 3},
    {"ivy", 868, 0, 3, 6100, 6},
    {"grass", 0, 470, 2, 3900, 1},
    {"bloom", 16, 186, 2, 4700, 4},
};

/* Triangle wave, 16 stops, so the sway costs a table lookup instead of a sine. */
static const int8_t wind_steps[16] = {0, 1, 1, 2, 2, 1, 1, 0, 0, -1, -1, -2, -2, -1, -1, 0};

typedef struct {
    char root[PATH_LIMIT];
    uint8_t *backdrop[BACKDROP_COUNT];
    uint8_t *pack;
    size_t pack_bytes;
    uint8_t *wind;
    size_t wind_bytes;
#ifdef ESP_PLATFORM
    atomic_uint refs;
    atomic_bool ready, canceled;
#endif
} request_t;

typedef enum {
    PET_STANDING, PET_LYING, PET_RISING, PET_LOWERING
} pet_phase_t;

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t picture;
    clip_t idle, idle_left, walk, walk_left, tap;
    clip_t stand, stand_left, rest, rest_left, rise, rise_left, jump, jump_left;
    const clip_t *shown;
    uint8_t *frame_pixels;
    unsigned frame, perch, travel_ms;
    int x, y;
    uint32_t last_motion;
    pet_phase_t phase;
    bool left, shown_mirrored, reacting, settle, ready_to_move, react_after_rise;
} actor_t;

#ifdef ESP_PLATFORM
static atomic_bool loader_busy;
#endif

static struct {
    char root[PATH_LIMIT];
    lv_obj_t *scene, *backdrop, *message, *return_label, *heart;
    lv_timer_t *timer;
    request_t *request;
    lv_image_dsc_t backgrounds[BACKDROP_COUNT];
    actor_t actor[ACTORS];
    actor_t face[2];
    frame_bounds_t slime_bounds[32];
    clip_t breathing[2];
    clip_t faces[2][2];
    wind_t wind[WIND_COUNT];
    const uint8_t *wind_pack;
    size_t wind_pack_bytes;
    void (*return_room)(void);
    lv_point_t pressed;
    uint32_t dragon_started, dragon_wait, heart_started, breath_started;
    int heart_y;
    bool night, rain, ready, failed, tracking, flying, heart_visible, fast_timer;
} court;

static unsigned u16(const uint8_t *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)u16(p) | (uint32_t)u16(p + 2) << 16;
}

static bool request_canceled(const request_t *request)
{
#ifdef ESP_PLATFORM
    return atomic_load_explicit(&request->canceled, memory_order_relaxed);
#else
    (void)request;
    return false;
#endif
}

static uint8_t *read_asset(const request_t *request, const char *name, size_t limit, size_t *bytes)
{
    char path[PATH_LIMIT + 32];
    if (request_canceled(request) || !lw_path_join(path, sizeof(path), request->root, name)) return NULL;
    FILE *file = fopen(path, "rb");
    if (file == NULL) return NULL;
    const long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    uint8_t *data = size > 0 && (size_t)size <= limit && fseek(file, 0, SEEK_SET) == 0 ?
                    lw_pixel_alloc((size_t)size) : NULL;
    size_t done = 0;
    while (data != NULL && done < (size_t)size && !request_canceled(request)) {
        size_t chunk = (size_t)size - done;
        if (chunk > 16384u) chunk = 16384u;
        if (fread(data + done, 1, chunk, file) != chunk) break;
        done += chunk;
    }
    fclose(file);
    if (data == NULL || done != (size_t)size) {
        free(data);
        return NULL;
    }
    *bytes = done;
    return data;
}

static void request_release(request_t *request)
{
    if (request == NULL) return;
#ifdef ESP_PLATFORM
    if (atomic_fetch_sub_explicit(&request->refs, 1, memory_order_acq_rel) != 1) return;
#endif
    for (unsigned i = 0; i < BACKDROP_COUNT; ++i) free(request->backdrop[i]);
    free(request->pack);
    free(request->wind);
    free(request);
}

static void load_assets(request_t *request)
{
    for (unsigned i = 0; i < BACKDROP_COUNT; ++i) {
        size_t size = 0;
        uint8_t *data = read_asset(request, backgrounds[i], ROOM_SIZE, &size);
        if (data != NULL && size == ROOM_SIZE && memcmp(data, "LWSR0001", 8) == 0 &&
            u16(data + 8) == WIDTH && u16(data + 10) == HEIGHT) {
            request->backdrop[i] = data;
        } else {
            free(data);
        }
    }
    bool any = false;
    for (unsigned i = 0; i < BACKDROP_COUNT; ++i) any = any || request->backdrop[i] != NULL;
    if (any) {
        request->pack = read_asset(request, "courtyard.lwfa", PACK_LIMIT, &request->pack_bytes);
        /* 687 KB today; the cap leaves room for real Meowa clips of the same
         * regions if anyone ever pays for them. */
        request->wind = read_asset(request, "wind.lwfa", 2u * 1024u * 1024u, &request->wind_bytes);
    }
}

#ifdef ESP_PLATFORM
static void courtyard_loader(void *context)
{
    request_t *request = context;
    load_assets(request);
    atomic_store_explicit(&request->ready, true, memory_order_release);
    request_release(request);
    atomic_store_explicit(&loader_busy, false, memory_order_release);
    vTaskDelete(NULL);
}
#endif

static void start_request(void)
{
    if (court.request != NULL) return;
#ifdef ESP_PLATFORM
    if (atomic_exchange_explicit(&loader_busy, true, memory_order_acq_rel)) return;
#endif
    request_t *request = calloc(1, sizeof(*request));
    if (request == NULL) {
#ifdef ESP_PLATFORM
        atomic_store_explicit(&loader_busy, false, memory_order_release);
#endif
        court.failed = true;
        return;
    }
    memcpy(request->root, court.root, strlen(court.root) + 1);
    court.request = request;
#ifdef ESP_PLATFORM
    atomic_init(&request->refs, 2);
    atomic_init(&request->ready, false);
    atomic_init(&request->canceled, false);
    if (xTaskCreate(courtyard_loader, "lw_courtyard", 4096, request, 3, NULL) != pdPASS) {
        atomic_store_explicit(&request->ready, true, memory_order_release);
        request_release(request);
        atomic_store_explicit(&loader_busy, false, memory_order_release);
    }
#else
    load_assets(request);
#endif
}

static bool request_ready(const request_t *request)
{
#ifdef ESP_PLATFORM
    return atomic_load_explicit(&request->ready, memory_order_acquire);
#else
    return request != NULL;
#endif
}

static clip_t find_clip_in(const uint8_t *pack, size_t size, const char *name)
{
    if (pack == NULL || size < PACK_HEADER || memcmp(pack, "LWFA0001", 8) != 0 ||
        u16(pack + 8) != 1 || u32(pack + 12) != size) return (clip_t){0};
    const unsigned records = u16(pack + 10);
    const size_t first_frame = PACK_HEADER + (size_t)records * PACK_RECORD;
    if (records == 0 || records > 48 || first_frame > size) return (clip_t){0};
    for (unsigned i = 0; i < records; ++i) {
        const uint8_t *record = pack + PACK_HEADER + i * PACK_RECORD;
        char key[13] = {0};
        memcpy(key, record, 12);
        if (strcmp(key, name) != 0) continue;
        const unsigned frames = u16(record + 12);
        const unsigned w = u16(record + 14), h = u16(record + 16);
        const unsigned x = u16(record + 18), y = u16(record + 20);
        const unsigned frame_ms = u16(record + 24);
        const uint32_t offset = u32(record + 28);
        if (w == 0 || w > 512 || h == 0 || h > 384 || x > w || y > h ||
            frames == 0 || frames > 32 || frame_ms < 20 || frame_ms > 2000 ||
            offset < first_frame || offset > size || (offset & 1u) != 0 ||
            (frames > 1 && (w * h & 1u) != 0) ||
            (uint64_t)w * h * 3 * frames > size - offset) break;
        return (clip_t){pack + offset, w, h, x, y, frames, frame_ms};
    }
    return (clip_t){0};
}

static clip_t find_clip(const request_t *request, const char *name)
{
    return find_clip_in(request->pack, request->pack_bytes, name);
}

static void wind_rebuild(void)
{
    for (unsigned i = 0; i < WIND_COUNT; ++i) {
        wind_t *wind = &court.wind[i];
        if (wind->object != NULL) {
            lv_image_set_src(wind->object, NULL);
            lv_obj_delete(wind->object);
            wind->object = NULL;
        }
        if (wind->picture.data != NULL) {
            lv_image_cache_drop(&wind->picture);
            memset(&wind->picture, 0, sizeof(wind->picture));
        }
        wind->pixels = NULL;
        wind->offset = 0;
        if (court.wind_pack == NULL) continue;
        char name[13];
        snprintf(name, sizeof(name), "%s.%s", wind_specs[i].key, court.night ? "night" : "day");
        const clip_t clip = find_clip_in(court.wind_pack, court.wind_pack_bytes, name);
        if (clip.pixels == NULL) continue;
        wind->pixels = clip.pixels;
        wind->x = wind_specs[i].x;
        wind->y = wind_specs[i].y;
        wind->amplitude = wind_specs[i].amplitude;
        wind->period = wind_specs[i].period;
        wind->phase = wind_specs[i].phase;
        wind->object = lv_image_create(court.scene);
        lv_obj_remove_flag(wind->object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_image_set_antialias(wind->object, false);
        wind->picture = lw_pixel_rgb565_image(wind->pixels, clip.width, clip.height, true);
        lv_image_set_src(wind->object, &wind->picture);
        lv_obj_set_pos(wind->object, wind->x, wind->y);
        /* Above the backdrop, below anything that walks. */
        lv_obj_move_to_index(wind->object, (int)i + 1);
    }
}

static void wind_tick(void)
{
    const uint32_t now = lv_tick_get();
    for (unsigned i = 0; i < WIND_COUNT; ++i) {
        wind_t *wind = &court.wind[i];
        if (wind->object == NULL || wind->period == 0) continue;
        const uint32_t span = wind->period;
        const uint32_t t = (now + (uint32_t)wind->phase * span / WIND_COUNT) % span;
        const int offset = (int)wind_steps[t * 16u / span] * wind->amplitude / 2;
        if (offset == wind->offset) continue;
        wind->offset = offset;
        lv_obj_set_style_translate_x(wind->object, offset, 0);
    }
}

static void install_wind(const request_t *request)
{
    court.wind_pack = request->wind;
    court.wind_pack_bytes = request->wind_bytes;
    wind_rebuild();
}

static void pose(actor_t *actor, const clip_t *clip, unsigned frame, int x, int y)
{
    if (actor->object == NULL || clip->pixels == NULL) return;
    const bool mirror = actor != &court.actor[SLIME] && actor->left && actor->frame_pixels != NULL &&
                        (clip == &actor->stand || clip == &actor->rest ||
                         clip == &actor->rise || clip == &actor->jump);
    const bool compact = actor == &court.actor[SLIME] && clip == &actor->walk &&
                         actor->frame_pixels != NULL;
    const frame_bounds_t bounds = compact ? court.slime_bounds[frame] :
                                  (frame_bounds_t){0, 0, clip->width, clip->height};
    if (actor->shown != clip || actor->frame != frame || actor->shown_mirrored != mirror) {
        if (actor->picture.data != NULL) lv_image_cache_drop(&actor->picture);
        const size_t pixels = (size_t)clip->width * clip->height;
        const uint8_t *source = clip->pixels + pixels * 3u * frame;
        if (mirror) {
            const uint16_t *src_color = (const uint16_t *)source;
            uint16_t *dst_color = (uint16_t *)actor->frame_pixels;
            const uint8_t *src_alpha = source + pixels * 2u;
            uint8_t *dst_alpha = actor->frame_pixels + pixels * 2u;
            for (unsigned row = 0; row < clip->height; ++row) {
                const size_t offset = (size_t)row * clip->width;
                for (unsigned col = 0; col < clip->width; ++col) {
                    const size_t src = offset + clip->width - 1u - col;
                    dst_color[offset + col] = src_color[src];
                    dst_alpha[offset + col] = src_alpha[src];
                }
            }
            source = actor->frame_pixels;
        } else if (compact) {
            const uint8_t *src_alpha = source + pixels * 2u;
            const size_t compact_pixels = (size_t)bounds.width * bounds.height;
            uint8_t *dst_alpha = actor->frame_pixels + compact_pixels * 2u;
            for (unsigned row = 0; row < bounds.height; ++row) {
                const size_t source_row = (size_t)(bounds.y + row) * clip->width + bounds.x;
                const size_t target_row = (size_t)row * bounds.width;
                memcpy(actor->frame_pixels + target_row * 2u, source + source_row * 2u, bounds.width * 2u);
                memcpy(dst_alpha + target_row, src_alpha + source_row, bounds.width);
            }
            source = actor->frame_pixels;
        }
        actor->picture = lw_pixel_rgb565_image(source, bounds.width, bounds.height, true);
        lv_image_set_src(actor->object, &actor->picture);
        lv_obj_invalidate(actor->object);
        actor->shown = clip;
        actor->frame = frame;
        actor->shown_mirrored = mirror;
    }
    x -= mirror ? (int)clip->width - 1 - (int)clip->anchor_x : (int)clip->anchor_x - (int)bounds.x;
    y -= (int)clip->anchor_y - (int)bounds.y;
    if (x != actor->x || y != actor->y) {
        lv_obj_set_pos(actor->object, x, y);
        actor->x = x;
        actor->y = y;
    }
}

/* Which of the four backdrops this frame should show. Rain never silently
 * falls back to the clear set on its own: the caller decides that. */
static int backdrop_index(void)
{
    return (court.rain ? BACKDROP_RAIN : 0) + (court.night ? 1 : 0);
}

/* True while the artwork for the requested pair exists. Named separately from
 * the loader helper above, which answers a different question. */
static bool backdrop_present(int index)
{
    return index >= 0 && index < BACKDROP_COUNT && court.backgrounds[index].data != NULL;
}

static void breathe(void)
{
    actor_t *couple = &court.actor[COUPLE];
    const clip_t *clip = &court.breathing[court.night];
    if (couple->object == NULL) return;
    if (clip->pixels == NULL || !backdrop_present(backdrop_index())) {
        lv_obj_add_flag(couple->object, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (lv_obj_has_flag(couple->object, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_remove_flag(couple->object, LV_OBJ_FLAG_HIDDEN);
    }
    const unsigned frame = (lv_tick_elaps(court.breath_started) / clip->frame_ms) % clip->frames;
    pose(couple, clip, frame, 533, 278);
}

static void animate_faces(void)
{
    static const struct {
        int x, y;
        unsigned period, offset;
    } people[] = {
        {420, 145, 5700, 1000},
        {532, 150, 7300, 3400},
    };
    const uint32_t elapsed = lv_tick_elaps(court.breath_started);
    for (unsigned i = 0; i < 2; ++i) {
        actor_t *face = &court.face[i];
        const clip_t *clip = &court.faces[i][court.night];
        if (face->object == NULL) continue;
        if (clip->pixels == NULL || !backdrop_present(backdrop_index())) {
            if (!lv_obj_has_flag(face->object, LV_OBJ_FLAG_HIDDEN)) {
                lv_obj_add_flag(face->object, LV_OBJ_FLAG_HIDDEN);
            }
            continue;
        }
        if (lv_obj_has_flag(face->object, LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_remove_flag(face->object, LV_OBJ_FLAG_HIDDEN);
        }
        const unsigned time = (elapsed + people[i].offset) % people[i].period;
        const unsigned frame = time < clip->frames * clip->frame_ms ? time / clip->frame_ms : 0;
        pose(face, clip, frame, people[i].x, people[i].y);
    }
}

static void set_light(bool night)
{
    court.night = night;
    const int want = backdrop_index();
    int pick = want;
    if (!backdrop_present(pick)) pick = (court.rain ? 0 : BACKDROP_RAIN) + (night ? 1 : 0);
    if (!backdrop_present(pick)) pick = night ? 1 : 0;
    const lv_image_dsc_t *backdrop = backdrop_present(pick) ? &court.backgrounds[pick] : NULL;
    if (backdrop != NULL) lv_image_set_src(court.backdrop, backdrop);
    const bool tint_backdrop = backdrop != NULL && pick != want;
    lv_obj_set_style_image_recolor(court.backdrop, lv_color_hex(night ? 0x253354 : 0xffca92), 0);
    lv_obj_set_style_image_recolor_opa(court.backdrop, tint_backdrop ? LV_OPA_40 : LV_OPA_TRANSP, 0);
    for (unsigned i = 0; i < PETS; ++i) {
        lv_obj_t *object = court.actor[i].object;
        if (object == NULL) continue;
        lv_obj_set_style_image_recolor(object, lv_color_hex(0x454561), 0);
        lv_obj_set_style_image_recolor_opa(object, night ? LV_OPA_30 : LV_OPA_TRANSP, 0);
    }
    breathe();
    animate_faces();
    /* The crops are per scene: swapping day for night has to swap them too. */
    wind_rebuild();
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
    if (actor->frame_pixels == NULL) return;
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

static void install_assets(const request_t *request)
{
    for (unsigned i = 0; i < BACKDROP_COUNT; ++i) {
        if (request->backdrop[i] != NULL) {
            court.backgrounds[i] = lw_pixel_rgb565_image(request->backdrop[i] + ROOM_HEADER, WIDTH, HEIGHT, false);
        }
    }
    if (court.backgrounds[0].data == NULL && court.backgrounds[1].data == NULL) {
        lv_label_set_text(court.message, "资源无法读取");
        court.failed = true;
        return;
    }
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
            const clip_t *directions[] = {&actor->stand, &actor->rest, &actor->rise, &actor->jump};
            size_t largest = 0;
            for (unsigned j = 0; j < sizeof(directions) / sizeof(directions[0]); ++j) {
                const size_t bytes = (size_t)directions[j]->width * directions[j]->height * 3u;
                if (bytes > largest) largest = bytes;
            }
            if (largest > 0) actor->frame_pixels = lw_pixel_alloc(largest);
        } else {
            prepare_slime_frames(actor);
        }
        actor->object = actor_image();
        actor->last_motion = lv_tick_get();
        const perch_t *where = pets[id].route;
        if (id == DOG && actor->rest.pixels != NULL && actor->rise.pixels != NULL) {
            actor->phase = PET_LYING;
            pose(actor, &actor->rest, 0, where->x, where->y);
        } else {
            const clip_t *initial = actor->stand.pixels != NULL ? &actor->stand : &actor->idle;
            pose(actor, initial, 0, where->x, where->y);
        }
    }
    lv_obj_add_flag(court.message, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_to_index(court.heart, -1);
    lv_obj_move_to_index(court.return_label, -1);
    install_wind(request);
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

static void animate_pet(actor_id_t id)
{
    actor_t *actor = &court.actor[id];
    if (actor->object == NULL) return;
    const uint32_t now = lv_tick_get();
    const perch_t *route = pets[id].route;
    const unsigned next = (actor->perch + 1u) % pets[id].count;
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
            pose(actor, authored ? clip : pet_idle(actor), authored ? elapsed / clip->frame_ms : 0,
                 from->x, from->y - lift);
            return;
        }
        actor->reacting = false;
        actor->last_motion = now;
        elapsed = 0;
    }
    if (actor->phase == PET_LYING) {
        const clip_t *rest = pet_rest(actor);
        if (elapsed < from->rest_ms + (court.night ? 340u : 0u)) {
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
        const unsigned wait = actor->ready_to_move ? 200u :
                              actor->settle ? 350u : from->rest_ms + (court.night ? 340u : 0u);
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
    pose(actor, walk, frame, from->x + dx * phase / 256, from->y + dy * phase / 256 - lift);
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

static void tick(lv_timer_t *timer)
{
    (void)timer;
    if (!court.ready && !court.failed) {
        start_request();
        request_t *request = court.request;
        if (request == NULL) {
            if (court.failed) lv_label_set_text(court.message, "资源无法读取");
        } else if (request_ready(request)) {
            install_assets(request);
        }
    }
    if (!court.ready) return;
    animate_flight();
    breathe();
    animate_faces();
    wind_tick();
    bool animating = false;
    for (unsigned i = 0; i < PETS; ++i) {
        animate_pet((actor_id_t)i);
        animating |= court.actor[i].reacting || court.actor[i].travel_ms != 0 ||
                     court.actor[i].phase == PET_RISING || court.actor[i].phase == PET_LOWERING;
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
    if (actor->object == NULL || actor->shown == NULL) return false;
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

static void tap(lv_point_t at)
{
    if (in_box(at, 0, 516, 156, 84)) {
        if (court.return_room != NULL) court.return_room();
        return;
    }
    if (in_box(at, 744, 21, 82, 121)) {
        set_light(!court.night);
        return;
    }
    if (court.ready) {
        for (unsigned i = PETS; i > 0; --i) {
            const actor_id_t id = pet_layers[i - 1];
            if (in_actor(at, id)) {
                react(&court.actor[id]);
                return;
            }
        }
    }
    if (in_box(at, 26, 14, 252, 216)) {
        if (court.return_room != NULL) court.return_room();
        return;
    }
    if (!court.ready) return;
    if (in_box(at, 909, 183, 98, 166) || in_box(at, 904, 0, 120, 169)) {
        start_flight();
        return;
    }
    if (in_box(at, 346, 145, 394, 261)) show_heart();
}

static void input(lv_event_t *event)
{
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
    if (court.timer != NULL) lv_timer_delete(court.timer);
    if (court.backdrop != NULL) lv_image_set_src(court.backdrop, NULL);
    for (unsigned i = 0; i < BACKDROP_COUNT; ++i) {
        if (court.backgrounds[i].data != NULL) lv_image_cache_drop(&court.backgrounds[i]);
    }
    for (unsigned i = 0; i < ACTORS; ++i) {
        actor_t *actor = &court.actor[i];
        if (actor->object != NULL) lv_image_set_src(actor->object, NULL);
        if (actor->picture.data != NULL) lv_image_cache_drop(&actor->picture);
        free(actor->frame_pixels);
    }
    for (unsigned i = 0; i < 2; ++i) {
        actor_t *face = &court.face[i];
        if (face->object != NULL) lv_image_set_src(face->object, NULL);
        if (face->picture.data != NULL) lv_image_cache_drop(&face->picture);
    }
    for (unsigned i = 0; i < WIND_COUNT; ++i) {
        if (court.wind[i].object != NULL) lv_image_set_src(court.wind[i].object, NULL);
        if (court.wind[i].picture.data != NULL) lv_image_cache_drop(&court.wind[i].picture);
    }
    if (court.request != NULL) {
#ifdef ESP_PLATFORM
        atomic_store_explicit(&court.request->canceled, true, memory_order_relaxed);
#endif
        request_release(court.request);
    }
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

/* ---- developer controls ---------------------------------------------------
 * The weather can be driven by hand: clear, rain, day, night. These only change
 * what the yard draws; the weather service and the environment model are not
 * consulted, which is the point - the art path can be judged before the network
 * path exists.
 *
 * The board has no buttons for this. A tap plus a 460 KB screenshot over 115200
 * baud costs forty seconds per look, so the board is driven from the desktop
 * ("w rain" on the serial REPL) through the same two functions. The host build
 * keeps the strip because the suite should click what a person would. */
#ifndef LW_COURT_DEBUG
#if defined(ESP_PLATFORM)
#define LW_COURT_DEBUG 0
#else
#define LW_COURT_DEBUG 1
#endif
#endif

static void debug_apply(bool rain, bool night)
{
    if (court.scene == NULL) return;
    court.rain = rain;
    set_light(night);
}

#if LW_COURT_DEBUG
static void debug_clear(lv_event_t *event) { (void)event; debug_apply(false, court.night); }
static void debug_rain(lv_event_t *event) { (void)event; debug_apply(true, court.night); }

static void debug_button(lv_obj_t *parent, const char *caption, int x, lv_event_cb_t handler)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(button, 74, 40);
    lv_obj_set_pos(button, x, 18);
    lv_obj_set_style_radius(button, 9, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x34282b), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_70, 0);
    lv_obj_set_style_border_width(button, 0, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_add_event_cb(button, handler, LV_EVENT_CLICKED, NULL);
    lv_obj_t *caption_label = label(button, caption, &lw_font_18);
    lv_obj_set_style_text_color(caption_label, lv_color_hex(0xfff4ee), 0);
    lv_obj_center(caption_label);
}

static void debug_strip(lv_obj_t *parent)
{
    /* Weather only: the light is the console's job ("w day"), and "昼" is not in
     * the font subset, so two buttons instead of four. */
    debug_button(parent, "晴", 720, debug_clear);
    debug_button(parent, "雨", 802, debug_rain);
}
#endif

bool lw_v51_courtyard_open(lv_obj_t *parent, const char *root, bool night, void (*return_room)(void))
{
    if (parent == NULL || root == NULL || root[0] == '\0' || strlen(root) >= PATH_LIMIT ||
        court.scene != NULL) return false;
    memcpy(court.root, root, strlen(root) + 1);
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
    court.message = label(court.scene, "正在加载", &lw_font_22);
    lv_obj_center(court.message);
    court.heart = lv_obj_create(court.scene);
    lv_obj_remove_style_all(court.heart);
    lv_obj_remove_flag(court.heart, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(court.heart, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_size(court.heart, 20, 18);
    lv_obj_set_pos(court.heart, 533, 132);
    lv_obj_add_event_cb(court.heart, draw_heart, LV_EVENT_DRAW_MAIN, NULL);
    court.return_label = label(court.scene, "返回小家", &lw_font_18);
    lv_obj_set_style_bg_color(court.return_label, lv_color_hex(0x34282b), 0);
    lv_obj_set_style_bg_opa(court.return_label, LV_OPA_70, 0);
    lv_obj_set_style_pad_hor(court.return_label, 13, 0);
    lv_obj_set_style_pad_ver(court.return_label, 6, 0);
    lv_obj_set_style_radius(court.return_label, 8, 0);
    lv_obj_set_pos(court.return_label, 27, 548);
#if LW_COURT_DEBUG
    debug_strip(court.scene);
#endif
    court.timer = lv_timer_create(tick, AMBIENT_TICK_MS, NULL);
    if (court.timer == NULL) {
        lw_v51_courtyard_close();
        return false;
    }
    tick(NULL);
    return true;
}

void lw_v51_courtyard_close(void)
{
    if (court.scene != NULL) lv_obj_delete(court.scene);
}

void lw_v51_courtyard_debug_weather(bool rain) { debug_apply(rain, court.night); }
void lw_v51_courtyard_debug_night(bool night) { debug_apply(court.rain, night); }
bool lw_v51_courtyard_is_rain(void) { return court.rain; }

bool lw_v51_courtyard_ready(void) { return court.ready; }
bool lw_v51_courtyard_is_night(void) { return court.night; }
bool lw_v51_courtyard_dragon_visible(void) { return court.flying; }
