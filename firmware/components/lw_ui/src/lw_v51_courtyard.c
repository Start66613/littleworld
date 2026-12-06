/* Little World courtyard. SPDX-License-Identifier: MIT */
#include "lw_v51_courtyard.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "lw_path.h"
#include "src/misc/cache/instance/lv_image_cache.h"

#ifdef ESP_PLATFORM
#include <stdatomic.h>
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

LV_FONT_DECLARE(lw_font_18);
LV_FONT_DECLARE(lw_font_22);

enum {
    WIDTH = 1024, HEIGHT = 600, ROOM_HEADER = 16,
    ROOM_SIZE = ROOM_HEADER + WIDTH * HEIGHT * 2,
    PACK_HEADER = 16, PACK_RECORD = 32, PACK_LIMIT = 4 * 1024 * 1024,
    PATH_LIMIT = 512, IDLE_TICK_MS = 55, MOTION_TICK_MS = 16
};

typedef enum { COUPLE, DOG, CAT, SLIME, DRAGON, ACTORS } actor_id_t;

static const char *const backgrounds[] = {"courtyard-day.lwr", "courtyard-night.lwr"};

static const struct { const char *name; int x, y; unsigned delay; } actors[] = {
    {"couple", 565, 320, 7900},
    {"dog", 286, 450, 6500},
    {"cat", 775, 450, 5300},
    {"slime", 659, 504, 4600},
    {"dragon", 0, 75, 0},
};

typedef struct {
    const uint8_t *pixels;
    unsigned width, height, anchor_x, anchor_y, frames, frame_ms;
} clip_t;

typedef struct {
    char root[PATH_LIMIT];
    uint8_t *backdrop[2];
    uint8_t *pack;
    size_t pack_bytes;
#ifdef ESP_PLATFORM
    atomic_uint refs;
    atomic_bool ready, canceled;
#endif
} request_t;

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t picture;
    clip_t idle, tap;
    const clip_t *shown;
    unsigned frame;
    int x, y;
    uint32_t last_motion;
    bool reacting;
} actor_t;

#ifdef ESP_PLATFORM
static atomic_bool loader_busy;
#endif

static struct {
    char root[PATH_LIMIT];
    lv_obj_t *scene, *backdrop, *message, *return_label, *heart;
    lv_timer_t *timer;
    request_t *request;
    lv_image_dsc_t backgrounds[2];
    actor_t actor[ACTORS];
    void (*return_room)(void);
    lv_point_t pressed;
    uint32_t dragon_started, dragon_wait, heart_started;
    uint32_t glow_started, pollen_started;
    lv_obj_t *lantern_glow, *pollen[3], *wing_shadow;
    int pollen_x[3], pollen_y[3];
    int glow_opa;
    bool pollen_ready;
    int heart_y;
    bool night, ready, failed, tracking, flying, heart_visible, fast_timer;
} court;

static void build_ambience(void);

static unsigned u16(const uint8_t *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)u16(p) | (uint32_t)u16(p + 2) << 16;
}

static uint8_t *pixel_buffer(size_t bytes)
{
#ifdef ESP_PLATFORM
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return malloc(bytes);
#endif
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
                    pixel_buffer((size_t)size) : NULL;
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
    for (unsigned i = 0; i < 2; ++i) free(request->backdrop[i]);
    free(request->pack);
    free(request);
}

