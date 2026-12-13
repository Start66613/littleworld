/* Little World 5.1 living-room desktop. SPDX-License-Identifier: MIT */
#include "lw_v51_room.h"
#include "lw_lwfa.h"
#include "lw_v52_pet_habits.h"
#include "lw_v52_cat_life.h"
#include "lw_v6_runtime.h"
#include "lw_v52_cat_nap.inc"
#include "lw_v52_pet_shadow.h"
#include "lw_pixel_utils.h"
#include "lw_v52_resident_art.h"
#include "lw_v52_resident_book_art.h"
#include "lw_v51_window.h"
#include "lw_sfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lw_content.h"
#include "lw_pack.h"
#include "lw_v5.h"
#include "lw_v5_reminders_ui.h"
#include "lw_v51_ime.h"
#include "lw_v51_controls.h"
#include "lw_v51_gift.h"
#include "lw_v51_glass.h"
#include "lw_v51_motion.h"
#include "lw_v52_weather_art.h"
#include "lw_v52_scene_nav.h"
#include "lw_v52_effects.h"
#include "lw_v52_lighting.h"
#include "lw_v52_winter_blink.h"
#include "lw_weather.h"
#include "lw_v52_wardrobe.h"

#include "lw_path.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "lw_v52_room_actor_light.h"
#include "lw_v52_room_bed.h"

#ifdef ESP_PLATFORM
#include <sys/stat.h>
#endif

LV_FONT_DECLARE(lw_font_18);
LV_FONT_DECLARE(lw_font_device_18);
LV_FONT_DECLARE(lw_font_22);
LV_FONT_DECLARE(lw_font_88);

#ifndef ESP_PLATFORM
#ifndef LW_V51_PUBLIC_ROOM_ROOT
#define LW_V51_PUBLIC_ROOM_ROOT "dist/littleworld-v4-sd/littleworld"
#endif
#endif

enum {
    ROOM_W = 1024, ROOM_H = 600, ROOM_BYTES = ROOM_W * ROOM_H * 2,
    ROOM_HEADER_BYTES = 16, ROOM_FILE_BYTES = ROOM_HEADER_BYTES + ROOM_BYTES,
    PAIR_W = 320, PAIR_H = 320, PAIR_BYTES = PAIR_W * PAIR_H * 3,
    PAIR_ANCHOR_X = 516, PAIR_ANCHOR_Y = 368, PAIR_SOURCE_X = 160, PAIR_SOURCE_Y = 274,
    FRAME_X = 423, FRAME_Y = 63, FRAME_W = 87, FRAME_H = 75,
    TODO_X = 749, TODO_Y = 442, TODO_W = 257, TODO_ROW_H = 31, TODO_LIMIT = 3,
    DOCK_X = 268, DOCK_Y = 506, DOCK_W = 474, DOCK_H = 57, DOCK_ITEM_W = 77, DOCK_INSET = 6,
    DOCK_PREVIEW_TRAVEL = 66, DOCK_DRAG_DEADZONE = 8, DOCK_DRAG_COMMIT = 37,
    ROOM_MOTES = 3, ROOM_IDLE_TICK_MS = 25, ROOM_REACTION_TICK_MS = 16,
    MOTE_TICK_MS = 25, PAIR_CACHE_FRAMES = 8,
    REACTION_START_LIMIT_MS = 700, SCENE_POLL_MS = 100, SCENE_RETRY_MS = 3000, SCENE_REVEAL_MS = 1800,
    ROOM_WINTER_HEADER = 16, ROOM_WINTER_FRAMES = 8, ROOM_WINTER_POLL_MS = 100,
    ROOM_WINTER_PAYLOAD_MAX = 1280 * 1024, ROOM_WINTER_STREAM_FRAMES = 16,
    ROOM_WINTER_STREAM_MIN = 15,
    ROOM_WINTER_STREAM_MS = 125,
    ROOM_PET_CAP = 96 * 1024,
    ROOM_PET_POLL_MS = 85, ROOM_PET_TICK_MS = 48, ROOM_PET_DELAY_MS = 650
};

typedef enum { ROOM_DAY, ROOM_DUSK, ROOM_DARK, ROOM_VARIANTS } room_variant_t;

typedef struct {
    lv_image_dsc_t image;
    uint8_t *allocated;
#ifdef ESP_PLATFORM
    const uint8_t *pin;
    uint32_t requested_at;
    uint8_t requests;
    bool available;
#endif
    bool attempted;
} room_asset_t;

lw_cat_life_t lw_v52_cat_life;

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t image;
    const uint8_t *clip, *normal_pin, *normals;
    lw_pet_shadow_t shadow;
    uint8_t *lit;
    uint32_t created, polled, asked, normal_asked, updated;
    uint32_t file_length, offset;
    unsigned records, frames, width, height, anchor_x, anchor_y, frame_ms, attempts, normal_attempts;
    size_t frame_bytes, clip_bytes;
    int x, y, light_x, light_y;
    unsigned lit_frame, light_key;
    bool present, unavailable, normals_done;
} room_pet_t;

typedef struct {
    uint32_t asked;
    unsigned attempts, w, h, x, y, count;
    bool checked, unavailable;
} room_wardrobe_info_t;

typedef struct {
    lv_obj_t *object;
    lv_image_dsc_t frames[ROOM_WINTER_FRAMES];
    const uint8_t *pin;
    uint32_t polled, started, stream_at, stream_wait;
    unsigned w, h, x, y, frame, count, stream_slot;
    lw_outfit_t outfit;
    bool stream_pending;
    room_wardrobe_info_t candidate[2];
    room_winter_blink_t blink;
} room_winter_t;

static const char *const room_files[] = {"daily-room-day.lwr", "daily-room.lwr", "daily-room-night.lwr"};
static const char *const weekdays[] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};
static const char *const reaction_names[] = {
    "couple.wave", "couple.look", "couple.fistbump", "couple.lean",
};

static bool session_window_open;
static const uint8_t *embedded_room;
static size_t embedded_room_size;
static const uint8_t *embedded_pair;
static size_t embedded_pair_size;
#ifndef ESP_PLATFORM
static const char *fallback_root = LW_V51_PUBLIC_ROOM_ROOT;
#else
static const char *fallback_root;
#endif

static struct {
    char root[LW_PACK_PATH_BYTES];
    bool configured, pack_ready;
    room_asset_t scenes[ROOM_VARIANTS];
    lv_image_dsc_t default_room, default_pair;
    lw_file_cache_t *pair_cache;
    lw_file_cache_t *scene_cache;
    const lw_clip_t *idle_clip;
    const lw_clip_t *reactions[sizeof(reaction_names) / sizeof(reaction_names[0])];
    lw_clip_t wave, lean;
    unsigned reaction_count;
} assets;

/* Lives across room/courtyard mounts; advances only while the pack is shown. */
static lw_resident_room_motion_t resident_motion;
static bool resident_initialized;
static uint32_t resident_decision_sequence;
static bool resident_decision_enabled[LW_RESIDENT_COUNT];
static unsigned resident_decision_context;
static bool book_visit_used;
static struct {
    lw_v51_room_event_t item[4];
    uint8_t head, count;
} room_events;

bool lw_v51_room_event_poll(lw_v51_room_event_t *out)
{
    if (!out || !room_events.count) return false;
    *out = room_events.item[room_events.head];
    room_events.head = (room_events.head + 1u) % 4u;
    --room_events.count;
    return true;
}

static void room_book_completed(void)
{
    if (room_events.count == 4u) {
        room_events.head = (room_events.head + 1u) % 4u;
        --room_events.count;
    }
    room_events.item[(room_events.head + room_events.count++) % 4u] = (lw_v51_room_event_t){
        LW_BOOK_ACTOR, LW_V51_ROOM_EVENT_READ_AND_RETURN, LW_V51_ROOM_OBJECT_BOOKSHELF
    };
}
static struct {
    lv_obj_t *container, *background, *photo, *date, *next, *fallback_time;
    lv_obj_t *pair_image, *breathing_pair, *todo, *todo_heading, *add, *empty, *dock, *dock_handle, *control_handle;
    lv_obj_t *rows[TODO_LIMIT], *tick[TODO_LIMIT], *titles[TODO_LIMIT], *at[TODO_LIMIT];
    lv_image_dsc_t thumbnail;
    uint16_t *thumbnail_pixels;
    lv_timer_t *motion;
    lw_sprite_t *pair;
    lv_obj_t *proxy[LW_V51_ROOM_DIARY + 1];
    lv_obj_t *courtyard_entry;
    /* A few motes drifting through the window light. Three 3 px dots cost a
     * handful of dirty pixels per tick, but they are what tells the eye the
     * room is alive even when the two of them are sitting still. */
    lv_obj_t *mote[ROOM_MOTES];
    int16_t mote_x[ROOM_MOTES];
    int8_t mote_dx[ROOM_MOTES];
    void (*action)(lw_v51_room_action_t);
    lw_v5_reminder_room_row_t todos[TODO_LIMIT];
    unsigned todo_count;
    char painted[6];
    lv_point_t pressed_at;
    uint32_t pose_elapsed, pose_updated, pose_requested, dock_opened, mote_updated, scene_polled;
    const lv_image_dsc_t *scene_image;
    uint8_t mote_index;
    int8_t breathing_offset;
    uint32_t pair_holds;
    room_pet_t pet;
    room_bed_t bed;
    room_winter_t winter;
    room_actor_light_t pair_light, eye_light[2], resident_light[LW_RESIDENT_COUNT];
    lv_obj_t *resident_object[LW_RESIDENT_COUNT];
    lv_image_dsc_t resident_image[LW_RESIDENT_COUNT][2];
    lw_resident_art_t resident_art;
    const uint8_t *resident_pin;
    unsigned resident_attempts;
    uint32_t resident_asked, resident_updated;
    uint8_t resident_slot[LW_RESIDENT_COUNT];
    bool resident_bad, resident_shown, resident_occluded;
    struct {
        lv_obj_t *prop;
        lv_image_dsc_t prop_image;
        lw_resident_book_art_t art;
        lw_book_interaction_t act;
        const uint8_t *pin;
        unsigned attempts;
        uint32_t asked, elapsed;
        bool bad, painted;
    } book;
    room_actor_contact_t seat_contact;
    room_variant_t variant, target_variant;
    lv_obj_t *scene_cover;
    uint32_t scene_wait_started;
    bool scene_waiting, target_snow, weather_procedural;
    lw_env_art_t weather;            /* requested by the shared model */
    lw_env_art_t visible_weather;    /* committed to the background object */
    uint32_t suspended_at, motion_clock_offset;
    lw_v51_glass_style_t glass_style;
    const lw_clip_t *active_clip, *target_clip;
    unsigned next_reaction;
    bool phase_set, tracking, glass, dock_open, using_full_scene, motion_suspended, pause;
    bool dock_dragging, dock_drag_candidate, dock_drag_from_open;
    uint32_t dock_sample_at;
    int dock_sample_y, dock_velocity;
    bool scene_pending, weather_pending, lamp_warm;
    lw_v51_window_t window;
} room;

static bool valid_room(const uint8_t header[16])
{
    return memcmp(header, "LWSR0001", 8) == 0 &&
           header[8] + header[9] * 256u == ROOM_W &&
           header[10] + header[11] * 256u == ROOM_H;
}

#ifndef ESP_PLATFORM
static bool read_room(const char *root, const char *name, room_asset_t *asset)
{
    char path[LW_PACK_PATH_BYTES + 32];
    if (root == NULL || !lw_path_join(path, sizeof(path), root, name)) return false;
    FILE *file = fopen(path, "rb");
    if (file == NULL) return false;
    uint8_t header[16];
    bool valid = fread(header, 1, sizeof(header), file) == sizeof(header) &&
                 valid_room(header) && fseek(file, 0, SEEK_END) == 0 &&
                 ftell(file) == (long)(sizeof(header) + ROOM_BYTES) &&
                 fseek(file, sizeof(header), SEEK_SET) == 0;
    uint8_t *pixels = valid ? lw_pixel_alloc(ROOM_BYTES) : NULL;
    valid = pixels != NULL && fread(pixels, 1, ROOM_BYTES, file) == ROOM_BYTES && !ferror(file);
    fclose(file);
    if (!valid) {
        free(pixels);
        return false;
    }
    asset->allocated = pixels;
    asset->image = lw_pixel_rgb565_image(pixels, ROOM_W, ROOM_H, false);
    return true;
}

static const lv_image_dsc_t *find_room(room_variant_t variant)
{
    room_asset_t *asset = &assets.scenes[variant];
    if (!asset->attempted) {
        asset->attempted = true;
        if (!read_room(assets.root, room_files[variant], asset)) {
            (void)read_room(fallback_root, room_files[variant], asset);
        }
    }
    return asset->image.data != NULL ? &asset->image : NULL;
}

#else
/* Only the worker reads room pixels. Keep the embedded/tinted room on screen
 * across a cold card read, validate the completed file, then publish it. */
static const lv_image_dsc_t *find_room(room_variant_t variant)
{
    room_asset_t *asset = &assets.scenes[variant];
    if (asset->image.data != NULL) return &asset->image;
    if (assets.scene_cache == NULL) return NULL;

    const char *name = room_files[variant];
    if (!asset->attempted) {
        char path[LW_PACK_PATH_BYTES + 32];
        struct stat info;
        asset->attempted = true;
        asset->available = lw_path_join(path, sizeof(path), assets.root, name) &&
                           stat(path, &info) == 0 && S_ISREG(info.st_mode) &&
                           info.st_size == ROOM_FILE_BYTES;
    }
    if (!asset->available) return NULL;
    const uint8_t *file = lw_file_cache_borrow_ready(assets.scene_cache, name, 0, ROOM_FILE_BYTES);
    if (file != NULL) {
        if (valid_room(file)) {
            asset->pin = file;
            asset->image = lw_pixel_rgb565_image(file + ROOM_HEADER_BYTES, ROOM_W, ROOM_H, false);
            return &asset->image;
        }
        lw_file_cache_unborrow(assets.scene_cache, file);
        asset->available = false;
        return NULL;
    }
    if (asset->requests == 0 || lv_tick_elaps(asset->requested_at) >= SCENE_RETRY_MS) {
        if (asset->requests >= 2) {
            asset->available = false;
        } else if (lw_file_cache_prefetch(assets.scene_cache, name, 0, ROOM_FILE_BYTES)) {
            asset->requested_at = lv_tick_get();
            ++asset->requests;
        }
    }
    return NULL;
}
static void release_scene(const lv_image_dsc_t *scene)
{
    if (scene == NULL) return;
    for (unsigned i = 0; i < ROOM_VARIANTS; ++i) {
        room_asset_t *asset = &assets.scenes[i];
        if (scene != &asset->image || asset->pin == NULL) continue;
        /* Detach the image before releasing the pin. The data may survive
         * a quick revisit, but the animating pair can reclaim that memory. */
        lv_image_cache_drop(&asset->image);
        lw_file_cache_unborrow(assets.scene_cache, asset->pin);
        asset->image = (lv_image_dsc_t){0};
        asset->pin = NULL;
        asset->requests = 0;
        break;
    }
}
#endif

static const lw_clip_t *pair_clip(const char *name, const lw_pack_t *pack)
{
    for (unsigned i = 0; i < pack->named_count; ++i) {
        if (strcmp(name, pack->named[i].name) == 0) return &pack->named[i].clip;
    }
    return NULL;
}