static void load_assets(request_t *request)
{
    for (unsigned i = 0; i < 2; ++i) {
        size_t size = 0;
        uint8_t *data = read_asset(request, backgrounds[i], ROOM_SIZE, &size);
        if (data != NULL && size == ROOM_SIZE && memcmp(data, "LWSR0001", 8) == 0 &&
            u16(data + 8) == WIDTH && u16(data + 10) == HEIGHT) {
            request->backdrop[i] = data;
        } else {
            free(data);
        }
    }
    if (request->backdrop[0] != NULL || request->backdrop[1] != NULL) {
        request->pack = read_asset(request, "courtyard.lwfa", PACK_LIMIT, &request->pack_bytes);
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

static clip_t find_clip(const request_t *request, const char *name)
{
    const uint8_t *pack = request->pack;
    const size_t size = request->pack_bytes;
    if (pack == NULL || size < PACK_HEADER || memcmp(pack, "LWFA0001", 8) != 0 ||
        u16(pack + 8) != 1 || u32(pack + 12) != size) return (clip_t){0};
    const unsigned records = u16(pack + 10);
    const size_t first_frame = PACK_HEADER + (size_t)records * PACK_RECORD;
    if (records == 0 || records > 24 || first_frame > size) return (clip_t){0};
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

static lv_image_dsc_t picture(const uint8_t *data, unsigned w, unsigned h, bool alpha)
{
    return (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = alpha ? LV_COLOR_FORMAT_RGB565A8 : LV_COLOR_FORMAT_RGB565,
                   .w = w, .h = h, .stride = w * 2},
        .data_size = w * h * (alpha ? 3u : 2u), .data = data,
    };
}

static void pose(actor_t *actor, const clip_t *clip, unsigned frame, int x, int y)
{
    if (actor->object == NULL || clip->pixels == NULL) return;
    if (actor->shown != clip || actor->frame != frame) {
        if (actor->picture.data != NULL) lv_image_cache_drop(&actor->picture);
        actor->picture = picture(clip->pixels + (size_t)clip->width * clip->height * 3 * frame,
                                 clip->width, clip->height, true);
        lv_image_set_src(actor->object, &actor->picture);
        lv_obj_invalidate(actor->object);
        actor->shown = clip;
        actor->frame = frame;
    }
    x -= (int)clip->anchor_x;
    y -= (int)clip->anchor_y;
    if (x != actor->x || y != actor->y) {
        lv_obj_set_pos(actor->object, x, y);
        actor->x = x;
        actor->y = y;
    }
}

static void set_light(bool night)
{
    court.night = night;
    const lv_image_dsc_t *backdrop = &court.backgrounds[night];
    if (backdrop->data == NULL) backdrop = &court.backgrounds[!night];
    if (backdrop->data != NULL) lv_image_set_src(court.backdrop, backdrop);
    const bool tint_backdrop = backdrop->data != NULL && court.backgrounds[night].data == NULL;
    lv_obj_set_style_image_recolor(court.backdrop, lv_color_hex(night ? 0x253354 : 0xffca92), 0);
    lv_obj_set_style_image_recolor_opa(court.backdrop, tint_backdrop ? LV_OPA_40 : LV_OPA_TRANSP, 0);
    for (unsigned i = 0; i < ACTORS; ++i) {
        lv_obj_t *object = court.actor[i].object;
        if (object == NULL) continue;
        lv_obj_set_style_image_recolor(object, lv_color_hex(0x454561), 0);
        /* Keep the large moving layer on the straight native-scale blend path. */
        lv_obj_set_style_image_recolor_opa(object, night && i != DRAGON ? LV_OPA_30 : LV_OPA_TRANSP, 0);
    }
}

static void pet_reset(void);

static void install_assets(const request_t *request)
{
    for (unsigned i = 0; i < 2; ++i) {
        if (request->backdrop[i] != NULL) {
            court.backgrounds[i] = picture(request->backdrop[i] + ROOM_HEADER, WIDTH, HEIGHT, false);
        }
    }
    if (court.backgrounds[0].data == NULL && court.backgrounds[1].data == NULL) {
        lv_label_set_text(court.message, "资源无法读取");
        court.failed = true;
        return;
    }
    for (unsigned i = 0; i < ACTORS; ++i) {
        actor_t *actor = &court.actor[i];
        actor->idle = find_clip(request, actors[i].name);
        if (actor->idle.pixels == NULL) continue;
        char tap_name[13];
        snprintf(tap_name, sizeof(tap_name), "%s.tap", actors[i].name);
        actor->tap = find_clip(request, tap_name);
        actor->object = lv_image_create(court.scene);
        lv_obj_remove_flag(actor->object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_image_set_antialias(actor->object, false);
        actor->last_motion = lv_tick_get();
        if (i == DRAGON) {
            lv_obj_add_flag(actor->object, LV_OBJ_FLAG_HIDDEN);
        } else {
            pose(actor, &actor->idle, 0, actors[i].x, actors[i].y);
        }
    }
    lv_obj_add_flag(court.message, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_to_index(court.return_label, -1);
    set_light(court.night);
    court.dragon_wait = lv_tick_get();
    build_ambience();
    pet_reset();
    court.ready = true;
}

static void motion_period(bool fast)
{
    if (court.timer == NULL || fast == court.fast_timer) return;
    court.fast_timer = fast;
    lv_timer_set_period(court.timer, fast ? MOTION_TICK_MS : IDLE_TICK_MS);
    if (fast) lv_timer_ready(court.timer);
}

static void start_flight(void)
{
    if (court.flying || court.actor[DRAGON].object == NULL) return;
    court.flying = true;
    court.dragon_started = lv_tick_get();
    lv_obj_remove_flag(court.actor[DRAGON].object, LV_OBJ_FLAG_HIDDEN);
    lv_image_set_scale(court.actor[DRAGON].object, 116);   /* ~45%: a bird, not a prop */
    motion_period(true);
}

/* The garden has one pocket of open sky, above the gate on the right. The
 * dragon keeps to it: small, translucent, drifting in and out of the leaves
 * rather than crossing the whole picture. Gliding at that distance is a mood,
 * and it is also what the painting can carry without looking pasted on. */
static void animate_flight(void)
{
    enum { GLIDE_MS = 18000, POCKET_LEFT = 930, POCKET_RIGHT = 1034, POCKET_TOP = 30, POCKET_DROP = 64 };
    actor_t *dragon = &court.actor[DRAGON];
    if (dragon->object == NULL) return;
    if (!court.flying) {
        if (lv_tick_elaps(court.dragon_wait) >= (court.night ? 52000u : 38000u)) start_flight();
        return;
    }
    const uint32_t elapsed = lv_tick_elaps(court.dragon_started);
    if (elapsed >= GLIDE_MS) {
        lv_obj_add_flag(dragon->object, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(court.wing_shadow, LV_OBJ_FLAG_HIDDEN);
        court.flying = false;
        court.dragon_wait = lv_tick_get();
        return;
    }
    /* Back and forth inside the pocket: it never leaves the picture, so there is
     * no pop at the edges to hide behind a fade. */
    const uint32_t phase = elapsed < GLIDE_MS / 2u ? elapsed : GLIDE_MS - elapsed;
    const uint32_t half = GLIDE_MS / 2u;
    const int x = POCKET_RIGHT - (int)((POCKET_RIGHT - POCKET_LEFT) * phase / half);
    const int y = POCKET_TOP + (int)(POCKET_DROP * phase / half);
    const unsigned beat = (elapsed / (dragon->idle.frame_ms ? dragon->idle.frame_ms : 220u)) %
                          (dragon->idle.frames ? dragon->idle.frames : 1u);
    pose(dragon, &dragon->idle, beat, x, y);

    /* The shadow swings across the paving on the same clock, well below the body
     * so the eye links the two without them touching. */
    if (court.wing_shadow != NULL) {
        const int sx = 900 - (int)(640u * elapsed / GLIDE_MS);
        const int sy = 322 + (int)(120u * elapsed / GLIDE_MS);
        lv_obj_remove_flag(court.wing_shadow, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(court.wing_shadow, sx, sy);
        lv_obj_set_style_bg_opa(court.wing_shadow, 22, 0);
    }
}

/* --- pets that wander the yard -------------------------------------------
 * The three small creatures used to sit wherever the painting put them. Each
 * one now settles, picks a spot - paving, bench seat, the window box - walks
 * there, hops up when the spot is higher, and settles again. Only frames and
 * positions change; no object is created or destroyed while the yard is up.
 */
typedef enum { PET_SETTLE, PET_WALK, PET_HOP } pet_mode_t;

typedef struct {
    int x, y;
    int from_x, from_y, to_x, to_y;
    pet_mode_t mode;
    uint32_t started;
    uint32_t wait_ms;
    int8_t facing;
    int8_t applied_facing;
} pet_t;

static pet_t s_pets[ACTORS];

static const int k_ground[][2] = {{300, 470}, {405, 505}, {560, 500}, {700, 505},
                                  {840, 470}, {252, 424}, {884, 424}};
static const int k_seat[][2] = {{356, 338}, {468, 338}, {604, 338}, {694, 338}};
static const int k_sill[][2] = {{112, 232}, {190, 232}};

static unsigned pet_random(unsigned limit)
{
    static uint32_t seed = 0x9e3779b9u;
    seed = seed * 1664525u + 1013904223u + lv_tick_get();
    return limit ? (seed >> 9) % limit : 0u;
}

static void pet_reset(void)
{
    for (unsigned i = COUPLE; i < ACTORS; ++i) {
        s_pets[i].x = actors[i].x;
        s_pets[i].y = actors[i].y;
        s_pets[i].from_x = s_pets[i].x;
        s_pets[i].from_y = s_pets[i].y;
        s_pets[i].to_x = s_pets[i].x;
        s_pets[i].to_y = s_pets[i].y;
        s_pets[i].mode = PET_SETTLE;
        s_pets[i].started = lv_tick_get();
        s_pets[i].wait_ms = 1400u + pet_random(2200u);
        s_pets[i].facing = 1;
        s_pets[i].applied_facing = 0;
    }
}

static void pet_choose(actor_id_t id)
{
    pet_t *pet = &s_pets[id];
    const unsigned roll = pet_random(100u);
    const int(*spot)[2];
    unsigned count;
    if (roll < 58u) {
        spot = k_ground;
        count = (unsigned)(sizeof(k_ground) / sizeof(k_ground[0]));
    } else if (roll < 86u) {
        spot = k_seat;
        count = (unsigned)(sizeof(k_seat) / sizeof(k_seat[0]));
    } else {
        spot = k_sill;
        count = (unsigned)(sizeof(k_sill) / sizeof(k_sill[0]));
    }
    const unsigned pick = pet_random(count);
    pet->from_x = pet->x;
    pet->from_y = pet->y;
    pet->to_x = spot[pick][0];
    pet->to_y = spot[pick][1];
    pet->facing = pet->to_x >= pet->x ? 1 : -1;
    pet->started = lv_tick_get();
    /* Anything more than a few pixels higher is a hop, not a walk. */
    pet->mode = (pet->from_y - pet->to_y) > 18 ? PET_HOP : PET_WALK;
}

static bool pet_busy(actor_id_t id)
{
    return s_pets[id].mode != PET_SETTLE;
}

static int pet_x(actor_id_t id)
{
    return (id == CAT || id == DOG || id == SLIME) ? s_pets[id].x : actors[id].x;
}

static int pet_y(actor_id_t id)
{
    return (id == CAT || id == DOG || id == SLIME) ? s_pets[id].y : actors[id].y;
}

static void pet_mirror(actor_t *actor, pet_t *pet)
{
    if (actor->object == NULL) return;
    if (pet->applied_facing == pet->facing) return;
    pet->applied_facing = pet->facing;
    lv_image_set_scale_x(actor->object, pet->facing < 0 ? -256 : 256);
}

static void animate_wander(actor_id_t id, actor_t *actor, const clip_t *clip)
{
    pet_t *pet = &s_pets[id];
    const unsigned frames = clip->frames ? clip->frames : 1u;
    const unsigned step = clip->frame_ms ? clip->frame_ms : 120u;
    const uint32_t elapsed = lv_tick_elaps(pet->started);
    unsigned frame = 0;
    int rise = 0;

    if (pet->mode == PET_SETTLE) {
        /* A one pixel rise every so often keeps them from looking switched off. */
        rise = (elapsed / 720u) % 2u == 0u ? 0 : 1;
        if (elapsed >= pet->wait_ms) pet_choose(id);
    } else if (pet->mode == PET_WALK) {
        const int dx = pet->to_x - pet->from_x;
        const int dy = pet->to_y - pet->from_y;
        const unsigned distance = (unsigned)(dx < 0 ? -dx : dx) + (unsigned)(dy < 0 ? -dy : dy);
        const unsigned duration = distance * 1000u / 52u;      /* about 52 px/s */
        frame = (elapsed / step) % frames;
        if (elapsed >= duration) {
            pet->x = pet->to_x;
            pet->y = pet->to_y;
            pet->mode = PET_SETTLE;
            pet->started = lv_tick_get();
            pet->wait_ms = 2400u + pet_random(3200u);
        } else {
            pet->x = pet->from_x + (int)((long)dx * (long)elapsed / (long)duration);
            pet->y = pet->from_y + (int)((long)dy * (long)elapsed / (long)duration);
        }
    } else {
        const uint32_t duration = 620u;
        if (elapsed >= duration) {
            pet->x = pet->to_x;
            pet->y = pet->to_y;
            pet->mode = PET_SETTLE;
            pet->started = lv_tick_get();
            pet->wait_ms = 2600u + pet_random(2600u);
        } else {
            const long t = (long)elapsed;
            const long span = (long)duration;
            pet->x = pet->from_x + (int)((long)(pet->to_x - pet->from_x) * t / span);
            /* a parabola reads as a hop and costs one multiply */
            rise = (int)(4 * 30 * t * (span - t) / (span * span));
            pet->y = pet->from_y + (int)((long)(pet->to_y - pet->from_y) * t / span);
        }
    }

    pet_mirror(actor, pet);
    pose(actor, clip, frame, pet->x, pet->y - rise);
}

static void animate_actor(actor_id_t id)
{
    actor_t *actor = &court.actor[id];
    if (actor->object == NULL) return;
    if ((id == CAT || id == DOG || id == SLIME) && !actor->reacting) {
        animate_wander(id, actor, &actor->idle);
        return;
    }
    uint32_t elapsed = lv_tick_elaps(actor->last_motion);
    const clip_t *clip = actor->reacting && actor->tap.pixels != NULL ? &actor->tap : &actor->idle;
    const bool has_tap_clip = clip == &actor->tap;
    const unsigned movement_ms = has_tap_clip ? clip->frames * clip->frame_ms :
                                 actor->reacting ? 610u : 1020u;
    int lift = 0;
    unsigned frame = 0;
    if (elapsed < movement_ms) {
        if (actor->reacting && !has_tap_clip && id != COUPLE) {
            const unsigned phase = elapsed <= 305 ? elapsed : 610 - elapsed;
            lift = (int)(phase * (id == SLIME ? 23u : 8u) / 305u);
        }
        if (actor->reacting || id == COUPLE || clip->frames > 1) {
            frame = (elapsed / clip->frame_ms) % clip->frames;
        } else if (!court.night && (id == CAT || id == DOG || id == SLIME)) {
            lift = elapsed > 240 && elapsed < 740 ? 1 : 0;
        }
    } else if (actor->reacting) {
        actor->reacting = false;
        actor->last_motion = lv_tick_get() - 1020u;
        clip = &actor->idle;
    } else if (elapsed >= actors[id].delay + (court.night ? 3100u : 0u)) {
        actor->last_motion = lv_tick_get();
    }
    pose(actor, clip, frame, pet_x(id), pet_y(id) - lift);
}


/* Three specks of pollen by day, three fireflies by night, plus the lamp's halo.
 * Each is a few pixels: the scene needed a pulse, not a second animation layer. */
static void build_ambience(void)
{
    court.wing_shadow = lv_obj_create(court.scene);
    lv_obj_remove_style_all(court.wing_shadow);
    lv_obj_remove_flag(court.wing_shadow, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(court.wing_shadow, 260, 120);
    lv_obj_set_style_radius(court.wing_shadow, 120, 0);
    lv_obj_set_style_bg_color(court.wing_shadow, lv_color_hex(0x2c2230), 0);
    lv_obj_set_style_bg_opa(court.wing_shadow, 0, 0);
    lv_obj_add_flag(court.wing_shadow, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_to_index(court.wing_shadow, 1);

    court.lantern_glow = lv_obj_create(court.scene);
    lv_obj_remove_style_all(court.lantern_glow);
    lv_obj_remove_flag(court.lantern_glow, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(court.lantern_glow, 676, 6);
    lv_obj_set_size(court.lantern_glow, 132, 132);
    lv_obj_set_style_radius(court.lantern_glow, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(court.lantern_glow, lv_color_hex(0xffd9a0), 0);
    lv_obj_set_style_bg_opa(court.lantern_glow, 20, 0);
    court.glow_opa = 20;
    court.glow_started = lv_tick_get();

    for (unsigned i = 0; i < 3; ++i) {
        court.pollen[i] = lv_obj_create(court.scene);
        lv_obj_remove_style_all(court.pollen[i]);
        lv_obj_remove_flag(court.pollen[i], LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(court.pollen[i], 5, 5);
        lv_obj_set_style_radius(court.pollen[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(court.pollen[i], lv_color_hex(0xfff2c8), 0);
        lv_obj_set_style_bg_opa(court.pollen[i], 120, 0);
        court.pollen_x[i] = 160 + (int)i * 268;
        court.pollen_y[i] = 120 + (int)i * 118;
        lv_obj_set_pos(court.pollen[i], court.pollen_x[i], court.pollen_y[i]);
    }
    court.pollen_started = lv_tick_get();
    court.pollen_ready = true;
}

static void animate_ambience(void)
{
    if (!court.pollen_ready) return;
    /* The halo breathes over ~5 s. Only the opacity changes, and only when the
     * rounded step actually moves, so this costs a few thousand pixels a second. */
    const uint32_t glow_phase = (lv_tick_elaps(court.glow_started) / 240u) % 21u;
    const int glow_step = glow_phase <= 10u ? (int)glow_phase : 20 - (int)glow_phase;
    const int glow = (court.night ? 26 : 12) + glow_step * (court.night ? 3 : 2);
    if (glow != court.glow_opa) {
        court.glow_opa = glow;
        lv_obj_set_style_bg_opa(court.lantern_glow, (lv_opa_t)glow, 0);
    }

    const uint32_t step = lv_tick_elaps(court.pollen_started) / 55u;
    for (unsigned i = 0; i < 3; ++i) {
        int x = court.pollen_x[i];
        int y = court.pollen_y[i];
        if (court.night) {
            /* Fireflies wander around a lamp-lit patch and blink. */
            const int phase = (int)((step + i * 37u) % 140u);
            x = 180 + (int)i * 250 + (int)((step / 9u + i * 33u) % 90u) - 45;
            y = 300 + (int)i * 74 + (int)((step / 13u + i * 21u) % 60u) - 30;
            if (phase == 0) lv_obj_set_style_bg_opa(court.pollen[i], 190, 0);
            else if (phase == 70) lv_obj_set_style_bg_opa(court.pollen[i], 30, 0);
        } else {
            x = (x + 1 + (int)(i % 2)) % (WIDTH + 40) - 20;
            y += 1;
            if (y > 512) y = 96 + (int)i * 40;
            if (step % 1u == 0u) { /* every tick is too often for opacity work */ }
        }
        if (x != court.pollen_x[i] || y != court.pollen_y[i]) {
            court.pollen_x[i] = x;
            court.pollen_y[i] = y;
            lv_obj_set_pos(court.pollen[i], x, y);
        }
    }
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
    lv_obj_move_to_index(court.heart, -1);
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
    animate_ambience();
    bool reacting = false;
    for (unsigned i = COUPLE; i < DRAGON; ++i) {
        animate_actor((actor_id_t)i);
        reacting |= court.actor[i].reacting || pet_busy((actor_id_t)i);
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
    motion_period(court.flying || court.heart_visible || reacting);
}

static bool in_box(lv_point_t at, int x, int y, int w, int h)
{
    return at.x >= x && at.x < x + w && at.y >= y && at.y < y + h;
}

static bool in_actor(lv_point_t at, actor_id_t id)
{
    const actor_t *actor = &court.actor[id];
    if (actor->object == NULL || actor->shown == NULL) return false;
    return in_box(at, actor->x - 8, actor->y - 8, (int)actor->shown->width + 16,
                  (int)actor->shown->height + 16);
}

static void react(actor_t *actor)
{
    if (!actor->reacting) {
        actor->reacting = true;
        actor->last_motion = lv_tick_get();
        motion_period(true);
    }
}

static void tap(lv_point_t at)
{
    if (in_box(at, 26, 14, 252, 216) || in_box(at, 0, 516, 156, 84)) {
        if (court.return_room != NULL) court.return_room();
        return;
    }
    if (in_box(at, 744, 21, 82, 121)) {
        set_light(!court.night);
        return;
    }
    if (!court.ready) return;
    if (in_box(at, 909, 183, 98, 166) || in_box(at, 904, 0, 120, 169)) {
        start_flight();
        return;
    }
    for (int i = SLIME; i >= COUPLE; --i) {
        if (in_actor(at, (actor_id_t)i)) {
            react(&court.actor[i]);
            return;
        }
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
    for (unsigned i = 0; i < 2; ++i) {
        if (court.backgrounds[i].data != NULL) lv_image_cache_drop(&court.backgrounds[i]);
    }
    for (unsigned i = 0; i < ACTORS; ++i) {
        actor_t *actor = &court.actor[i];
        if (actor->object != NULL) lv_image_set_src(actor->object, NULL);
        if (actor->picture.data != NULL) lv_image_cache_drop(&actor->picture);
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
    court.timer = lv_timer_create(tick, IDLE_TICK_MS, NULL);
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

bool lw_v51_courtyard_ready(void) { return court.ready; }
bool lw_v51_courtyard_is_night(void) { return court.night; }
bool lw_v51_courtyard_dragon_visible(void) { return court.flying; }