static const lw_clip_t *time_reaction(const char *name, const lw_clip_t *source)
{
    static const uint16_t wave_source_ms[] = {
        100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
    };
    static const uint16_t lean_source_ms[] = {
        102, 101, 102, 101, 102, 101, 102, 101, 102, 102, 101, 102, 101, 102, 101, 102,
    };
    /* The shipped wave reads as a shrug while both forearms are stretched
     * outward. Keep the lift, the small gesture by their faces, and the return. */
    static const uint16_t wave_frames[] = {0, 2, 3, 4, 5, 6, 10, 11, 12, 13, 14, 15};
    static const uint16_t wave_ms[] = {65, 85, 90, 90, 100, 105, 105, 120, 95, 90, 80, 130};
    /* Frame 6 is the settled cheek-to-temple contact. Keep the approach and
     * release around it, including the blink and the easing back to neutral. */
    static const uint16_t lean_ms[] = {
        70, 85, 101, 110, 125, 170, 1820, 145, 110, 125, 115, 120, 75, 40, 30, 30,
    };
    _Static_assert(sizeof(wave_frames) == sizeof(wave_ms), "one delay per wave frame");
    _Static_assert(sizeof(lean_source_ms) == sizeof(lean_ms), "one delay per lean frame");

    /* Match the reviewed clips' source timing so alternate card packs can
     * continue using their own choreography. The LWPX loader uses sequential
     * source indices for every clip. */
    if (source->count != sizeof(wave_source_ms) / sizeof(wave_source_ms[0]) || source->loop) return source;
    if (strcmp(name, "couple.wave") == 0 &&
        memcmp(source->duration_ms, wave_source_ms, sizeof(wave_source_ms)) == 0) {
        assets.wave = (lw_clip_t){
            source->asset_id, wave_frames, wave_ms, sizeof(wave_frames) / sizeof(wave_frames[0]), false,
        };
        return &assets.wave;
    }
    if (strcmp(name, "couple.lean") == 0 &&
        memcmp(source->duration_ms, lean_source_ms, sizeof(lean_source_ms)) == 0) {
        assets.lean = *source;
        assets.lean.duration_ms = lean_ms;
        return &assets.lean;
    }
    return source;
}

static bool open_pair_pack(const char *root, const char *name)
{
    if (root == NULL || root[0] == '\0') return false;
    lw_pack_t pack;
    lw_file_cache_t *cache = assets.scene_cache;
    if (cache == NULL || strcmp(root, assets.root) != 0) {
        cache = lw_file_cache_open(root, PAIR_BYTES * PAIR_CACHE_FRAMES);
    }
#ifdef ESP_PLATFORM
    if (cache == NULL) return false;
#endif
    if (lw_pack_registry_add(root, name, "v51", cache, &pack) == LW_PACK_OK) {
        const lw_clip_t *idle = pair_clip("couple.seated", &pack);
        if (idle != NULL && lw_pack_registry_register(PAIR_BYTES * 3u)) {
            assets.pair_cache = cache;
            assets.idle_clip = idle;
#ifdef ESP_PLATFORM
            (void)lw_pack_clip_read_ahead_only(idle);
#endif
            for (unsigned i = 0; i < sizeof(reaction_names) / sizeof(reaction_names[0]); ++i) {
                const lw_clip_t *clip = pair_clip(reaction_names[i], &pack);
                if (clip == NULL) continue;
#ifdef ESP_PLATFORM
                (void)lw_pack_clip_read_ahead_only(clip);
#endif
                assets.reactions[assets.reaction_count++] = time_reaction(reaction_names[i], clip);
            }
            return true;
        }
        (void)lw_pack_registry_reset();
    }
    if (cache != NULL && cache != assets.scene_cache) lw_file_cache_close(cache);
    return false;
}

static void configure_assets(const char *root)
{
    if (assets.configured) return;
    assets.configured = true;
    if (root != NULL && strlen(root) < sizeof(assets.root)) {
        memcpy(assets.root, root, strlen(root) + 1);
    }
    if (embedded_room != NULL && embedded_room_size == ROOM_FILE_BYTES && valid_room(embedded_room)) {
        assets.default_room = lw_pixel_rgb565_image(embedded_room + ROOM_HEADER_BYTES, ROOM_W, ROOM_H, false);
    }
#ifdef ESP_PLATFORM
    assets.scene_cache = lw_file_cache_open(assets.root,
        ROOM_VARIANTS * (size_t)ROOM_FILE_BYTES + PAIR_CACHE_FRAMES * (size_t)PAIR_BYTES);
#endif
    if (embedded_pair != NULL && embedded_pair_size == PAIR_BYTES) {
        assets.default_pair = lw_pixel_rgb565_image(embedded_pair, PAIR_W, PAIR_H, true);
    }
    if (lw_pack_registry_reset()) {
        assets.pack_ready = open_pair_pack(assets.root, "daily.lwp") ||
                            open_pair_pack(assets.root, "polish.lwp") ||
                            open_pair_pack(fallback_root, "daily.lwp");
    }
}

static lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h,
                       uint32_t color, lv_opa_t opacity, int radius)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, w, h);
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, opacity, 0);
    lv_obj_set_style_radius(object, radius, 0);
    return object;
}

static lv_obj_t *text(lv_obj_t *parent, const char *value, const lv_font_t *font,
                      int x, int y, unsigned width, uint32_t color)
{
    lv_obj_t *object = lv_label_create(parent);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_width(object, width);
    lv_obj_set_style_text_font(object, font, 0);
    lv_obj_set_style_text_color(object, lv_color_hex(color), 0);
    lv_obj_set_height(object, lv_font_get_line_height(font));
    lv_label_set_long_mode(object, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text(object, value);
    return object;
}

static void label_text(lv_obj_t *object, const char *value)
{
    if (strcmp(lv_label_get_text(object), value) != 0) lv_label_set_text(object, value);
}

static lv_obj_t *image(lv_obj_t *parent, int x, int y, const lv_image_dsc_t *descriptor)
{
    lv_obj_t *object = lv_image_create(parent);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(object, x, y);
    lv_image_set_antialias(object, false);
    if (descriptor != NULL) lv_image_set_src(object, descriptor);
    return object;
}

static void visible(lv_obj_t *object, bool show)
{
    if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN) == !show) return;
    if (show) lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}

static void set_text_color(lv_obj_t *object, uint32_t color)
{
    lv_obj_set_style_text_color(object, lv_color_hex(color), 0);
}

#include "lw_v51_wall_clock.inc"

static void draw_envelope(void)
{
    lv_obj_t *paper = panel(room.container, 173, 293, 38, 12, 0xf5cf9d, LV_OPA_COVER, 1);
    lv_obj_set_style_border_width(paper, 1, 0);
    lv_obj_set_style_border_color(paper, lv_color_hex(0x9d6547), 0);
    static const lv_point_precise_t segments[] = {{0, 0}, {17, 6}, {34, 0}};
    lv_obj_t *fold = lv_line_create(paper);
    lv_obj_remove_flag(fold, LV_OBJ_FLAG_CLICKABLE);
    lv_line_set_points(fold, segments, 3);
    lv_obj_set_pos(fold, 1, 1);
    lv_obj_set_style_line_width(fold, 1, 0);
    lv_obj_set_style_line_color(fold, lv_color_hex(0xab7657), 0);
    panel(paper, 16, 5, 5, 4, 0xb86868, LV_OPA_COVER, 2);
}

static void build_todo(void)
{
    room.todo = panel(room.container, TODO_X, TODO_Y, TODO_W, 44, 0x252e3b, LV_OPA_80, 12);
    lv_obj_set_style_border_width(room.todo, 1, 0);
    lv_obj_set_style_border_color(room.todo, lv_color_hex(0xffe0c5), 0);
    lv_obj_set_style_border_opa(room.todo, LV_OPA_40, 0);
    room.todo_heading = text(room.todo, "待办", &lw_font_18, 11, 6, 85, 0xffe5ce);
    room.add = text(room.todo, "+", &lw_font_22, TODO_W - 38, 3, 28, 0xffe5ce);
    lv_obj_set_style_text_align(room.add, LV_TEXT_ALIGN_CENTER, 0);
    room.empty = text(room.todo, "暂无待办", &lw_font_18, 86, 6, 118, 0xffe5ce);
    for (unsigned i = 0; i < TODO_LIMIT; ++i) {
        room.rows[i] = panel(room.todo, 8, 34 + (int)i * TODO_ROW_H,
                             TODO_W - 16, TODO_ROW_H - 3, 0x526473, LV_OPA_40, 5);
        room.tick[i] = panel(room.rows[i], 5, 6, 15, 15, 0xfce2c3, LV_OPA_TRANSP, 4);
        lv_obj_set_style_border_width(room.tick[i], 1, 0);
        lv_obj_set_style_border_color(room.tick[i], lv_color_hex(0xfce2c3), 0);
        room.titles[i] = text(room.rows[i], "", lw_v5_body_font(), 29, 0, 150, 0xfff1db);
        room.at[i] = text(room.rows[i], "", &lw_font_18, 153, 3, 81, 0xffdc9d);
        lv_obj_set_style_text_align(room.at[i], LV_TEXT_ALIGN_RIGHT, 0);
        visible(room.rows[i], false);
    }
}

static void update_todo(void)
{
    lw_v5_reminder_room_row_t next[TODO_LIMIT] = {0};
    unsigned count = lw_v5_reminders_room(next, TODO_LIMIT);
    if (count == room.todo_count && memcmp(room.todos, next, sizeof(next)) == 0) return;
    memcpy(room.todos, next, sizeof(next));
    room.todo_count = count;
    lv_obj_set_height(room.todo, count == 0 ? 35 : 39 + count * TODO_ROW_H);
    lv_obj_set_y(room.todo, count == 0 ? 542 : TODO_Y + (TODO_LIMIT - count) * TODO_ROW_H);
    visible(room.empty, count == 0);
    for (unsigned i = 0; i < TODO_LIMIT; ++i) {
        visible(room.rows[i], i < count);
        if (i < count) {
            if (strcmp(lv_label_get_text(room.titles[i]), next[i].title) != 0) {
                lv_obj_set_style_text_font(room.titles[i], lw_v51_ime_display_font(next[i].title), 0);
            }
            room_reminder_measure(i, next[i].time);
            label_text(room.titles[i], next[i].title);
            label_text(room.at[i], next[i].time);
        }
    }
}

static const struct {
    const char *label;
    lw_v51_room_action_t action;
} dock_items[] = {
    {"相册", LW_V51_ROOM_ALBUM}, {"日记", LW_V51_ROOM_DIARY},
    {"回忆录", LW_V51_ROOM_MEMOIR}, {"情书", LW_V51_ROOM_LETTER},
    {"待办", LW_V51_ROOM_REMINDERS}, {"设置", LW_V51_ROOM_SETTINGS},
};

#define DOCK_COUNT (sizeof(dock_items) / sizeof(dock_items[0]))
_Static_assert(DOCK_INSET * 2 + DOCK_COUNT * DOCK_ITEM_W == DOCK_W, "room dock cells must fit");

static void build_dock(void)
{
    room.dock_handle = panel(room.container, 483, 585, 58, 3, 0x50352b, LV_OPA_80, 2);
    room.control_handle = panel(room.container, 956, 10, 44, 3, 0x583b32, LV_OPA_70, 2);
    room.dock = panel(room.container, DOCK_X, DOCK_Y, DOCK_W, DOCK_H, 0x2f2230, LV_OPA_80, 18);
    lv_obj_set_style_border_width(room.dock, 1, 0);
    lv_obj_set_style_border_color(room.dock, lv_color_hex(0xffe6d9), 0);
    lv_obj_set_style_border_opa(room.dock, LV_OPA_50, 0);
    for (unsigned i = 0; i < DOCK_COUNT; ++i) {
        const int x = DOCK_INSET + (int)i * DOCK_ITEM_W;
        const bool diary = dock_items[i].action == LW_V51_ROOM_DIARY;
        const int icon_space = diary ? 16 : 0;
        lv_obj_t *entry = text(room.dock, dock_items[i].label,
                               diary ? &lw_font_device_18 : &lw_font_18,
                               x + icon_space, 15, DOCK_ITEM_W - icon_space, 0xfff1de);
        lv_obj_set_style_text_align(entry, LV_TEXT_ALIGN_CENTER, 0);
        if (diary) {
            lv_obj_t *book = panel(room.dock, x + 9, 18, 13, 16, 0x92707b, LV_OPA_30, 3);
            lv_obj_set_style_border_width(book, 1, 0);
            lv_obj_set_style_border_color(book, lv_color_hex(0xffd3b3), 0);
            panel(book, 3, 4, 6, 1, 0xffd3b3, LV_OPA_80, 0);
            panel(book, 3, 8, 6, 1, 0xffd3b3, LV_OPA_60, 0);
        }
        if (i > 0) panel(room.dock, x, 16, 1, 23, 0xffd3b3, LV_OPA_30, 0);
    }
    visible(room.dock, false);
}

static void dispatch(lw_v51_room_action_t action)
{
    if (room.action != NULL) room.action(action);
}

static void open_courtyard(lv_event_t *event)
{
    (void)event;
    if (room.dock_open) lw_v51_room_set_dock(false);
    dispatch(LW_V51_ROOM_COURTYARD);
}

static bool inside(lv_point_t point, int x, int y, int w, int h)
{
    return point.x >= x && point.x < x + w && point.y >= y && point.y < y + h;
}

static void request_pose(const lw_clip_t *clip);
static void breathe_pair(void);

static bool room_resident_can_react(void);
static bool room_book_tap(lv_point_t at);
static void room_resident_cancel_decisions(void);
static void let_pair_react(void)
{
    if (!room.winter.pin && room_resident_can_react() && room.pair != NULL && assets.reaction_count != 0 &&
        room.target_clip == assets.idle_clip &&
        (room.active_clip == NULL || room.active_clip == assets.idle_clip)) {
        request_pose(assets.reactions[room.next_reaction]);
    }
    dispatch(LW_V51_ROOM_TOUCH);
}

static void tap_at(lv_point_t at)
{
    if (room.dock_open) {
        lw_v51_room_set_dock(false);
        if (inside(at, DOCK_X + DOCK_INSET, DOCK_Y, DOCK_COUNT * DOCK_ITEM_W, DOCK_H)) {
            dispatch(dock_items[(at.x - DOCK_X - DOCK_INSET) / DOCK_ITEM_W].action);
        }
        return;
    }
    if (inside(at, 932, 0, 90, 44)) {
        dispatch(LW_V51_ROOM_CONTROL);
        return;
    }
    if (inside(at, 462, 565, 100, 35)) {
        lw_v51_room_set_dock(true);
        return;
    }
    if (room.todo != NULL) {
        const int top = lv_obj_get_y(room.todo);
        const int height = lv_obj_get_height(room.todo);
        if (inside(at, TODO_X, top, TODO_W, height)) {
            if (at.y - top < 34 && at.x >= TODO_X + TODO_W - 47) {
                lw_v5_reminders_open_new();
            } else if (at.y - top >= 34 && at.x < TODO_X + 35 && room.todo_count) {
                unsigned row = (unsigned)(at.y - top - 34) / TODO_ROW_H;
                if (row < room.todo_count && lw_v5_reminders_room_complete(room.todos[row].id)) update_todo();
            } else {
                dispatch(LW_V51_ROOM_REMINDERS);
            }
            return;
        }
    }
    if (inside(at, 76, 20, 145, 198)) {
        lw_win_toggle(&room.window, lv_tick_get());
        session_window_open = room.window.target;
        lw_sfx_play("click");
        return;
    }
    if (lw_v6_hall_tap(at.x,at.y)) return;
    if (room_book_tap(at)) return;
    /* The wall thumbnail is decoration, not a hidden second album entry. */
    if (inside(at, FRAME_X, FRAME_Y, FRAME_W, FRAME_H) || inside(at, 401, 126, 130, 30))
        return;
    if (inside(at, 969, 61, 51, 78)) {
        dispatch(LW_V51_ROOM_ALBUM);
    } else if (inside(at, 745, 108, 94, 254)) {
        dispatch(LW_V51_ROOM_NIGHT);
    } else if (inside(at, 160, 258, 103, 104)) {
        dispatch(LW_V51_ROOM_LETTER);
    } else if (inside(at, 849, 140, 165, 228)) {
        dispatch(LW_V51_ROOM_MEMOIR);
    } else if (inside(at, 400, 156, 230, 234)) {
        let_pair_react();
    } else if (inside(at, LW_V51_CLOCK_X, 0, LW_V51_CLOCK_W, 158)) {
        dispatch(LW_V51_ROOM_CLOCK);
    }
}

static void settle_dock(bool show, int32_t travel)
{
    room.dock_open = show;
    if (show) room_resident_cancel_decisions();
    if (show) room.dock_opened = lv_tick_get();
    lw_v51_motion_strip(room.dock, show, travel);
}

static void track_dock(lv_point_t point)
{
    if (!room.tracking || !room.dock_drag_candidate) return;
    const int dx = point.x - room.pressed_at.x;
    const int dy = point.y - room.pressed_at.y;
    if (point.y != room.dock_sample_y) {
        const uint32_t now = lv_tick_get();
        const uint32_t elapsed = now - room.dock_sample_at;
        if (elapsed != 0) {
            room.dock_velocity = elapsed <= 85 ?
                (point.y - room.dock_sample_y) * 1000 / (int)elapsed : 0;
            room.dock_sample_at = now;
            room.dock_sample_y = point.y;
        }
    }
    if (!room.dock_dragging) {
        if (abs(dx) > 14 && abs(dx) > abs(dy) + 4) {
            room.dock_drag_candidate = false;
            return;
        }
        const int intent = room.dock_drag_from_open ? dy : -dy;
        if (intent < DOCK_DRAG_DEADZONE || intent <= abs(dx)) return;
        room.dock_dragging = true;
    }
    /* Follow pixels, not time. Reversing the finger retracts the preview;
     * the dock doesn't receive taps until the gesture settles. */
    int offset = room.dock_drag_from_open ? dy : DOCK_PREVIEW_TRAVEL + dy;
    if (offset < 0) offset = 0;
    if (offset > DOCK_PREVIEW_TRAVEL) offset = DOCK_PREVIEW_TRAVEL;
    lw_v51_motion_strip_track(room.dock, offset);
}

static void input(lv_event_t *event)
{
    lv_point_t point;
    lv_indev_t *device = lv_indev_active();
    if (device == NULL) return;
    lv_indev_get_point(device, &point);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        room.pressed_at = point;
        room.tracking = true;
        room.dock_dragging = false;
        room.dock_drag_from_open = room.dock_open;
        room.dock_sample_at = lv_tick_get();
        room.dock_sample_y = point.y;
        room.dock_velocity = 0;
        room.dock_drag_candidate = point.y >= 552 ||
            (room.dock_open && inside(point, DOCK_X, DOCK_Y, DOCK_W, DOCK_H));
        break;
    case LV_EVENT_PRESSING:
        track_dock(point);
        break;
    case LV_EVENT_PRESS_LOST:
        room.tracking = false;
        if (room.dock_dragging) settle_dock(room.dock_drag_from_open, DOCK_PREVIEW_TRAVEL);
        room.dock_dragging = room.dock_drag_candidate = false;
        break;
    case LV_EVENT_RELEASED: {
        if (!room.tracking) break;
        track_dock(point);
        room.tracking = false;
        const int dx = point.x - room.pressed_at.x;
        const int dy = point.y - room.pressed_at.y;
        if (room.dock_dragging) {
            /* Project only fresh motion; a held finger does not fling.
             * Limit the projection to less than the commit distance, so
             * changing one's mind near the origin still cancels the gesture. */
            int coast = lv_tick_elaps(room.dock_sample_at) <= 85 ? room.dock_velocity * 85 / 1000 : 0;
            if (coast > 26) coast = 26;
            if (coast < -26) coast = -26;
            const int projected = dy + coast;
            const bool show = room.dock_drag_from_open ?
                projected < DOCK_DRAG_COMMIT : projected <= -DOCK_DRAG_COMMIT;
            room.dock_dragging = room.dock_drag_candidate = false;
            settle_dock(show, DOCK_PREVIEW_TRAVEL);
        } else if ((room.pressed_at.x > 872 && room.pressed_at.y < 38 && dy > 48 && dy > abs(dx)) ||
                   (room.pressed_at.x >= 994 && dx < -48 && -dx > abs(dy))) {
            lw_v51_room_set_dock(false);
            dispatch(LW_V51_ROOM_CONTROL);
        } else if (abs(dx) < 18 && abs(dy) < 18) {
            tap_at(room.pressed_at);
        }
        break;
    }
    default: break;
    }
}

static room_variant_t variant_for(const lw_ui_clock_t *clock, bool night)
{
    if (night) return ROOM_DARK;
    if (clock == NULL || !clock->trusted) return ROOM_DAY;
    if (clock->phase >= LW_DAY_PHASE_NIGHT) return ROOM_DARK;
    if (clock->phase == LW_DAY_PHASE_DUSK) return ROOM_DUSK;
    return ROOM_DAY;
}

static void advance_reaction(void)
{
    if (++room.next_reaction == assets.reaction_count) room.next_reaction = 0;
}

static void paint_pose(void)
{
    if (room.winter.pin || room.pair == NULL || room.active_clip == room.target_clip) return;
    if (!lw_sprite_play(room.pair, room.target_clip)) {
        ++room.pair_holds;
        return;
    }
    room.active_clip = room.target_clip;
    breathe_pair();
    if (room.active_clip != assets.idle_clip) {
        advance_reaction();
    } else if (assets.reaction_count != 0) {
        /* Give the SD worker the next opening pose while the pair is idle.
         * A tap can then start without waiting for a cold frame read. */
        (void)lw_sprite_prefetch_head(assets.reactions[room.next_reaction]);
    }
    room.pose_elapsed = 0;
    room.pose_updated = lv_tick_get();
    if (room.pair_image != NULL) visible(room.pair_image, false);
}

static void request_pose(const lw_clip_t *clip)
{
    room.target_clip = clip;
    room.pose_requested = lv_tick_get();
    /* Poll ready reaction frames near display cadence. Idle art and motes
     * retain their own slower timing and do not drive extra redraws. */
    if (room.motion != NULL) {
        lv_timer_set_period(room.motion, clip == assets.idle_clip ? ROOM_IDLE_TICK_MS : ROOM_REACTION_TICK_MS);
    }
    paint_pose();
}

static void room_scene_cover(bool show)
{
    if (show && !room.scene_cover) {
        room.scene_cover = panel(room.container, 0, 0, ROOM_W, ROOM_H, 0x3d3030, LV_OPA_COVER, 0);
        lv_obj_add_flag(room.scene_cover, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t *label = text(room.scene_cover, "正在返回客厅", &lw_font_22, 0, 0, ROOM_W, 0xffead2);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(label);
    }
    if (show && lv_obj_has_flag(room.scene_cover, LV_OBJ_FLAG_HIDDEN))
        lv_obj_move_to_index(room.scene_cover, -1);
    if (room.scene_cover) visible(room.scene_cover, show);
}

static void paint_scene(room_variant_t variant)
{
    const bool revised_phase = !room.phase_set || room.variant != variant;
    const lw_env_state_t *env = lw_v52_environment();
    const lw_env_art_t weather = env != NULL ? env->art : LW_ENV_ART_CLEAR;
    if (!revised_phase && !room.scene_pending && room.weather == weather &&
        weather == LW_ENV_ART_CLEAR) return;
    const bool snow = env && env->sky == LW_ENV_SKY_SNOW;
    if (room.target_variant != variant || room.weather != weather || room.target_snow != snow) {
        room.scene_waiting = false;
        room.weather_procedural = false;
    }
    room.target_snow = snow;
    room.target_variant = variant;
    room.weather = weather;

    /* Keep an already painted room until a matching replacement is ready.
     * On a fresh mount an opaque cover avoids a one-frame sunny flash. */
    const lv_image_dsc_t *weather_scene = snow ?
        lw_v52_weather_art_snow(false, variant == ROOM_DARK, &room.weather_pending) :
        lw_v52_weather_art_room(weather, variant == ROOM_DARK, &room.weather_pending);
    const lv_image_dsc_t *scene = weather_scene != NULL ? weather_scene : find_room(variant);
    const bool exact = scene != NULL;
#ifdef ESP_PLATFORM
    room.scene_pending = !exact && assets.scenes[variant].available;
    if (!exact && variant != ROOM_DAY && assets.scenes[ROOM_DAY].attempted) {
        scene = find_room(ROOM_DAY);
        room.scene_pending |= scene == NULL && assets.scenes[ROOM_DAY].available;
    }
#else
    if (scene == NULL && assets.scenes[ROOM_DAY].image.data != NULL) scene = &assets.scenes[ROOM_DAY].image;
#endif
    if (scene == NULL && assets.default_room.data != NULL) scene = &assets.default_room;
#ifndef ESP_PLATFORM
    if (scene == NULL && variant != ROOM_DAY) scene = find_room(ROOM_DAY);
    room.scene_pending = false;
#endif
    if (room.weather_pending || room.scene_pending) {
        if (!room.scene_waiting) {
            room.scene_waiting = true;
            room.scene_wait_started = lv_tick_get();
        }
        if (lv_tick_elaps(room.scene_wait_started) < SCENE_REVEAL_MS) {
            room_scene_cover(room.scene_image == NULL);
            return;
        }
    } else {
        room.scene_waiting = false;
    }
    room_scene_cover(false);
    if (weather_scene) room.weather_procedural = false;
    else if (room.weather_pending) room.weather_procedural = true;
    const lw_env_art_t presented_weather = weather_scene || room.weather_procedural ? weather : LW_ENV_ART_CLEAR;
    if (!revised_phase && room.scene_image == scene && room.visible_weather == presented_weather) return;
    room.phase_set = true;
    room.variant = variant;
    if (revised_phase || room.scene_image != scene) room.painted[0] = '\0';
    const lv_image_dsc_t *previous = room.scene_image;
    room.scene_image = scene;
    room.window.background = scene;
    room.window.dirty = true;
    room.visible_weather = presented_weather;
    room.using_full_scene = scene != NULL;
    lv_image_set_src(room.background, scene);
    visible(room.background, scene != NULL);
    if (previous != scene) {
        lw_v52_weather_art_release(previous);
#ifdef ESP_PLATFORM
        release_scene(previous);
#endif
    }
    const bool dark = variant == ROOM_DARK;
    const lw_content_room_theme_t theme = lw_content_get()->home.theme;
    uint32_t tint = dark ? 0x231932 : 0xc77359;
    lv_opa_t amount = 0;
    if (variant != ROOM_DAY && !exact) amount = dark ? LV_OPA_60 : LV_OPA_30;
    if (theme == LW_CONTENT_ROOM_WARM && !dark && amount == 0) amount = LV_OPA_10;
    if (theme == LW_CONTENT_ROOM_QUIET && amount == 0) {
        tint = dark ? 0x2d1f38 : 0x8f8396;
        amount = LV_OPA_10;
    }
    lv_obj_set_style_image_recolor(room.background, lv_color_hex(tint), 0);
    lv_obj_set_style_image_recolor_opa(room.background, amount, 0);
    if (room.window.object) {
        lv_obj_set_style_image_recolor(room.window.object, lv_color_hex(tint), 0);
        lv_obj_set_style_image_recolor_opa(room.window.object, amount, 0);
        lw_win_tick(&room.window, lv_tick_get());
    }
    lv_obj_t *pair_images[] = {lw_sprite_object(room.pair), room.pair_image, room.winter.object,
                               room.winter.blink.object[0], room.winter.blink.object[1]};
    for (unsigned i = 0; i < sizeof(pair_images) / sizeof(pair_images[0]); ++i) {
        lv_obj_t *pair = pair_images[i];
        if (pair == NULL) continue;
        lv_obj_set_style_image_recolor(pair, lv_color_hex(dark ? 0x634370 : 0xf8ac77), 0);
        lv_obj_set_style_image_recolor_opa(pair, dark ? LV_OPA_30 : variant == ROOM_DUSK ? LV_OPA_10 : LV_OPA_TRANSP, 0);
    }
    lv_obj_set_style_image_recolor(room.photo, lv_color_hex(0x624557), 0);
    lv_obj_set_style_image_recolor_opa(room.photo, dark ? LV_OPA_50 : LV_OPA_TRANSP, 0);
    const uint32_t text_color = LW_V51_COMPACT_WALL_CLOCK ? 0xffda98 : (dark ? 0xffe8cf : 0x553a35);
    set_text_color(room.date, text_color);
    set_text_color(room.next, dark ? 0xffe8cf : 0x553a35);
    lv_obj_set_style_bg_color(room.next, lv_color_hex(dark ? 0x3c2935 : 0xf1ddc7), 0);
    lv_obj_set_style_bg_opa(room.next, dark ? LV_OPA_70 : LV_OPA_60, 0);
    lv_obj_set_style_bg_color(room.dock_handle, lv_color_hex(dark ? 0xe7c1a6 : 0x50352b), 0);
    lv_obj_set_style_bg_color(room.control_handle, lv_color_hex(dark ? 0xe7c1a6 : 0x583b32), 0);
    if (revised_phase) request_pose(assets.idle_clip);
    else if (room.glass && room.painted[0] != '\0') {
        const uint16_t *pixels = scene == NULL ? NULL : (const uint16_t *)scene->data;
        lw_v51_glass_paint(room.painted, pixels, dark, room.glass_style);
    }
}

static void drift_mote(void)
{
    const uint32_t now = lv_tick_get();
    const uint32_t elapsed = now - room.mote_updated;
    if (elapsed < MOTE_TICK_MS) return;
    /* Keep drift speed independent of the reaction timer, and do not play
     * catch-up after the room has been asleep or blocked by a render. */
    room.mote_updated = elapsed < 2 * MOTE_TICK_MS ? room.mote_updated + MOTE_TICK_MS : now;
    const unsigned i = room.mote_index;
    room.mote_index = (i + 1) % ROOM_MOTES;
    /* Only one tiny rectangle moves per refresh. Dots stay confined to
     * the window light and the painted floor, away from touch targets. */
    const int left = 230 + (int)i * 33;
    const int right = left + 24;
    const int next = room.mote_x[i] + room.mote_dx[i];
    if (next >= right || next <= left) room.mote_dx[i] = -room.mote_dx[i];
    room.mote_x[i] = next;
    lv_obj_set_x(room.mote[i], next);
}

static void breathe_pair(void)
{
    if (room.winter.pin) return;
    lv_obj_t *drawable = room.active_clip != NULL ? lw_sprite_object(room.pair) : room.pair_image;
    if (drawable == NULL) return;

    static const int8_t offsets[] = {0, -1, 0, 1};
    /* Reaction poses already carry their own movement. Keep their source
     * anchor fixed, including when holding a pose beside the sofa. */
    const bool reacting = room.active_clip != NULL && room.active_clip != assets.idle_clip;
    const int8_t offset = reacting ? 0 : offsets[((lv_tick_get() - room.motion_clock_offset) % 3200u) / 800u];
    /* Even assigning the same local style invalidates the sprite in LVGL. */
    if (drawable == room.breathing_pair && offset == room.breathing_offset) return;
    room.breathing_pair = drawable;
    room.breathing_offset = offset;
    lv_obj_set_style_translate_y(drawable, offset, 0);
}

static const uint8_t *room_queue_read(lw_file_cache_t *cache, const char *name, uint32_t offset,
                                   size_t bytes, unsigned *attempts, uint32_t *asked)
{
    const uint8_t *pin = lw_file_cache_borrow_ready(cache, name, offset, bytes);
    if (!pin && *attempts < 2 && (!*attempts || lv_tick_elaps(*asked) >= 1200u) &&
        lw_file_cache_prefetch(cache, name, offset, bytes)) {
        *asked = lv_tick_get();
        ++*attempts;
    }
    return pin;
}

static bool room_resident_can_react(void)
{
    if (!room.resident_shown) return true;
    for (unsigned a = 0; a < LW_RESIDENT_COUNT; ++a)
        if (resident_motion.actors[a].pose.phase != LW_RESIDENT_SEATED) return false;
    return true;
}

static void room_resident_cancel_decisions(void)
{
    for (unsigned role = 0; role < LW_RESIDENT_COUNT; ++role)
        lw_resident_decision_cancel(&resident_motion, role);
}

static bool room_resident_get_context(const lw_env_state_t *env, unsigned *context)
{
    if (!env || !room.container || room.pause || room.resident_occluded || room.dock_open ||
        !room.resident_pin || !room.using_full_scene || room.scene_waiting || room.weather_pending ||
        room.winter.pin || env->quality != LW_ENV_QUALITY_FULL ||
        env->sky == LW_ENV_SKY_SNOW || room.visible_weather >= LW_ENV_ART_RAIN ||
        room.target_clip != assets.idle_clip || room.active_clip != assets.idle_clip) return false;
    *context = ((unsigned)env->sky << 8u) | (unsigned)room.variant;
    return true;
}

bool lw_v51_room_request_bookshelf(void)
{
    unsigned context;
    if (!room.resident_shown || !room.book.pin ||
        !room_resident_get_context(lw_v52_environment(), &context)) return false;
    if (context != resident_decision_context) {
        room_resident_cancel_decisions();
        resident_decision_context = context;
    }
    return lw_resident_motion_choose_now(&resident_motion, LW_BOOK_ACTOR, LW_RESIDENT_BOOKS);
}

static bool room_book_tap(lv_point_t at)
{
    if (!room.book.pin || !room.book.prop || lv_obj_has_flag(room.book.prop, LV_OBJ_FLAG_HIDDEN)) return false;
    const lw_resident_art_clip_t *c = &room.book.art.clip[LW_BOOK_ART_PROP];
    /* Art crops must stay tight: only the book plus modest touch padding. */
    return inside(at, LW_BOOK_PROP_X - c->ax - 8, LW_BOOK_PROP_Y - c->ay - 8,
                  c->w + 16, c->h + 16) && lw_v51_room_request_bookshelf();
}

static void room_book_release(void)
{
    lw_book_abort(&room.book.act);
    room.book.painted = false;
    if (room.book.prop) {
        lv_image_set_src(room.book.prop, NULL);
        visible(room.book.prop, false);
    }
    if (room.book.prop_image.data) lv_image_cache_drop(&room.book.prop_image);
    memset(&room.book.prop_image, 0, sizeof(room.book.prop_image));
    lw_file_cache_unborrow(lw_v52_weather_art_cache(), room.book.pin);
    room.book.pin = NULL;
    room.book.attempts = 0;
}

static void room_resident_release(void)
{
    room_resident_cancel_decisions();
    for (unsigned a = 0; a < LW_RESIDENT_COUNT; ++a) {
        lv_obj_t *object = room.resident_object[a];
        if (!object) continue;
        lv_image_set_src(object, NULL);
        room_actor_light_reset(&room.resident_light[a], NULL, NULL);
        for (unsigned slot = 0; slot < 2; ++slot)
            if (room.resident_image[a][slot].data) lv_image_cache_drop(&room.resident_image[a][slot]);
    }
    room_book_release();
    lw_file_cache_unborrow(lw_v52_weather_art_cache(), room.resident_pin);
    room.resident_pin = NULL;
    memset(room.resident_image, 0, sizeof(room.resident_image));
    room.resident_attempts = 0;
}

static void room_book_poll_art(void)
{
    static const char file[] = "weather/room-resident-book.lwb";
    lw_file_cache_t *cache = lw_v52_weather_art_cache();
    if (!cache || !room.book.prop || room.book.bad || room.book.pin) return;
    if (!room.book.art.bytes) {
        const uint8_t *p = room_queue_read(cache, file, 0, LW_BOOK_ART_HEADER,
                                            &room.book.attempts, &room.book.asked);
        if (p) {
            room.book.bad = !lw_resident_book_art_decode(&room.book.art, p);
            lw_file_cache_unborrow(cache, p);
            room.book.attempts = 0;
        } else if (room.book.attempts >= 2 && lv_tick_elaps(room.book.asked) >= 1200u) {
            room.book.bad = true;
        }
    }
    if (!room.book.bad && room.book.art.bytes) {
        const uint8_t *p = room_queue_read(cache, file, LW_BOOK_ART_HEADER, room.book.art.bytes,
                                            &room.book.attempts, &room.book.asked);
        if (p && lw_resident_book_art_complete(&room.book.art, p)) {
            room.book.pin = p;
            const lw_resident_art_clip_t *c = &room.book.art.clip[LW_BOOK_ART_PROP];
            room.book.prop_image = lw_pixel_rgb565_image(p + c->offset, c->w, c->h, true);
            lv_obj_set_pos(room.book.prop, LW_BOOK_PROP_X - c->ax, LW_BOOK_PROP_Y - c->ay);
            lv_image_set_src(room.book.prop, &room.book.prop_image);
        } else {
            lw_file_cache_unborrow(cache, p);
            if (p || (room.book.attempts >= 2 && lv_tick_elaps(room.book.asked) >= 1200u))
                room.book.bad = true;
        }
    }
}

static unsigned room_book_art_slot(lw_book_step_t step)
{
    return step == LW_BOOK_TAKE ? LW_BOOK_ART_TAKE :
        step == LW_BOOK_READ_STANDING ? LW_BOOK_ART_READ :
        step == LW_BOOK_PUT_BACK ? LW_BOOK_ART_REPLACE : LW_BOOK_ART_PROP;
}

static lw_book_request_t room_book_tick(bool show, bool eligible, unsigned context, uint32_t dt)
{
    if (show) room_book_poll_art();
    lw_book_context_t ctx = {context, room.book.pin ? LW_BOOK_STANDING_ART : 0,
                             show && eligible};
    lw_book_request_t request = lw_book_request(&room.book.act, ctx);
    if (request.step != LW_BOOK_NONE && room.book.painted) {
        const lw_resident_art_clip_t *c = &room.book.art.clip[room_book_art_slot(request.step)];
        const uint32_t length = (uint32_t)c->count * c->ms;
        /* Bound each update to one frame even after I/O/UI stalls. */
        room.book.elapsed += dt < c->ms ? dt : c->ms;
        const uint32_t duration = request.step == LW_BOOK_READ_STANDING ?
                                   length * ((3600u + length - 1u) / length) : length;
        if (room.book.elapsed >= duration) {
            if (lw_book_complete(&room.book.act, ctx, LW_BOOK_ACTOR, request.token, request.step, NULL)
                && request.step == LW_BOOK_PUT_BACK) room_book_completed();
            request = lw_book_request(&room.book.act, ctx);
            room.book.painted = false;
            room.book.elapsed = 0;
        }
    }
    const lw_resident_pose_t *pose = &resident_motion.actors[LW_BOOK_ACTOR].pose;
    if (pose->phase != LW_RESIDENT_ACTIVITY) book_visit_used = false;
    if (request.step == LW_BOOK_NONE && !book_visit_used &&
        lw_book_offer(&room.book.act, ctx, LW_BOOK_ACTOR, pose, LW_BOOK_STANDING)) {
        book_visit_used = true;
        room.book.painted = false;
        room.book.elapsed = 0;
        request = lw_book_request(&room.book.act, ctx);
    }
    if (room.book.prop)
        visible(room.book.prop, show && room.book.pin && request.owner == LW_BOOK_ON_SHELF);
    return request;
}

static void room_resident_tick(const lw_env_state_t *env)
{
    static const char file[] = "weather/room-residents-base.lwm";
    const uint32_t now = lv_tick_get();
    const uint32_t step = room.resident_updated ? now - room.resident_updated : 0;
    room.resident_updated = now;
    if (room.resident_occluded) return;
    const bool supported = !room.resident_bad && !room.winter.pin && room.using_full_scene &&
        !room.scene_waiting && !room.weather_pending &&
        room.resident_object[0] && room.resident_object[1] &&
        env && env->quality == LW_ENV_QUALITY_FULL &&
        env->sky != LW_ENV_SKY_SNOW && room.visible_weather < LW_ENV_ART_RAIN;
    if (!supported && room.resident_pin) room_resident_release();
    if (supported && !room.resident_pin) {
        lw_file_cache_t *cache = lw_v52_weather_art_cache();
        if (cache && !room.resident_art.bytes) {
            const uint8_t *pin = room_queue_read(cache, file, 0, LW_RES_ART_HEADER,
                                                &room.resident_attempts, &room.resident_asked);
            if (pin) {
                room.resident_bad = !lw_resident_art_decode(&room.resident_art, pin, LW_RES_ART_HEADER);
                lw_file_cache_unborrow(cache, pin);
                room.resident_attempts = 0;
            } else if (room.resident_attempts >= 2 && lv_tick_elaps(room.resident_asked) >= 1200u) {
                room.resident_bad = true;
            }
        }
        if (cache && !room.resident_bad && room.resident_art.bytes) {
            const uint8_t *pin = room_queue_read(cache, file, LW_RES_ART_HEADER, room.resident_art.bytes,
                                                &room.resident_attempts, &room.resident_asked);
            if (pin && lw_resident_art_complete(&room.resident_art, pin)) {
                room.resident_pin = pin;
                if (!resident_initialized) {
                    lw_resident_room_motion_init(&resident_motion, now ^ UINT32_C(0x517a9d1f), 3u);
                    resident_initialized = true;
                }
            } else {
                lw_file_cache_unborrow(cache, pin);
                if (pin || (room.resident_attempts >= 2 && lv_tick_elaps(room.resident_asked) >= 1200u))
                    room.resident_bad = true;
            }
        }
    }
    const bool show = supported && room.resident_pin &&
        room.target_clip == assets.idle_clip && room.active_clip == assets.idle_clip;
    unsigned context = 0;
    const bool eligible = room_resident_get_context(env, &context);
    if (!eligible || context != resident_decision_context) room_resident_cancel_decisions();
    const lw_book_request_t book = room_book_tick(show, eligible, context, step);
    if (show) {
        const bool acting = book.step != LW_BOOK_NONE;
        lw_resident_room_motion_tick_holding(&resident_motion, step, !room.dock_open,
                                            acting ? 1u << LW_BOOK_ACTOR : 0u);
        for (unsigned a = 0; a < LW_RESIDENT_COUNT; ++a) {
            const lw_resident_pose_t *pose = &resident_motion.actors[a].pose;
            const unsigned which = lw_resident_art_which(pose);
            const bool has_book_clip = acting && a == LW_BOOK_ACTOR;
            const lw_resident_art_clip_t *c = has_book_clip ?
                &room.book.art.clip[room_book_art_slot(book.step)] : &room.resident_art.clip[a][which];
            const uint8_t *base = has_book_clip ? room.book.pin : room.resident_pin;
            const size_t frame = has_book_clip ?
                c->offset + (size_t)((room.book.elapsed / c->ms) % c->count) * c->w * c->h * 3u :
                lw_resident_art_frame(c, pose);
            const uint8_t *pixels = base + frame;
            if (has_book_clip) room.book.painted = true;
            const int x = pose->feet.x - (int)c->ax, y = pose->feet.y - (int)c->ay;
            lv_obj_t *object = room.resident_object[a];
            unsigned slot = room.resident_slot[a];
            lv_image_dsc_t *d = &room.resident_image[a][slot];
            if (d->data != pixels) {
                slot ^= 1u;
                room.resident_slot[a] = (uint8_t)slot;
                d = &room.resident_image[a][slot];
                if (d->data) lv_image_cache_drop(d);
                *d = lw_pixel_rgb565_image(pixels, c->w, c->h, true);
            }
            if (lv_obj_get_x(object) != x || lv_obj_get_y(object) != y) lv_obj_set_pos(object, x, y);
            if (room.variant == ROOM_DARK) {
                const unsigned key = 1u | (room.lamp_warm ? 2u : 0u);
                room_actor_light_apply(&room.resident_light[a], object, d, x, y,
                                       (unsigned)(frame / 2u) | (has_book_clip ? 0x80000000u : 0u), key);
            } else {
                if (room.resident_light[a].pixels)
                    room_actor_light_reset(&room.resident_light[a], object, d);
                if (lv_image_get_src(object) != d) lv_image_set_src(object, d);
            }
        }
    }
    if (show == room.resident_shown) return;
    room.resident_shown = show;
    for (unsigned a = 0; a < LW_RESIDENT_COUNT; ++a)
        if (room.resident_object[a]) visible(room.resident_object[a], show);
    if (room.pair) visible(lw_sprite_object(room.pair), !show && !room.winter.pin && room.active_clip);
    if (room.pair_image) visible(room.pair_image, !show && !room.winter.pin && !room.active_clip);
}

/* LWW1 and LWW8 are aligned RGB565+A8 clips. Bounds and an even width
 * guarantee each packed frame begins on a 16-bit boundary. The second
 * read never uses an attacker-supplied file length. */
static unsigned winter_get16(const uint8_t *p)
{
    return p[0] | ((unsigned)p[1] << 8);
}

static const struct { lw_outfit_t id; const char *file; } room_wardrobe[] = {
    {LW_OUTFIT_KNITS, "weather/room-wardrobe-winter.lww"},
    {LW_OUTFIT_LOUNGE, "weather/room-wardrobe-lounge.lww"}
};
static const char *room_wardrobe_file(lw_outfit_t outfit)
{
    return room_wardrobe[outfit == LW_OUTFIT_LOUNGE].file;
}

static bool room_winter_header(room_wardrobe_info_t *winter, const uint8_t *header, bool lounge)
{
    const unsigned w = winter_get16(header + 4), h = winter_get16(header + 6);
    const unsigned x = winter_get16(header + 8), y = winter_get16(header + 10);
    const unsigned count = winter_get16(header + 12);
    const bool streamed = memcmp(header, "LW16", 4) == 0 &&
                          count >= ROOM_WINTER_STREAM_MIN && count <= ROOM_WINTER_STREAM_FRAMES;
    const bool format = (memcmp(header, "LWW1", 4) == 0 && count == 3u) ||
                        (memcmp(header, "LWW8", 4) == 0 && count == ROOM_WINTER_FRAMES) || streamed;
    if (!format || (lounge && !streamed) || !w || w > 256u || (w & 1u) || !h || h > 240u ||
        x + w > ROOM_W || y + h > ROOM_H ||
        (!streamed && w * h * count * 3u > ROOM_WINTER_PAYLOAD_MAX) ||
        winter_get16(header + 14) != 0)
        return false;
    winter->w = w;
    winter->h = h;
    winter->x = x;
    winter->y = y;
    winter->count = count;
    return true;
}

static lw_wardrobe_context_t room_wardrobe_context(const lw_env_state_t *env)
{
    lw_weather_snapshot_t snapshot = {0};
    if (lw_weather_is_enabled()) lw_weather_get(&snapshot);
    return lw_wardrobe_context(env, false, snapshot.valid && !snapshot.stale, snapshot.temperature_c);
}

/* Do not expose a candidate to the chooser until at least its first frame
 * and geometry are usable. Checks read into the existing bounded cache. */
static bool room_wardrobe_frame(const uint8_t *frame, unsigned w, unsigned h, bool paired)
{
    const uint8_t *alpha = frame + 2u * w * h;
    if (!paired) {
        for (unsigned i = 0; i < w * h; ++i) if (alpha[i]) return true;
        return false;
    }
    unsigned left = 0, right = 0;
    for (unsigned y = 0; y < h; ++y)
        for (unsigned x = 0; x < w; ++x)
            if (alpha[y*w+x] > 127) {
                if (x < w/2) ++left;
                else ++right;
                if (left >= 32u && right >= 32u) return true;
            }
    return false;
}

static void room_wardrobe_probe(room_wardrobe_info_t *info, lw_outfit_t outfit, lw_file_cache_t *cache)
{
    if (info->unavailable || info->checked || !cache) return;
    const unsigned pixels = info->w * info->h;
    const unsigned reads = info->count >= ROOM_WINTER_STREAM_MIN ? 1u : info->count;
    const uint8_t *pin = room_queue_read(cache, room_wardrobe_file(outfit),
        pixels ? ROOM_WINTER_HEADER : 0, pixels ? 3u * pixels * reads : ROOM_WINTER_HEADER,
        &info->attempts, &info->asked);
    if (!pin) {
        if (info->attempts >= 2u && lv_tick_elaps(info->asked) >= 1200u) info->unavailable = true;
        return;
    }
    info->attempts = 0;
    if (!pixels) info->unavailable = !room_winter_header(info, pin, outfit == LW_OUTFIT_LOUNGE);
    else {
        info->checked = true;
        for (unsigned i = 0; i < reads; ++i)
            if (!room_wardrobe_frame(pin + i*3u*pixels, info->w, info->h, outfit == LW_OUTFIT_LOUNGE)) {
                info->checked = false;
                info->unavailable = true;
                break;
            }
    }
    lw_file_cache_unborrow(cache, pin);
}

static void room_winter_blink_load(room_winter_t *winter)
{
    room_winter_blink_t *b = &winter->blink;
    if (b->unavailable || b->pin || !winter->pin || winter->outfit != LW_OUTFIT_KNITS ||
        winter->count != 3u ||
        !b->object[0] || !b->object[1]) return;
    lw_file_cache_t *cache = lw_v52_weather_art_cache();
    if (!cache) return;
    const uint8_t *pin = room_queue_read(cache, "weather/room-wardrobe-blink.lwb", 0,
                                        WINTER_EYE_FILE_BYTES, &b->attempts, &b->asked);
    if (!pin) {
        if (b->attempts >= 2u && lv_tick_elaps(b->asked) >= 1200u) b->unavailable = true;
        return;
    }
    bool valid = memcmp(pin, "LWB1", 4) == 0 &&
                 winter_get16(pin + 4) == winter->w && winter_get16(pin + 6) == winter->h;
    for (unsigned i = 0; valid && i < 2; ++i) {
        const uint8_t *r = pin + 8 + i * WINTER_EYE_RECORD;
        b->x[i] = winter_get16(r);
        b->y[i] = winter_get16(r + 2);
        valid = winter_get16(r + 4) == WINTER_EYE_W && winter_get16(r + 6) == WINTER_EYE_H &&
                b->x[i] + WINTER_EYE_W <= winter->w && b->y[i] > 0 &&
                b->y[i] + WINTER_EYE_H <= winter->h;
    }
    if (!valid) {
        b->unavailable = true;
        lw_file_cache_unborrow(cache, pin);
        return;
    }
    for (unsigned i = 0; i < 2; ++i)
        for (unsigned j = 0; j < 2; ++j)
            b->image[i][j] = lw_pixel_rgb565_image(
                pin + WINTER_EYE_HEADER + (i * 2 + j) * WINTER_EYE_FRAME_BYTES,
                WINTER_EYE_W, WINTER_EYE_H, true);
    b->attempts = 0;
    b->pin = pin;
}

static void room_winter_blink_tick(room_winter_t *winter, uint32_t elapsed, bool animate)
{
    room_winter_blink_t *b = &winter->blink;
    if (!b->pin) return;
    for (unsigned i = 0; i < 2; ++i) {
        const unsigned frame = animate ? winter_blink_phase(elapsed, i) : 0;
        if (frame && (frame != b->shown[i] || winter->frame != b->body_frame)) {
            lv_obj_set_pos(b->object[i], winter->x + b->x[i],
                           winter->y + b->y[i] - (winter->frame == i + 1u ? 1u : 0u));
            lv_image_set_src(b->object[i], &b->image[i][frame - 1u]);
        }
        if ((frame == 0) != (b->shown[i] == 0)) visible(b->object[i], frame != 0);
        b->shown[i] = frame;
    }
    b->body_frame = winter->frame;
}

static void room_winter_blink_release(room_winter_blink_t *b)
{
    if (!b->pin) return;
    for (unsigned i = 0; i < 2; ++i) {
        lv_image_set_src(b->object[i], NULL);
        visible(b->object[i], false);
        b->shown[i] = 0;
        for (unsigned j = 0; j < 2; ++j) lv_image_cache_drop(&b->image[i][j]);
    }
    lw_file_cache_unborrow(lw_v52_weather_art_cache(), b->pin);
    b->pin = NULL;
}

static void room_winter_release(room_winter_t *winter)
{
    room_winter_blink_release(&winter->blink);
    if (!winter->pin) return;
    lv_image_set_src(winter->object, NULL);
    visible(winter->object, false);
    const unsigned descriptors = winter->count >= ROOM_WINTER_STREAM_MIN ? 2u : winter->count;
    for (unsigned i = 0; i < descriptors; ++i) {
        lv_image_cache_drop(&winter->frames[i]);
        winter->frames[i] = (lv_image_dsc_t){0};
    }
    lw_file_cache_unborrow(lw_v52_weather_art_cache(), winter->pin);
    winter->pin = NULL;
}

static void room_winter_load(room_winter_t *winter, lw_outfit_t outfit,
                             room_wardrobe_info_t *info, lw_file_cache_t *cache)
{
    if (!info->checked || info->unavailable || !cache || !winter->object ||
        (winter->pin && winter->outfit == outfit)) return;
    const unsigned pixels = info->w * info->h;
    const size_t frame_bytes = 3u * pixels;
    const unsigned reads = info->count >= ROOM_WINTER_STREAM_MIN ? 1u : info->count;
    const uint8_t *pin = room_queue_read(cache, room_wardrobe_file(outfit), ROOM_WINTER_HEADER,
        reads * frame_bytes, &info->attempts, &info->asked);
    if (!pin) {
        if (info->attempts >= 2u && lv_tick_elaps(info->asked) >= 1200u) info->unavailable = true;
        return; /* Hold the previous pair until the replacement frame is ready. */
    }
    info->attempts = 0;
    if (!room_wardrobe_frame(pin, info->w, info->h, outfit == LW_OUTFIT_LOUNGE)) {
        info->unavailable = true;
        lw_file_cache_unborrow(cache, pin);
        return;
    }
    room_winter_release(winter);
    winter->w = info->w; winter->h = info->h;
    winter->x = info->x; winter->y = info->y; winter->count = info->count;
    winter->outfit = outfit;
    for (unsigned i = 0; i < reads; ++i)
        winter->frames[i] = lw_pixel_rgb565_image(pin + frame_bytes * i, winter->w, winter->h, true);
    winter->frame = 0;
    winter->stream_at = 0;
    winter->stream_pending = false;
    winter->stream_slot = 0;
    winter->started = lv_tick_get() - room.motion_clock_offset;
    lv_obj_set_pos(winter->object, (int32_t)winter->x, (int32_t)winter->y);
    lv_image_set_src(winter->object, &winter->frames[0]);
    winter->pin = pin;
    visible(winter->object, true);
    lv_obj_t *base = lw_sprite_object(room.pair);
    if (base) visible(base, false);
    if (room.pair_image) visible(room.pair_image, false);
    request_pose(assets.idle_clip); /* Hold the seasonal pose, not a summer reaction. */
}

static void room_winter_stream(room_winter_t *winter, uint32_t elapsed, bool animate)
{
    if (!animate && winter->frame == 0u) return;
    lw_file_cache_t *cache = lw_v52_weather_art_cache();
    if (!cache) return;
    const char *file = room_wardrobe_file(winter->outfit);
    const unsigned next = animate ? (winter->frame + 1u) % winter->count : 0u;
    const size_t pixels = winter->w * winter->h, bytes = pixels * 3u;
    const size_t offset = ROOM_WINTER_HEADER + next * bytes;
    if (animate && elapsed - winter->stream_at < ROOM_WINTER_STREAM_MS) {
        (void)lw_file_cache_prefetch(cache, file, offset, bytes);
        return;
    }
    const uint8_t *pin = lw_file_cache_borrow_ready(cache, file, offset, bytes);
    if (!pin) {
        (void)lw_file_cache_prefetch(cache, file, offset, bytes);
        if (winter->outfit == LW_OUTFIT_LOUNGE) {
            if (!winter->stream_pending) {
                winter->stream_wait = elapsed;
                winter->stream_pending = true;
            } else if (elapsed - winter->stream_wait >= 2400u) {
                winter->candidate[1].unavailable = true;
            }
        }
        return; /* Never skip a painted frame to catch up with slow I/O. */
    }
    winter->stream_pending = false;
    if (!room_wardrobe_frame(pin, winter->w, winter->h, winter->outfit == LW_OUTFIT_LOUNGE)) {
        lw_file_cache_unborrow(cache, pin);
        if (winter->outfit == LW_OUTFIT_LOUNGE) winter->candidate[1].unavailable = true;
        return;
    }
    lv_image_dsc_t *old = &winter->frames[winter->stream_slot];
    const unsigned next_slot = winter->stream_slot ^ 1u;
    lv_image_dsc_t *image = &winter->frames[next_slot];
    if (image->data) lv_image_cache_drop(image);
    *image = lw_pixel_rgb565_image(pin, winter->w, winter->h, true);
    lv_image_set_src(winter->object, image);
    lv_image_cache_drop(old);
    *old = (lv_image_dsc_t){0};
    lw_file_cache_unborrow(cache, winter->pin);
    winter->pin = pin;
    winter->frame = next;
    winter->stream_slot = next_slot;
    winter->stream_at = elapsed;
    if (animate) {
        const unsigned following = (next + 1u) % winter->count;
        (void)lw_file_cache_prefetch(cache, file, ROOM_WINTER_HEADER + following * bytes, bytes);
    }
}

static void room_winter_tick(const lw_env_state_t *env)
{
    room_winter_t *winter = &room.winter;
    const uint32_t now = lv_tick_get();
    if (now - winter->polled >= ROOM_WINTER_POLL_MS) {
        winter->polled = now;
        const lw_wardrobe_context_t ctx = room_wardrobe_context(env);
        lw_file_cache_t *cache = lw_v52_weather_art_cache();
        unsigned available = LW_OUTFIT_BIT(LW_OUTFIT_BASE);
        bool pending = false;
        for (unsigned i = 0; i < sizeof(room_wardrobe)/sizeof(*room_wardrobe); ++i) {
            const lw_outfit_t id = room_wardrobe[i].id;
            room_wardrobe_info_t *info = &winter->candidate[i];
            const unsigned bit = LW_OUTFIT_BIT(id);
            if (lw_wardrobe_local(ctx, bit) == LW_OUTFIT_BASE) continue;
            room_wardrobe_probe(info, id, cache);
            if (info->checked && !info->unavailable) available |= bit;
            pending |= !info->checked && !info->unavailable;
        }
        const lw_outfit_t local = lw_wardrobe_local(ctx, available);
        const lw_outfit_t a = pending ? local : lw_v52_wardrobe_pick(0, false, available, now);
        const lw_outfit_t b = pending ? local : lw_v52_wardrobe_pick(1, false, available, now);
        /* Seated clips are painted in pairs. A disagreement cannot create
         * half an outfit, so use the locally suitable pair instead. */
        const lw_outfit_t wanted = a == b ? a : local;
        if (wanted == LW_OUTFIT_LOUNGE || wanted == LW_OUTFIT_KNITS) {
            room_winter_load(winter, wanted, &winter->candidate[wanted == LW_OUTFIT_LOUNGE], cache);
            room_winter_blink_load(winter);
        } else if (winter->pin) {
            room_winter_release(winter);
            request_pose(assets.idle_clip);
            if (room.active_clip) visible(lw_sprite_object(room.pair), true);
            else if (room.pair_image) visible(room.pair_image, true);
        }
    }
    if (!winter->pin) return;
    static const uint8_t breathing[] = {0, 1, 0, 2};
    const uint32_t elapsed = now - room.motion_clock_offset - winter->started;
    const bool animate = env && env->quality == LW_ENV_QUALITY_FULL;
    if (winter->count >= ROOM_WINTER_STREAM_MIN) {
        room_winter_stream(winter, elapsed, animate);
        return;
    }
    const unsigned phase = (elapsed / 740u) % 4u;
    unsigned frame = animate ? breathing[phase] : 0;
    if (animate && winter->count == ROOM_WINTER_FRAMES) {
        /* Read each of eight authored sprites, not derived eye patches.
         * A natural blink is much shorter than the breathing holds. */
        static const uint16_t end_ms[] = {1420, 1500, 1610, 1690, 3450, 3530, 3650, 3730};
        const uint32_t within = elapsed % end_ms[ROOM_WINTER_FRAMES - 1];
        frame = 0;
        while (within >= end_ms[frame]) ++frame;
    }
    if (frame != winter->frame) {
        winter->frame = frame;
        lv_image_set_src(winter->object, &winter->frames[frame]);
    }
    room_winter_blink_tick(winter, elapsed, animate);
}

static void room_pet_load(room_pet_t *pet, lw_file_cache_t *cache)
{
    static const char filename[] = "courtyard.lwfa";
    if (pet->unavailable || pet->clip) return;
    if (!cache) { pet->unavailable = true; return; }
    const uint32_t offset = pet->clip_bytes ? pet->offset : pet->records ? LWFA_HEADER_BYTES : 0;
    const size_t bytes = pet->clip_bytes ? pet->clip_bytes : pet->records ?
                         LWFA_RECORD_BYTES * pet->records : LWFA_HEADER_BYTES;
    const uint8_t *pin = room_queue_read(cache, filename, offset, bytes, &pet->attempts, &pet->asked);
    if (!pin) {
        if (pet->attempts >= 2 && lv_tick_elaps(pet->asked) >= 1200u) pet->unavailable = true;
        return;
    }
    pet->attempts = 0;
    if (pet->clip_bytes) {
        pet->lit = lw_pixel_alloc(pet->frame_bytes);
        if (pet->lit != NULL) {
            pet->clip = pin;
            pet->updated = lv_tick_get() - ROOM_PET_TICK_MS;
            return;
        }
        pet->unavailable = true;
    } else if (pet->records) {
        const uint8_t *record = lwfa_record_find(pin, bytes, pet->records, "cat.walk");
        if (record) {
            const lwfa_record_t clip = lwfa_record_read(record);
            const lwfa_header_t header = {pet->records, pet->file_length,
                                          LWFA_HEADER_BYTES + LWFA_RECORD_BYTES * pet->records};
            uint32_t frame_bytes;
            if (clip.frames >= 2 && clip.frames <= 8 &&
                clip.width > 0 && clip.width <= 120 && clip.height > 0 && clip.height <= 100 &&
                clip.anchor_x >= 0 && clip.anchor_x < (int)clip.width &&
                clip.anchor_y >= 0 && clip.anchor_y < (int)clip.height &&
                clip.duration >= 40 && clip.duration <= 450 &&
                (clip.width * clip.height & 1u) == 0 && (clip.offset & 1u) == 0 &&
                lwfa_frame_span(header, clip, &frame_bytes) == LWFA_OK &&
                frame_bytes * clip.frames <= ROOM_PET_CAP) {
                pet->frames = clip.frames;
                pet->width = clip.width;
                pet->height = clip.height;
                pet->anchor_x = (unsigned)clip.anchor_x;
                pet->anchor_y = (unsigned)clip.anchor_y;
                pet->frame_ms = clip.duration;
                pet->offset = clip.offset;
                pet->frame_bytes = frame_bytes;
                pet->clip_bytes = frame_bytes * clip.frames;
            }
        }
        if (!pet->clip_bytes) pet->unavailable = true;
    } else {
        lwfa_header_t header;
        if (lwfa_header(pin, bytes, 0, 48, &header) == LWFA_OK && header.length <= 8u * 1024u * 1024u) {
            pet->records = header.records;
            pet->file_length = header.length;
        } else pet->unavailable = true;
    }
    lw_file_cache_unborrow(cache, pin);
}

static void room_pet_load_normals(room_pet_t *pet, lw_file_cache_t *cache)
{
    if (pet->normals_done || !pet->present || !cache) return;
    const size_t bytes = lw_lighting_normal_pack_size(pet->width, pet->height, pet->frames);
    if (!bytes || bytes > ROOM_PET_CAP + 16u) { pet->normals_done = true; return; }
    const uint8_t *pin = room_queue_read(cache, "lighting/cat.walk.lwn", 0, bytes,
                                      &pet->normal_attempts, &pet->normal_asked);
    if (pin) {
        pet->normals_done = true;
        pet->normals = lw_lighting_normal_pack(pin, bytes, pet->width, pet->height, pet->frames);
        if (pet->normals) {
            pet->normal_pin = pin;
            pet->light_key = 0;
        } else lw_file_cache_unborrow(cache, pin);
    } else if (pet->normal_attempts >= 2 && lv_tick_elaps(pet->normal_asked) >= 1200u) {
        pet->normals_done = true;
    }
}

static lw_light_scene_t room_pet_lights(bool snow)
{
    const bool dark = room.variant == ROOM_DARK;
    const bool dusk = room.variant == ROOM_DUSK;
    const bool gray_sky = room.visible_weather >= LW_ENV_ART_CLOUDY;
    /* The fixtures follow the art: the bulb inside the table shade at
     * (789, 158) and the window at (161, 111). Depth is projected towards the
     * camera so the bulb catches front-facing fur, not just top-facing fur. */
    /* The sofa, rug and warm floor fill the shadows across the full room.
     * This diffuse bounce is separate from the point lights: the belly and
     * back of the cat keep their fur color even outside the lamp's range.
     * Lower the lamp peak accordingly so the same fill cannot clip the fur
     * highlights when the cat reaches the orange light pool. */
    const lw_light_scene_t scene = {
        .ambient_r = dark ? 164 : dusk ? 191 : snow ? 208 : gray_sky ? 200 : 214,
        .ambient_g = dark ? 164 : dusk ? 185 : snow ? 210 : gray_sky ? 202 : 213,
        .ambient_b = dark ? 175 : dusk ? 191 : snow ? 216 : 211,
        .lamp = {
            {.x = 789, .y = 158, .depth = 265, .radius = 460,
             .intensity = room.lamp_warm ? 590 : dark ? 490 : dusk ? 365 : 130,
             .r = 255, .g = 183, .b = 115},
            /* Low-intensity floor bounce warms the paws inside the lamp's
             * pool without flattening the normals on the back and the ears. */
            {.x = 793, .y = 471, .depth = 115, .radius = 190,
             .intensity = room.lamp_warm ? 69 : dark ? 54 : dusk ? 46 : 16,
             .r = 242, .g = 151, .b = 89},
            {.x = 161, .y = 111, .depth = 240, .radius = 690,
             .intensity = dark ? (snow ? 155 : gray_sky ? 55 : 115) :
                          dusk ? 150 : snow ? 334 : gray_sky ? 254 : 384,
             .r = dark ? 137 : gray_sky || snow ? 177 : 206,
             .g = dark ? 177 : 220, .b = 255},
        },
        .lamp_count = 3
    };
    return scene;
}

enum { ROOM_CAT_RUG = 381, ROOM_CAT_LAMP = 805, ROOM_CAT_EDGE = -128,
       ROOM_CAT_BED_X = 923, ROOM_CAT_BED_Y = 405, ROOM_CAT_BED_STEP_MS = 650 };

static void room_cat_stride(lw_cat_life_t *cat, int to, lw_cat_phase_t phase)
{
    cat->phase = phase;
    cat->elapsed = 0;
    cat->path_to = to;
    cat->left = to < cat->path_from;
    cat->duration = (uint32_t)abs(to - cat->path_from) * 18u;
}

static bool room_pet_route(lw_cat_life_t *cat, uint32_t now, uint32_t step)
{
    if (!cat->rng) {
        cat->rng = lw_pet_seed(now, 0x54b782fu);
        cat->path_from = ROOM_CAT_RUG;
        room_cat_stride(cat, ROOM_CAT_LAMP, CAT_WALK);
        cat->excursion_after = lw_pet_range(&cat->rng, 48000u, 89000u);
        cat->nap_after = lw_pet_range(&cat->rng, 78000u, 112000u);
    }
    if (cat->phase == CAT_NAPPING) {
        /* The live clock keeps running when the courtyard is visible.
         * On return, wake in the bed and leave from that exact position. */
        if (now - cat->nap_started >= cat->duration)
            room_cat_stride(cat, ROOM_CAT_LAMP, CAT_FROM_BED);
        return true;
    }
    cat->elapsed += step;
    if (cat->phase < CAT_TO_BED && cat->phase != CAT_AWAY) {
        cat->nap_age += step;
        cat->excursion_age += step;
    }
    if (cat->elapsed < cat->duration) return cat->phase != CAT_AWAY;
    cat->elapsed = 0;
    if (cat->phase == CAT_TO_BED) {
        cat->path_from = ROOM_CAT_BED_X;
        cat->phase = CAT_NAPPING;
        cat->nap_started = now;
        cat->duration = lw_pet_range(&cat->rng, 28000u, 52000u);
    } else if (cat->phase == CAT_FROM_BED) {
        cat->path_from = ROOM_CAT_LAMP;
        cat->authored_bed_entry = false;
        cat->nap_age = 0;
        cat->nap_after = lw_pet_range(&cat->rng, 105000u, 175000u);
        room_cat_stride(cat, ROOM_CAT_RUG, CAT_WALK);
    } else if (cat->phase == CAT_WALK) {
        cat->path_from = cat->path_to;
        if (cat->path_to == ROOM_CAT_EDGE) {
            cat->phase = CAT_AWAY;
            cat->duration = lw_pet_range(&cat->rng, 15000u, 42000u);
        } else {
            cat->phase = CAT_REST;
            cat->duration = cat->path_to == ROOM_CAT_LAMP ?
                lw_pet_range(&cat->rng, 1500u, 5800u) : lw_pet_range(&cat->rng, 2000u, 7500u);
        }
    } else if (cat->phase == CAT_AWAY) {
        cat->excursion_age = 0;
        cat->excursion_after = lw_pet_range(&cat->rng, 55000u, 110000u);
        room_cat_stride(cat, ROOM_CAT_RUG, CAT_WALK);
    } else if (cat->path_from == ROOM_CAT_LAMP && cat->nap_age >= cat->nap_after) {
        room_cat_stride(cat, ROOM_CAT_BED_X, CAT_TO_BED);
        cat->authored_bed_entry = room.bed.clips[0].ready && room.bed.clips[1].ready;
        if (cat->authored_bed_entry)
            cat->duration = ROOM_BED_START_MS + ROOM_BED_FRAMES * ROOM_BED_MS;
    } else {
        room_cat_stride(cat, cat->path_from == ROOM_CAT_LAMP ? ROOM_CAT_RUG :
                        cat->excursion_age >= cat->excursion_after ? ROOM_CAT_EDGE : ROOM_CAT_LAMP, CAT_WALK);
    }
    return cat->phase != CAT_AWAY;
}

lw_light_scene_t lw_v6_hall_light(void)
{
    const lw_env_state_t *env=lw_v52_environment();
    lw_light_scene_t light=room_pet_lights(env && env->sky==LW_ENV_SKY_SNOW);
    /* Fur needs the extra diffuse bounce. The resident sprites have much
     * lighter skin and clothing, with a standing head closer to the lamp. */
    bool dark=room.variant==ROOM_DARK;
    if (dark) {
        light.ambient_r=120;light.ambient_g=118;light.ambient_b=148;
        light.lamp[0].intensity=room.lamp_warm?335:245;
    } else {
        light.lamp[0].intensity=(uint16_t)(light.lamp[0].intensity*3u/4u);
        light.lamp[2].intensity=(uint16_t)(light.lamp[2].intensity*3u/5u);
    }
    return light;
}

static void room_pet_tick(void)
{
    room_pet_t *pet = &room.pet;
    const uint32_t now = lv_tick_get();
    if (lw_v6_cat_touching()) {
        if (room.bed.shown) room_bed_hide(&room.bed,lw_v52_weather_art_cache());
        if (pet->object) visible(pet->object,false);
        lw_pet_shadow_hide(&pet->shadow);
        pet->present=false;
        pet->updated=now;
        return;
    }
    if (!pet->object || pet->unavailable || now - pet->created < ROOM_PET_DELAY_MS) return;
    if (!room.scene_image) {
        if (room.bed.shown) room_bed_hide(&room.bed,lw_v52_weather_art_cache());
        if (pet->present) {
            visible(pet->object, false);
            lw_pet_shadow_hide(&pet->shadow);
            pet->present = false;
            pet->updated = now;
        }
        return;
    }
    if (!room.weather_pending && now - pet->polled >= ROOM_PET_POLL_MS) {
        pet->polled = now;
        lw_file_cache_t *cache = lw_v52_weather_art_cache();
        room_pet_load(pet, cache);
        if (pet->clip) room_pet_load_normals(pet, cache);
        if (pet->clip) room_bed_warm_headers(&room.bed,cache,now);
    }
    const uint32_t delta = now - pet->updated;
    if (!pet->clip || delta < ROOM_PET_TICK_MS) return;
    pet->updated = now;
    lw_cat_life_t *cat = &lw_v52_cat_life;
    if (!room_pet_route(cat, now, delta < 100u ? delta : ROOM_PET_TICK_MS)) {
        if (room.bed.shown) room_bed_hide(&room.bed,lw_v52_weather_art_cache());
        if (pet->present) visible(pet->object, false);
        lw_pet_shadow_hide(&pet->shadow);
        pet->present = false;
        return;
    }
    const bool sleeping = cat->phase == CAT_NAPPING;
    const bool walking = cat->phase == CAT_WALK || cat->phase == CAT_TO_BED || cat->phase == CAT_FROM_BED;
    const bool left = cat->left;
    const unsigned frame = sleeping ? ((now - cat->nap_started) / 1500u) % LW_CAT_NAP_FRAMES :
                           walking ? (cat->elapsed / pet->frame_ms) % pet->frames : 0;
    int foot_x = walking ? cat->path_from + (cat->path_to - cat->path_from) *
                 (int)cat->elapsed / (int)cat->duration : cat->path_from;
    if (cat->phase==CAT_TO_BED && cat->authored_bed_entry) {
        foot_x=cat->elapsed<ROOM_BED_START_MS ? ROOM_CAT_LAMP+(int)cat->elapsed/18 :
            ROOM_BED_ENTRY_X+(ROOM_CAT_BED_X-ROOM_BED_ENTRY_X)*
            (int)(cat->elapsed-ROOM_BED_START_MS)/(ROOM_BED_FRAMES*ROOM_BED_MS);
    }
    /* The bed is on the right beside the bookshelf. Stay on the walking
     * line to the near edge, then step over the front-left lip. */
    int foot_y = foot_x < ROOM_CAT_RUG ? 497 + (ROOM_CAT_RUG - foot_x) * 37 /
        (ROOM_CAT_RUG - ROOM_CAT_EDGE) : 497 - (foot_x - ROOM_CAT_RUG) * 65 /
        (ROOM_CAT_LAMP - ROOM_CAT_RUG);
    if (foot_x > ROOM_CAT_LAMP) {
        const int cross_x = ROOM_CAT_BED_X - ROOM_CAT_BED_STEP_MS / 18;
        const int t = foot_x > cross_x ? foot_x - cross_x : 0;
        const int step_x = ROOM_CAT_BED_X - cross_x;
        foot_y = 432 - t * (432 - ROOM_CAT_BED_Y) / step_x;
        if (walking) foot_y -= 36 * t * (step_x - t) / (step_x * step_x);
    }
    const unsigned w = sleeping ? LW_CAT_NAP_WIDTH : pet->width;
    const unsigned h = sleeping ? LW_CAT_NAP_HEIGHT : pet->height;
    const unsigned ax = sleeping ? LW_CAT_NAP_ANCHOR_X : pet->anchor_x;
    const unsigned ay = sleeping ? LW_CAT_NAP_ANCHOR_Y : pet->anchor_y;
    const int x = foot_x - (int)(left ? w - 1u - ax : ax);
    const int y = foot_y - (int)ay;
    /* Quantizing the sample coordinates by a few pixels avoids relighting an
     * unchanged sprite on every nudge; the exact contact still moves smoothly. */
    const int light_x = x & ~7, light_y = y & ~3;
    const lw_env_state_t *env = lw_v52_environment();
    const bool snow = (env && env->sky == LW_ENV_SKY_SNOW) || lw_v52_weather_art_is_snow(room.scene_image);
    const lw_light_scene_t scene = room_pet_lights(snow);
    const unsigned key = 1u + (unsigned)room.variant + (room.lamp_warm ? 4u : 0u) +
        (left ? 8u : 0u) + (snow ? 16u : 0u) + ((unsigned)room.visible_weather << 5) +
        (sleeping ? 256u : 0u);
    lw_file_cache_t *bed_cache=lw_v52_weather_art_cache();
    if (cat->phase==CAT_TO_BED && cat->authored_bed_entry && cat->elapsed<ROOM_BED_START_MS &&
        room.bed.clips[0].ready) {
        const size_t first=6u*room.bed.clips[0].w*room.bed.clips[0].h;
        (void)lw_file_cache_prefetch(bed_cache,room_bed_names[0],ROOM_BED_HEADER,first);
    }
    const bool entry=cat->phase==CAT_TO_BED && cat->authored_bed_entry && cat->elapsed>=ROOM_BED_START_MS;
    const unsigned bed_frame=sleeping ? (now-cat->nap_started)/ROOM_BED_MS%ROOM_BED_FRAMES :
                            entry ? (cat->elapsed-ROOM_BED_START_MS)/ROOM_BED_MS : 0u;
    lw_light_scene_t bed_light=scene;
    /* The basket is beside the bulb, but the cat sits inside its padded
     * rim. Preserve bounce and form normals without a direct-hot forehead. */
    bed_light.lamp[0].intensity=(uint16_t)(bed_light.lamp[0].intensity*3u/4u);
    const bool bed_drawn=(entry || sleeping) &&
        room_bed_draw(&room.bed,bed_cache,sleeping,bed_frame,&bed_light,key);
    /* A pending first sleep frame must not flash the generic fallback pose
     * between the two authored clips. Keep the final entry pose briefly. */
    const bool bed_handoff=sleeping && room.bed.shown && room.bed.which==0 &&
        room.bed.clips[1].ready && now-cat->nap_started<3u*ROOM_BED_MS;
    if (bed_drawn || bed_handoff) {
        visible(pet->object,false);
        lw_pet_shadow_hide(&pet->shadow);
        pet->present=true;
        pet->x=foot_x; pet->y=sleeping ? ROOM_CAT_BED_Y : foot_y;
        return;
    }
    if (room.bed.shown) {
        room_bed_hide(&room.bed,bed_cache);
        pet->present=false;
    }
    if (!pet->present || pet->light_key != key || pet->lit_frame != frame ||
        pet->light_x != light_x || pet->light_y != light_y) {
        const size_t span = (size_t)w * h * 3u;
        if (span > pet->frame_bytes) return;
        const uint8_t *source = (sleeping ? lw_cat_nap_pixels : pet->clip) + span * frame;
        const uint8_t *normals = !sleeping && pet->normals ? pet->normals + span * frame : NULL;
        if (!lw_lighting_rgb565a8(pet->lit, source, normals, w, h,
                                 light_x, light_y, left, &scene)) return;
        if (!pet->present || w != pet->image.header.w || h != pet->image.header.h) {
            if (pet->image.data) lv_image_cache_drop(&pet->image);
            pet->image = lw_pixel_rgb565_image(pet->lit, w, h, true);
            lv_image_set_src(pet->object, &pet->image);
            visible(pet->object, true);
            pet->present = true;
        } else {
            lv_image_cache_drop(&pet->image);
            lv_obj_invalidate(pet->object);
        }
        pet->light_key = key;
        pet->light_x = light_x;
        pet->light_y = light_y;
        pet->lit_frame = frame;
    }
    /* The low-energy bounce light does not cast a second silhouette. */
    if (foot_x > 880) lw_pet_shadow_hide(&pet->shadow);  /* The cushion has its own painted contact shade. */
    else lw_pet_shadow_update(&pet->shadow, foot_x, foot_y + 1, walking ? 25 : 23, 8, 0,
                              room.variant == ROOM_DARK ? 70 : 57, &scene, (1u << 0) | (1u << 2));
    pet->x = foot_x;
    pet->y = foot_y;
    if (lv_obj_get_x(pet->object) != x || lv_obj_get_y(pet->object) != y)
        lv_obj_set_pos(pet->object, x, y);
}

static void relight_room_actors(void)
{
    int x=PAIR_ANCHOR_X-PAIR_SOURCE_X, y=PAIR_ANCHOR_Y-PAIR_SOURCE_Y;
    lv_obj_t *object=room.pair_image;
    const lv_image_dsc_t *source=object ? &assets.default_pair : NULL;
    unsigned frame=0;
    if (room.winter.pin) {
        room_winter_t *w=&room.winter;
        x=(int)w->x; y=(int)w->y;
        object=w->object;
        frame=w->frame;
        source=&w->frames[w->count>=ROOM_WINTER_STREAM_MIN ? w->stream_slot : frame];
    } else if (room.active_clip) {
        object=lw_sprite_object(room.pair);
        frame=lw_sprite_frame(room.pair);
        source=lw_sprite_frame_source(room.pair,&x,&y);
    }
    const lw_env_state_t *env=lw_v52_environment();
    const unsigned key=room.variant==ROOM_DARK && room.scene_image && source ?
        1u | (room.lamp_warm ? 2u : 0u) |
        (env && env->sky==LW_ENV_SKY_SNOW ? 4u : 0u) : 0u;
    if (key) room_actor_light_apply(&room.pair_light,object,source,x,y,frame,key);
    else {
        if (room.pair_light.pixels) room_actor_light_reset(&room.pair_light,object,source);
        if (object && source && lv_image_get_src(object)!=source) lv_image_set_src(object,source);
    }
    room_actor_seat_contact(&room.seat_contact,key &&
        (room.winter.pin || !room.active_clip || room.active_clip==assets.idle_clip));
    for (unsigned i=0; i<2; ++i) {
        room_winter_blink_t *b=&room.winter.blink;
        const unsigned pose=b->shown[i];
        const lv_image_dsc_t *eye=pose ? &b->image[i][pose-1u] : NULL;
        if (key && eye)
            room_actor_light_apply(&room.eye_light[i],b->object[i],eye,
                (int)(room.winter.x+b->x[i]),(int)(room.winter.y+b->y[i])-(frame==i+1u),pose,key);
        else if (!key && room.eye_light[i].pixels)
            room_actor_light_reset(&room.eye_light[i],b->object[i],eye);
    }
}

static void motion_tick(lv_timer_t *timer)
{
    (void)timer;
    if (room.pause) return;
    if (room.dock_open && lv_tick_elaps(room.dock_opened) >= 6500) lw_v51_room_set_dock(false);
    if ((room.scene_pending || room.weather_pending) &&
        lv_tick_elaps(room.scene_polled) >= SCENE_POLL_MS) {
        room.scene_polled = lv_tick_get();
        paint_scene(room.target_variant);
    }
    /* Keep the visible plate and effect frames, but don't enqueue more frames
     * of the old weather until the new 1.17 MiB plate can be borrowed. A
     * completed prefetch is otherwise evictable before the next UI tick. */
    if (!lw_v52_effects_mounted()) lw_v52_effects_mount(room.container, false);
    lw_win_tick(&room.window, lv_tick_get());
    lw_v52_effects_room_window(room.window.amount > LW_WIN_MAX * 3 / 4);
    lw_v52_effects_snow_plate(lw_v52_weather_art_is_snow(room.scene_image));
    const lw_env_state_t presented = lw_v52_effects_present_weather(lw_v52_environment(), room.visible_weather,
                                                                    room.variant == ROOM_DARK);
    lw_v52_effects_room_wet_plate(room.scene_image, lw_v52_weather_art_is_loaded(room.scene_image) &&
                                  room.visible_weather >= LW_ENV_ART_RAIN);
    lw_win_outside_rain(&room.window, presented.rain >= 100u &&
                        presented.quality != LW_ENV_QUALITY_OFF, lv_tick_get());
    lw_v52_effects_update(&presented, room.scene_image != NULL,
                          !room.weather_pending || room.visible_weather == room.weather);
    if (lw_v6_active()) {
        drift_mote();
        room_pet_tick();
        return;
    }
    if (room.motion_suspended) {
        room.motion_suspended = false;
        /* The scene keeps the same waking pose after dark. This is a desk
         * ornament, not a bedroom: falling asleep on the sofa read as the
         * room being switched off. */
        request_pose(assets.idle_clip);
        room.pose_elapsed = 0;
        room.pose_updated = lv_tick_get();
    }
    room_winter_tick(lw_v52_environment());
    if (!room.winter.pin && !room.resident_shown && room.pair != NULL) {
        if (room.target_clip != assets.idle_clip && room.active_clip != room.target_clip &&
            lv_tick_elaps(room.pose_requested) >= REACTION_START_LIMIT_MS) {
            /* A missing frame must not block the next available reaction. */
            advance_reaction();
            request_pose(assets.idle_clip);
        }
        paint_pose();
        if (room.active_clip != NULL) {
            const uint32_t now = lv_tick_get();
            uint32_t step = now - room.pose_updated;
            room.pose_updated = now;
            if (step > 2 * ROOM_IDLE_TICK_MS) step = 2 * ROOM_IDLE_TICK_MS;
            /* Night no longer changes the people: same clip, same rate. What
             * changes after dusk is the light in the room, not the pair. */
            const uint32_t elapsed = room.pose_elapsed + step;
            const uint32_t duration = lw_sprite_duration(room.pair);
            /* Leave the reaction if an SD read stalls its playhead for too long. */
            if (room.active_clip != assets.idle_clip &&
                (elapsed >= duration ||
                 lv_tick_elaps(room.pose_requested) >= duration + 2u * REACTION_START_LIMIT_MS)) {
                if (room.target_clip != assets.idle_clip) request_pose(assets.idle_clip);
            } else if (lw_sprite_seek(room.pair, elapsed)) {
                room.pose_elapsed = elapsed;
            } else {
                /* Hold this playhead on an SD miss. Resuming at the wall
                 * clock could skip the missing pose or strand a whole reaction. */
                ++room.pair_holds;
            }
        }
    }
    room_resident_tick(lw_v52_environment());
    if (!room.resident_shown) {
        breathe_pair();
        relight_room_actors();
    } else {
        room_actor_seat_contact(&room.seat_contact, false);
    }
    /* Motes drift in the moonlight too: at night they are the only thing that
     * keeps the room from looking like a screenshot. */
    drift_mote();
    room_pet_tick();
}

void lw_v51_room_set_embedded(const uint8_t *background, size_t background_bytes,
                             const uint8_t *pair, size_t pair_bytes)
{
    embedded_room = background;
    embedded_room_size = background_bytes;
    embedded_pair = pair;
    embedded_pair_size = pair_bytes;
}

void lw_v51_room_set_fallback_root(const char *root)
{
    fallback_root = root;
}

bool lw_v51_room_mount(lv_obj_t *parent, const char *root, bool courtyard_available,
                       void (*action)(lw_v51_room_action_t))
{
    if (parent == NULL || room.container != NULL) return false;
    configure_assets(root);
    room.action = action;
    room.glass_style = LW_V51_GLASS_REFRACTED;
    room.container = panel(parent, 0, 0, ROOM_W, ROOM_H, 0x805742, LV_OPA_COVER, 0);
    lv_obj_add_flag(room.container, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(room.container, input, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(room.container, input, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(room.container, input, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(room.container, input, LV_EVENT_RELEASED, NULL);
    room.background = image(room.container, 0, 0, NULL);
    lw_v52_weather_art_start(root);
    lw_v52_effects_mount(room.container, false);
    room.window.object = image(room.container, LW_WIN_X, LW_WIN_Y, NULL);
    room.window.target = session_window_open;
    room.window.amount = session_window_open ? LW_WIN_MAX : 0;
    room.window.painted = -1;
    visible(room.window.object, false);
    lw_win_rain_bind(&room.window, room.container);
    for (int i = 0; i < ROOM_MOTES; ++i) {
        room.mote_x[i] = 242 + i * 33;
        room.mote_dx[i] = i % 2 ? -1 : 1;
        room.mote[i] = panel(room.container, room.mote_x[i], 210 + i * 66, 3, 3,
                             0xffeec4, (lv_opa_t)70, LV_RADIUS_CIRCLE);
    }
    room.photo = image(room.container, FRAME_X, FRAME_Y, NULL);
    visible(room.photo, false);
    draw_envelope();
#if LW_V51_COMPACT_WALL_CLOCK
    wall_clock_mount();
#else
    room.glass = lw_v51_glass_bind(room.container);
    if (!room.glass) {
        room.fallback_time = text(room.container, "--:--", &lw_font_88, 257, 48, 510, 0xfff4df);
        lv_obj_set_style_text_align(room.fallback_time, LV_TEXT_ALIGN_CENTER, 0);
    }
    room.date = text(room.container, "", &lw_font_18, 342, 3, 340, 0x51362d);
    lv_obj_set_style_text_align(room.date, LV_TEXT_ALIGN_CENTER, 0);
#endif
    room.next = text(room.container, "", &lw_font_18, 633, 155, 213, 0x51362d);
    lv_obj_set_height(room.next, lv_font_get_line_height(&lw_font_18) + 6);
    lv_obj_set_style_pad_hor(room.next, 7, 0);
    lv_obj_set_style_pad_top(room.next, 3, 0);
    lv_obj_set_style_radius(room.next, 5, 0);

    room.seat_contact.object=image(room.container,416,268,NULL);
    visible(room.seat_contact.object,false);
    if (!lw_v6_active() && assets.default_pair.data != NULL) {
        room.pair_image = image(room.container, PAIR_ANCHOR_X - PAIR_SOURCE_X,
                                PAIR_ANCHOR_Y - PAIR_SOURCE_Y, &assets.default_pair);
    }
    if (!lw_v6_active() && assets.pack_ready) {
        room.pair = lw_sprite_create(room.container, PAIR_ANCHOR_X, PAIR_ANCHOR_Y, LV_SCALE_NONE);
        if (room.pair != NULL) {
            lw_sprite_set_external_clock(room.pair, true);
            (void)lw_sprite_set_pixel_mode(room.pair);
            (void)lw_sprite_set_tight_bounds(room.pair);
            lw_sprite_set_read_ahead(room.pair, 3);
        }
    }
    room.book.prop = image(room.container, 0, 0, NULL);
    if (room.book.prop) visible(room.book.prop, false);
    for (unsigned i = 0; i < LW_RESIDENT_COUNT; ++i) {
        room.resident_object[i] = image(room.container, 0, 0, NULL);
        if (room.resident_object[i]) visible(room.resident_object[i], false);
    }
    room.winter.object = image(room.container, 0, 0, NULL);
    visible(room.winter.object, false);
    for (unsigned i = 0; i < 2; ++i) {
        room.winter.blink.object[i] = image(room.container, 0, 0, NULL);
        visible(room.winter.blink.object[i], false);
    }
    lw_v6_hall_plane(room.container);
    lw_pet_shadow_mount(&room.pet.shadow, room.container);
    room.pet.object = image(room.container, 0, 0, NULL);
    room.bed.object = image(room.container,0,0,NULL);
    visible(room.bed.object,false);
    if (room.pet.object != NULL) {
        visible(room.pet.object, false);
        room.pet.created = lv_tick_get();
    }
    if (courtyard_available)
        room.courtyard_entry = lw_scene_nav_create(room.container, false, open_courtyard);
    build_todo();
    build_dock();
    room.todo_count = TODO_LIMIT + 1; /* Force the first update for the empty state too. */
    room.motion = lv_timer_create(motion_tick, ROOM_IDLE_TICK_MS, NULL);
    return true;
}

void lw_v51_room_tick(const lw_ui_clock_t *clock, bool night)
{
    if (room.container == NULL || room.pause) return;
    paint_scene(variant_for(clock, night));
    char time[6] = "--:--";
    char date[96] = "请设置时间";
    if (clock != NULL && (clock->trusted || clock->stale) &&
        clock->hour < 24 && clock->minute < 60) {
        snprintf(time, sizeof(time), "%02u:%02u", clock->hour, clock->minute);
        const lw_date_t today = {clock->year, (int)clock->month, (int)clock->day};
        if (lw_date_valid(today)) {
            int index = (lw_days_from_civil(today.year, today.month, today.day) + 4) % 7;
            if (index < 0) index += 7;
#if LW_V51_COMPACT_WALL_CLOCK
            snprintf(date, sizeof(date), "%u月%u日 %s%s", clock->month, clock->day,
                     weekdays[index], clock->stale ? "\n待校时" : "");
#else
            snprintf(date, sizeof(date), "%u 月 %u 日  %s%s", clock->month, clock->day,
                     weekdays[index], clock->stale ? " · 待校时" : "");
#endif
        }
    }
#if LW_V51_COMPACT_WALL_CLOCK
    wall_clock_date(date);
#else
    label_text(room.date, date);
#endif
    if (strcmp(room.painted, time) != 0) {
        memcpy(room.painted, time, sizeof(time));
        if (room.glass) {
            const lv_image_dsc_t *scene = lv_image_get_src(room.background);
            const uint16_t *pixels = scene != NULL ? (const uint16_t *)scene->data : NULL;
            lw_v51_glass_paint(time, pixels, room.variant == ROOM_DARK, room.glass_style);
        } else {
#if LW_V51_COMPACT_WALL_CLOCK
            wall_clock_finish(room.glass_style);
#endif
            label_text(room.fallback_time, time);
        }
    }
    update_todo();
    char upcoming[192];
    if (clock != NULL && clock->trusted && lw_v5_reminders_summary(upcoming, sizeof(upcoming))) {
        const bool repeated = room_reminder_repeated(upcoming);
        if (!repeated) label_text(room.next, upcoming);
        visible(room.next, !repeated);
    } else {
        visible(room.next, false);
    }
}

void lw_v51_room_pause(bool pause)
{
    /* Pause only on the real screen-blank path (not under translucent UI).
     * Existing worker requests can finish; no new polls/reads or invalidations
     * are driven by this room timer until the screen wakes. */
    if (room.container == NULL || room.pause == pause) return;
    room.pause = pause;
    if (pause) {
        room_resident_cancel_decisions();
        lw_book_abort(&room.book.act);
    }
    const uint32_t now = lv_tick_get();
    if (pause) {
        room.motion_suspended = true;
        room.suspended_at = now;
        if (room.motion != NULL) lv_timer_pause(room.motion);
    } else {
        const uint32_t suspended = now - room.suspended_at;
        lw_v52_effects_rebase(suspended);
        room.motion_clock_offset += suspended;
        room.pet.created += suspended;
        room.pet.updated = room.mote_updated = room.pose_updated = room.resident_updated = now;
        if (room.motion != NULL) {
            lv_timer_reset(room.motion);
            lv_timer_resume(room.motion);
        }
    }
}

void lw_v51_room_set_lamp_warm(bool warm)
{
    room.lamp_warm = warm;
}

bool lw_v51_room_pet_position(int *x, int *y)
{
    if (!room.pet.present) return false;
    if (x) *x = room.pet.x;
    if (y) *y = room.pet.y;
    return true;
}

bool lw_v51_room_cat_napping(void)
{
    return room.pet.present && lw_v52_cat_life.phase == CAT_NAPPING;
}

bool lw_v51_room_pet_has_normal_map(void)
{
    return room.bed.shown ||
        (room.pet.present && lw_v52_cat_life.phase != CAT_NAPPING && room.pet.normals != NULL);
}

int lw_v51_room_cat_bed_motion(void)
{
    return room.bed.shown ? room.bed.which+1 : 0;
}


void lw_v51_room_photo(const lv_image_dsc_t *photo)
{
    if (room.photo == NULL) return;
    if (photo == NULL || photo->data == NULL || photo->header.cf != LV_COLOR_FORMAT_RGB565 ||
        photo->header.w == 0 || photo->header.h == 0) {
        visible(room.photo, false);
        return;
    }
    if (room.thumbnail_pixels == NULL) {
        room.thumbnail_pixels = lw_pixel_alloc(FRAME_W * FRAME_H * 2u);
        if (room.thumbnail_pixels == NULL) return;
        room.thumbnail = lw_pixel_rgb565_image((const uint8_t *)room.thumbnail_pixels, FRAME_W, FRAME_H, false);
        lv_image_set_src(room.photo, &room.thumbnail);
    }
    unsigned crop_w = photo->header.w;
    unsigned crop_h = photo->header.h;
    if (crop_w * FRAME_H > crop_h * FRAME_W) crop_w = crop_h * FRAME_W / FRAME_H;
    else crop_h = crop_w * FRAME_H / FRAME_W;
    if (!crop_w) crop_w = 1;
    if (!crop_h) crop_h = 1;
    const unsigned left = (photo->header.w - crop_w) / 2;
    const unsigned top = (photo->header.h - crop_h) / 2;
    for (unsigned y = 0; y < FRAME_H; ++y) {
        const unsigned source_y = top + y * crop_h / FRAME_H;
        const uint16_t *row = (const uint16_t *)(photo->data + source_y * photo->header.stride);
        for (unsigned x = 0; x < FRAME_W; ++x) {
            room.thumbnail_pixels[y * FRAME_W + x] = row[left + x * crop_w / FRAME_W];
        }
    }
    visible(room.photo, true);
    lv_obj_invalidate(room.photo);
}

void lw_v51_room_clock_style(lw_v51_glass_style_t style)
{
    if (room.container == NULL || style > LW_V51_GLASS_SOFT || room.glass_style == style) return;
    room.glass_style = style;
    room.painted[0] = '\0';
    lw_ui_clock_t clock;
    const bool read = lw_ui_clock_read(&clock);
    lw_v51_room_tick(read ? &clock : NULL, room.variant == ROOM_DARK);
}

void lw_v51_room_set_dock(bool show)
{
    if (room.dock == NULL) return;
    if (show) room.dock_opened = lv_tick_get();
    if (room.dock_open == show) return;
    settle_dock(show, DOCK_PREVIEW_TRAVEL);
}

bool lw_v51_room_dock_visible(void) { return room.dock_open; }
bool lw_v51_room_dock_position(int *translate_y)
{
    if (!room.dock || lv_obj_has_flag(room.dock, LV_OBJ_FLAG_HIDDEN)) return false;
    if (translate_y) *translate_y = lv_obj_get_style_translate_y(room.dock, 0);
    return true;
}
void lw_v51_room_residents_occlude(bool occluded)
{
    if (!room.container || room.resident_occluded == occluded) return;
    room.resident_occluded = occluded;
    room.resident_updated = lv_tick_get();
    if (occluded) {
        room_resident_cancel_decisions();
        lw_book_abort(&room.book.act);
    }
}

bool lw_v51_room_resident_head(unsigned actor, int16_t *x, int16_t *y)
{
    if (!room.resident_shown || room.resident_occluded || actor >= LW_RESIDENT_COUNT || !room.resident_object[actor] ||
        !room.resident_image[actor][room.resident_slot[actor]].data) return false;
    if (x) *x = resident_motion.actors[actor].pose.feet.x;
    if (y) *y = (int16_t)lv_obj_get_y(room.resident_object[actor]);
    return true;
}

#ifndef ESP_PLATFORM
bool lw_v51_room_resident_state(unsigned role, int *x, int *y, unsigned *phase)
{
    if (!room.resident_shown || role >= LW_RESIDENT_COUNT) return false;
    const lw_resident_pose_t *pose = &resident_motion.actors[role].pose;
    if (x) *x = pose->feet.x;
    if (y) *y = pose->feet.y;
    if (phase) *phase = (unsigned)pose->phase;
    return true;
}
#endif

void lw_v51_room_decision_enable(unsigned role, bool enabled)
{
    if (role >= LW_RESIDENT_COUNT) return;
    resident_decision_enabled[role] = enabled;
    if (!enabled) lw_resident_decision_cancel(&resident_motion, role);
}

bool lw_v51_room_decision_begin(unsigned role, lw_resident_decision_query_t *out)
{
    unsigned context;
    if (role >= LW_RESIDENT_COUNT || !resident_decision_enabled[role] ||
        !room.resident_shown || resident_decision_sequence == UINT32_MAX ||
        !room_resident_get_context(lw_v52_environment(), &context)) return false;
    if (context != resident_decision_context) {
        room_resident_cancel_decisions();
        resident_decision_context = context;
    }
    const uint32_t id = resident_decision_sequence + 1u;
    if (!lw_resident_decision_begin(&resident_motion, role, id, lv_tick_get(), out)) return false;
    resident_decision_sequence = id;
    return true;
}

bool lw_v51_room_decision_accept(unsigned role, uint32_t id, lw_resident_activity_t action)
{
    unsigned context;
    if (role >= LW_RESIDENT_COUNT || !resident_decision_enabled[role] || !room.resident_shown ||
        !room_resident_get_context(lw_v52_environment(), &context) ||
        context != resident_decision_context) return false;
    return lw_resident_decision_accept(&resident_motion, role, id, lv_tick_get(), action);
}

bool lw_v51_room_has_pair(void)
{
    return room.winter.pin || room.active_clip != NULL || room.pair_image != NULL;
}

lw_outfit_t lw_v51_room_outfit(void) { return room.winter.pin ? room.winter.outfit : LW_OUTFIT_BASE; }
bool lw_v51_room_winter_visible(void) { return room.winter.pin != NULL; }
unsigned lw_v51_room_winter_frame(void) { return room.winter.pin ? room.winter.frame : 0u; }
unsigned lw_v51_room_winter_frame_count(void) { return room.winter.pin ? room.winter.count : 0u; }
unsigned lw_v51_room_winter_blink(unsigned role)
{
    return role < 2u ? room.winter.blink.shown[role] : 0u;
}
bool lw_v51_room_has_full_scene(void) { return room.using_full_scene; }
const char *lw_v51_room_reaction_asset(void)
{
    return room.active_clip != NULL && room.active_clip != assets.idle_clip ? room.active_clip->asset_id : NULL;
}
unsigned lw_v51_room_pair_frame(void) { return room.active_clip != NULL ? lw_sprite_frame(room.pair) : 0; }
bool lw_v51_room_pair_relit(void)
{
    return room.pair_light.object && lv_image_get_src(room.pair_light.object)==&room.pair_light.image;
}
uint32_t lw_v51_room_pair_holds(void) { return room.pair_holds; }

/* The room keeps its entries inside the scene, so there is no widget per action.
 * These transparent, non-clickable rectangles mark where each action is tapped:
 * touches still reach room.container (the proxies never claim them), but callers
 * that need real geometry - the native test taps a control's centre - get a box
 * that matches the hit test in tap_at(). */
lv_obj_t *lw_v51_room_control(lw_v51_room_action_t action)
{
    if (action < LW_V51_ROOM_ALBUM || action > LW_V51_ROOM_DIARY) return NULL;
    if (room.container == NULL) return NULL;
    if (action == LW_V51_ROOM_COURTYARD) return room.courtyard_entry;
    if (action == LW_V51_ROOM_DIARY && !room.dock_open) return NULL;
    if (room.proxy[action] == NULL) {
        int x = 0, y = 0, w = 0, h = 0;
        switch (action) {
        case LW_V51_ROOM_ALBUM: x = 401; y = 126; w = 130; h = 30; break;
        case LW_V51_ROOM_NIGHT: x = 745; y = 108; w = 94; h = 254; break;
        case LW_V51_ROOM_LETTER: x = 160; y = 258; w = 103; h = 104; break;
        case LW_V51_ROOM_MEMOIR: x = 849; y = 140; w = 165; h = 228; break;
        case LW_V51_ROOM_CLOCK:
            x = LW_V51_CLOCK_X; y = LW_V51_CLOCK_Y; w = LW_V51_CLOCK_W; h = LW_V51_CLOCK_H;
            break;
        case LW_V51_ROOM_REMINDERS:
            x = TODO_X; y = TODO_Y; w = TODO_W;
            h = 44 + (int)TODO_LIMIT * TODO_ROW_H;
            break;
        case LW_V51_ROOM_CONTROL: x = 932; y = 0; w = 90; h = 44; break;
        case LW_V51_ROOM_SETTINGS:
        case LW_V51_ROOM_DIARY:
            for (unsigned i = 0; i < DOCK_COUNT; ++i) {
                if (dock_items[i].action != action) continue;
                x = DOCK_X + DOCK_INSET + (int)i * DOCK_ITEM_W;
                y = DOCK_Y; w = DOCK_ITEM_W; h = DOCK_H;
                break;
            }
            break;
        case LW_V51_ROOM_TOUCH: x = 462; y = 565; w = 100; h = 35; break;
        default: return NULL;
        }
        lv_obj_t *proxy = lv_obj_create(room.container);
        if (proxy == NULL) return NULL;
        lv_obj_remove_style_all(proxy);
        lv_obj_remove_flag(proxy, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(proxy, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_pos(proxy, x, y);
        lv_obj_set_size(proxy, w, h);
        room.proxy[action] = proxy;
    }
    return room.proxy[action];
}

void lw_v51_room_unmount(void)
{
    if (room.container == NULL) return;
    if (room.motion != NULL) lv_timer_delete(room.motion);
    if (room.thumbnail.data != NULL) {
        lv_image_set_src(room.photo, NULL);
        lv_image_cache_drop(&room.thumbnail);
    }
    lw_v51_glass_clear();
    room_actor_light_reset(&room.pair_light,NULL,NULL);
    for (unsigned i=0; i<2; ++i) room_actor_light_reset(&room.eye_light[i],NULL,NULL);
    if (room.seat_contact.pixels) {
        lv_image_set_src(room.seat_contact.object,NULL);
        lv_image_cache_drop(&room.seat_contact.image);
        free(room.seat_contact.pixels);
    }
    lw_win_release(&room.window);
    lw_v52_effects_unmount();
    if (room.pet.image.data) {
        lv_image_set_src(room.pet.object, NULL);
        lv_image_cache_drop(&room.pet.image);
    }
    room_winter_release(&room.winter);
    room_resident_release();
    lw_file_cache_t *pet_cache = lw_v52_weather_art_cache();
    room_bed_release(&room.bed,pet_cache);
    lw_file_cache_unborrow(pet_cache, room.pet.normal_pin);
    lw_file_cache_unborrow(pet_cache, room.pet.clip);
    lw_pet_shadow_release(&room.pet.shadow);
    free(room.pet.lit);
    lv_obj_delete(room.container);
    lw_v52_weather_art_stop();
#ifdef ESP_PLATFORM
    release_scene(room.scene_image);
#endif
    free(room.thumbnail_pixels);
    memset(&room, 0, sizeof(room));
}

void lw_v51_room_shutdown(void)
{
    lw_v51_room_unmount();
    resident_initialized = false;
    book_visit_used = false;
    memset(&room_events, 0, sizeof(room_events));
    memset(resident_decision_enabled, 0, sizeof(resident_decision_enabled));
    lw_v52_cat_life = (lw_cat_life_t){0};
    session_window_open = false;
    lw_v52_weather_art_shutdown();
    if (!assets.configured) return;
    if (assets.pack_ready) (void)lw_pack_registry_reset();
    for (unsigned i = 0; i < ROOM_VARIANTS; ++i) {
#ifdef ESP_PLATFORM
        release_scene(&assets.scenes[i].image);
#else
        if (assets.scenes[i].image.data != NULL) lv_image_cache_drop(&assets.scenes[i].image);
        free(assets.scenes[i].allocated);
#endif
    }
    if (assets.pair_cache != NULL && assets.pair_cache != assets.scene_cache) lw_file_cache_close(assets.pair_cache);
    if (assets.scene_cache != NULL) lw_file_cache_close(assets.scene_cache);
    if (assets.default_room.data != NULL) lv_image_cache_drop(&assets.default_room);
    if (assets.default_pair.data != NULL) lv_image_cache_drop(&assets.default_pair);
    memset(&assets, 0, sizeof(assets));
}


void lw_v51_room_life_react(void)
{
    /* Public plates may have no couple reaction clip. Never move a seated
     * sprite as if it were a walk cycle or overwrite an in-flight tap. */
    if (!room.container || room.pause || room.winter.pin || !room_resident_can_react() || !room.pair || !assets.reaction_count ||
        room.target_clip != assets.idle_clip ||
        (room.active_clip && room.active_clip != assets.idle_clip)) return;
    request_pose(assets.reactions[room.next_reaction]);
}

unsigned lw_v51_room_window_fraction(void) { return (unsigned)room.window.amount; }

bool lw_v51_room_has_weather_scene(void)
{
    return lw_v52_weather_art_is_loaded(room.scene_image);
}
