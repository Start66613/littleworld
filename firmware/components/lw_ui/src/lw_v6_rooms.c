/* Native room loading, camera layer and object input. SPDX-License-Identifier: MIT */
#include "lw_v6_rooms.h"
#include "lw_v6_rooms_assets.h"
#include "lw_v6_rooms_fixtures.h"
#include "lw_pixel_utils.h"
#include "src/misc/cache/instance/lv_image_cache.h"

#include <stdlib.h>
#include <string.h>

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

enum { ROOT_CAPACITY = 352, FADE_MS = 580, NOTE_MS = 2150 };
LV_FONT_DECLARE(lw_v6_rooms_font);

#ifdef _WIN32
typedef volatile LONG room_atomic_t;
static void atomic_setup(room_atomic_t *at, unsigned value) { *at = (LONG)value; }
static unsigned atomic_get(room_atomic_t *at) { return (unsigned)InterlockedCompareExchange(at, 0, 0); }
static unsigned atomic_swap(room_atomic_t *at, unsigned value) { return (unsigned)InterlockedExchange(at, (LONG)value); }
static unsigned atomic_release(room_atomic_t *at) { return (unsigned)InterlockedDecrement(at); }
#else
typedef atomic_uint room_atomic_t;
static void atomic_setup(room_atomic_t *at, unsigned value) { atomic_init(at, value); }
static unsigned atomic_get(room_atomic_t *at) { return atomic_load_explicit(at, memory_order_acquire); }
static unsigned atomic_swap(room_atomic_t *at, unsigned value) { return atomic_exchange_explicit(at, value, memory_order_acq_rel); }
static unsigned atomic_release(room_atomic_t *at) { return atomic_fetch_sub_explicit(at, 1, memory_order_acq_rel) - 1u; }
#endif

/* Only the worker reads files and writes decoded pixels. Refcounts make
 * cancellation safe even if the scene is closed during a blocked TF read. */
typedef struct {
    char root[ROOT_CAPACITY];
    lw_v6_room_asset_key_t key;
    lw_v6_room_pixels_t pixels;
    room_atomic_t refs, stage, canceled;
} room_request_t;

typedef struct {
    lw_v6_room_pixels_t pixels;
    lv_image_dsc_t base, table;
} room_plate_t;

typedef struct {
    lw_v6_room_target_t target;
    int16_t x, y, w, h;
    const char *hint;
} room_hotspot_t;

static const room_hotspot_t kitchen_hotspots[] = {
    {LW_V6_ROOM_LEFT_DOOR,   39, 111, 104, 385,  NULL},
    {LW_V6_ROOM_RIGHT_DOOR, 852,  94, 113, 403,  NULL},
    {LW_V6_ROOM_FRIDGE,     693, 224,  99, 175, "冰箱"},
    {LW_V6_ROOM_STOVE,      190, 268, 111, 177, "灶台"},
    {LW_V6_ROOM_COUNTER,    522, 168, 162, 172, "食材与厨具"},
    {LW_V6_ROOM_SINK,       366, 308, 111, 133, "水槽"},
    {LW_V6_ROOM_TABLE,      557, 403, 300, 154, "两人餐桌"},
    {LW_V6_ROOM_WINDOW,     351, 133, 147, 147, "看窗外"},
};

static const room_hotspot_t bedroom_hotspots[] = {
    {LW_V6_ROOM_LEFT_DOOR,   15,  85,  92, 414,  NULL},
    {LW_V6_ROOM_BATH_DOOR,  146, 127, 106, 268, "浴室暂未开放"},
    {LW_V6_ROOM_BED_SIDE,   253, 219, 320, 239, "床边休息"},
    {LW_V6_ROOM_WARDROBE,  681, 107, 107, 260, "整理衣着"},
    {LW_V6_ROOM_STORAGE,   942, 409,  82,  87, "收纳箱"},
    {LW_V6_ROOM_WINDOW,    861,  79, 136, 244, "看窗外"},
};

static room_atomic_t worker_busy;
static struct {
    char root[ROOT_CAPACITY];
    room_request_t *request;
    lw_v6_room_asset_key_t key;
    lw_v6_room_lighting_t lighting;
    lw_v6_room_load_t status;
    uint32_t started;
} preparation;

static struct {
    char resource_root[ROOT_CAPACITY];
    lw_v6_space_t room;
    lw_v6_room_lighting_t lighting;
    room_request_t *refresh;
    lw_v6_room_asset_key_t unavailable_key;
    lw_v6_room_route_cb_t route;
    void *route_user;
    lv_obj_t *scene, *behind, *props, *front, *controls;
    lv_obj_t *base[2], *table[2];
    lv_obj_t *targets[LW_V6_ROOM_TARGET_COUNT];
    lv_obj_t *note, *note_text;
    lv_timer_t *note_timer;
    room_plate_t plate[2];
    unsigned slot;
    uint32_t load_ms;
    bool fading, unavailable;
} view;

static struct {
    lw_v6_room_interact_cb_t action;
    lw_v6_room_lamp_cb_t lamp;
    void *user;
    const lv_font_t *font;
} input;

static bool room_supported(lw_v6_space_t room)
{
    return room == LW_V6_SPACE_KITCHEN || room == LW_V6_SPACE_BEDROOM;
}

static void request_release(room_request_t *request)
{
    if (request == NULL || atomic_release(&request->refs) != 0) return;
    lw_v6_room_asset_free(&request->pixels);
    free(request);
}

static void request_cancel(room_request_t **location)
{
    if (location == NULL || *location == NULL) return;
    room_request_t *request = *location;
    *location = NULL;
    (void)atomic_swap(&request->canceled, 1u);
    request_release(request);
}

static bool request_canceled(void *context)
{
    room_request_t *request = context;
    return atomic_get(&request->canceled) != 0u;
}

#ifdef ESP_PLATFORM
static void room_worker(void *context)
#elif defined(_WIN32)
static DWORD WINAPI room_worker(void *context)
#else
static void *room_worker(void *context)
#endif
{
    room_request_t *request = context;
    const lw_v6_room_load_t result = lw_v6_room_asset_read(request->root, request->key, lw_pixel_alloc,
                                                         request_canceled, request, &request->pixels);
    (void)atomic_swap(&request->stage, (unsigned)result);
    request_release(request);
    (void)atomic_swap(&worker_busy, 0);
#ifdef ESP_PLATFORM
    vTaskDeleteWithCaps(NULL);
#elif defined(_WIN32)
    return 0;
#else
    return NULL;
#endif
}

static lw_v6_room_load_t request_start(room_request_t **destination, const char *root,
                                       lw_v6_room_asset_key_t key)
{
    if (atomic_swap(&worker_busy, 1u) != 0) return LW_V6_ROOM_LOAD_PENDING;
    room_request_t *request = calloc(1, sizeof(*request));
    if (request == NULL) {
        (void)atomic_swap(&worker_busy, 0);
        return LW_V6_ROOM_LOAD_MEMORY;
    }
    memcpy(request->root, root, strlen(root) + 1u);
    request->key = key;
    atomic_setup(&request->refs, 2u);
    atomic_setup(&request->canceled, 0u);
    atomic_setup(&request->stage, (unsigned)LW_V6_ROOM_LOAD_PENDING);
    *destination = request;
#ifdef ESP_PLATFORM
    /* As for book I/O, keep transient SD worker stacks out of internal RAM. */
    if (xTaskCreateWithCaps(room_worker, "lw_rooms", 6144, request, 3, NULL,
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS)
        return LW_V6_ROOM_LOAD_PENDING;
    ESP_LOGE("lw_scene", "worker creation failed: lw_v6_rooms");
#elif defined(_WIN32)
    HANDLE thread = CreateThread(NULL, 0, room_worker, request, 0, NULL);
    if (thread != NULL) {
        CloseHandle(thread);
        return LW_V6_ROOM_LOAD_PENDING;
    }
#else
    pthread_t thread;
    if (pthread_create(&thread, NULL, room_worker, request) == 0) {
        (void)pthread_detach(thread);
        return LW_V6_ROOM_LOAD_PENDING;
    }
#endif
    *destination = NULL;
    request_release(request);
    request_release(request);
    (void)atomic_swap(&worker_busy, 0);
    return LW_V6_ROOM_LOAD_MEMORY;
}

static lw_v6_room_pixels_t request_take(room_request_t **location)
{
    room_request_t *request = *location;
    lw_v6_room_pixels_t pixels = request->pixels;
    request->pixels = (lw_v6_room_pixels_t){0};
    *location = NULL;
    request_release(request);
    return pixels;
}

static void service_preparation(void)
{
    if (preparation.status != LW_V6_ROOM_LOAD_PENDING) return;
    if (preparation.request != NULL) {
        preparation.status = (lw_v6_room_load_t)atomic_get(&preparation.request->stage);
        if (preparation.status != LW_V6_ROOM_LOAD_PENDING && preparation.status != LW_V6_ROOM_LOAD_READY)
            request_cancel(&preparation.request);
    } else if (!view.fading) {
        preparation.status = request_start(&preparation.request, preparation.root, preparation.key);
    }
}

bool lw_v6_rooms_prepare(lw_v6_space_t room, const char *resource_root,
                         const lw_v6_room_lighting_t *lighting)
{
    if (!room_supported(room) || resource_root == NULL || lighting == NULL || !resource_root[0] ||
        strlen(resource_root) >= sizeof(preparation.root)) return false;
    const lw_v6_room_asset_key_t key = lw_v6_room_asset_key(room, lighting);
    if ((preparation.status == LW_V6_ROOM_LOAD_PENDING || preparation.status == LW_V6_ROOM_LOAD_READY) &&
        lw_v6_room_asset_key_equal(key, preparation.key) && strcmp(resource_root, preparation.root) == 0) {
        preparation.lighting = *lighting;
        service_preparation();
        return true;
    }
    lw_v6_rooms_cancel_prepare();
    request_cancel(&view.refresh);
    memcpy(preparation.root, resource_root, strlen(resource_root) + 1u);
    preparation.key = key;
    preparation.lighting = *lighting;
    preparation.started = lv_tick_get();
    preparation.status = LW_V6_ROOM_LOAD_PENDING;
    service_preparation();
    return true;
}

lw_v6_room_load_t lw_v6_rooms_load_status(lw_v6_space_t room)
{
    if (preparation.key.room != room) return LW_V6_ROOM_LOAD_IDLE;
    service_preparation();
    return preparation.status;
}

bool lw_v6_rooms_ready(lw_v6_space_t room)
{
    return lw_v6_rooms_load_status(room) == LW_V6_ROOM_LOAD_READY;
}

void lw_v6_rooms_cancel_prepare(void)
{
    request_cancel(&preparation.request);
    memset(&preparation, 0, sizeof(preparation));
}

static lv_obj_t *layer(lv_obj_t *parent, int x, int y, int width, int height)
{
    lv_obj_t *object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    return object;
}

static lv_obj_t *picture(lv_obj_t *parent, int x, int y)
{
    lv_obj_t *object = lv_image_create(parent);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(object, x, y);
    lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    return object;
}

#include "lw_v6_kitchen_floor.inc"
#include "lw_v6_window_weather.inc"

static void unbind_plate(unsigned index)
{
    kitchen_sun_release(index);
    inset_release(index);
    room_plate_t *plate = &view.plate[index];
    if (plate->pixels.base) {
        lv_obj_add_flag(view.base[index], LV_OBJ_FLAG_HIDDEN);
        lv_image_set_src(view.base[index], NULL);
        lv_image_cache_drop(&plate->base);
    }
    if (plate->pixels.table) {
        lv_obj_add_flag(view.table[index], LV_OBJ_FLAG_HIDDEN);
        lv_image_set_src(view.table[index], NULL);
        lv_image_cache_drop(&plate->table);
    }
    lw_v6_room_asset_free(&plate->pixels);
}

static void shade_plate(unsigned index)
{
    kitchen_sun_apply(index);
    inset_apply(index);
    const lv_opa_t shade = lw_v6_room_weather_shade(view.lighting.weather);
    const lv_color_t color = lv_color_hex(view.lighting.weather == LW_WEATHER_SNOW ? 0xaab6c3 : 0x555265);
    lv_obj_set_style_image_recolor(view.base[index], color, LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(view.base[index], shade, LV_PART_MAIN);
    if (view.plate[index].pixels.table) {
        lv_obj_set_style_image_recolor(view.table[index], color, LV_PART_MAIN);
        lv_obj_set_style_image_recolor_opa(view.table[index], shade, LV_PART_MAIN);
    }
}

static void set_opacity(unsigned index, lv_opa_t opacity)
{
    lv_obj_set_style_image_opa(view.base[index], opacity, LV_PART_MAIN);
    if (view.plate[index].pixels.table)
        lv_obj_set_style_image_opa(view.table[index], opacity, LV_PART_MAIN);
}

static void bind_plate(unsigned index, lw_v6_room_pixels_t pixels, lv_opa_t opacity)
{
    room_plate_t *plate = &view.plate[index];
    plate->pixels = pixels;
    plate->base = lw_pixel_rgb565_image(pixels.base, LW_V6_ROOM_WIDTH, LW_V6_ROOM_HEIGHT, false);
    lv_image_set_src(view.base[index], &plate->base);
    if (pixels.table) {
        plate->table = lw_pixel_rgb565_image(pixels.table, LW_V6_ROOM_TABLE_W, LW_V6_ROOM_TABLE_H, true);
        lv_image_set_src(view.table[index], &plate->table);
    }
    shade_plate(index);
    set_opacity(index, opacity);
    lv_obj_remove_flag(view.base[index], LV_OBJ_FLAG_HIDDEN);
    if (pixels.table) lv_obj_remove_flag(view.table[index], LV_OBJ_FLAG_HIDDEN);
}

static void note_expiry(lv_timer_t *timer)
{
    view.note_timer = NULL;
    if (view.note) lv_obj_add_flag(view.note, LV_OBJ_FLAG_HIDDEN);
    lv_timer_delete(timer);
}

static void note_show(const char *text)
{
    if (view.note == NULL || text == NULL) return;
    if (view.note_timer == NULL) {
        view.note_timer = lv_timer_create(note_expiry, NOTE_MS, NULL);
        if (view.note_timer == NULL) return;
    } else {
        lv_timer_reset(view.note_timer);
    }
    lv_label_set_text(view.note_text, text);
    lv_obj_remove_flag(view.note, LV_OBJ_FLAG_HIDDEN);
}

static const char *hint_for(lw_v6_room_target_t target)
{
    const room_hotspot_t *hotspots = view.room == LW_V6_SPACE_KITCHEN ? kitchen_hotspots : bedroom_hotspots;
    const unsigned count = view.room == LW_V6_SPACE_KITCHEN ?
        sizeof(kitchen_hotspots) / sizeof(kitchen_hotspots[0]) :
        sizeof(bedroom_hotspots) / sizeof(bedroom_hotspots[0]);
    for (unsigned i = 0; i < count; ++i)
        if (hotspots[i].target == target) return hotspots[i].hint;
    return NULL;
}

static void input_target(lv_event_t *event)
{
    const lw_v6_room_target_t target = (lw_v6_room_target_t)(uintptr_t)lv_event_get_user_data(event);
    lw_v6_space_t destination;
    if (lw_v6_rooms_destination(view.room, target, &destination)) {
        if (view.route) view.route(destination, view.route_user);
        return;
    }
    if (lw_v6_rooms_fixtures_interact(target)) {
        lv_obj_add_flag(view.note, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    note_show(hint_for(target));
    if (input.action != NULL) input.action(target, input.user);
}

static void input_lamp(lv_event_t *event)
{
    (void)event;
    if (input.lamp != NULL) input.lamp(!view.lighting.lamp_on, input.user);
}

static lv_obj_t *touch_region(lv_obj_t *parent, int x, int y, int w, int h,
                              lv_event_cb_t callback, void *data)
{
    lv_obj_t *button = layer(parent, x, y, w, h);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(button, callback, LV_EVENT_SHORT_CLICKED, data);
    return button;
}

static const lv_font_t *room_font(void) { return input.font != NULL ? input.font : &lw_v6_rooms_font; }

static void plate_style(lv_obj_t *object)
{
    lv_obj_set_style_bg_color(object, lv_color_hex(0x3a2927), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(object, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_radius(object, 10, LV_PART_MAIN);
    lv_obj_set_style_border_color(object, lv_color_hex(0xd7b890), LV_PART_MAIN);
    lv_obj_set_style_border_width(object, 1, LV_PART_MAIN);
    lv_obj_set_style_border_opa(object, LV_OPA_60, LV_PART_MAIN);
}

static lv_obj_t *plate_caption(lv_obj_t *parent, const char *text)
{
    lv_obj_t *caption = lv_label_create(parent);
    lv_obj_remove_flag(caption, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_color(caption, lv_color_hex(0xffefd8), LV_PART_MAIN);
    lv_obj_set_style_text_font(caption, room_font(), LV_PART_MAIN);
    lv_label_set_text(caption, text);
    lv_obj_center(caption);
    return caption;
}

static void door_badge(lw_v6_room_target_t target, bool right, const char *label)
{
    lv_obj_t *button = touch_region(view.controls, right ? 885 : 29, 544, 112, 42,
                                   input_target, (void *)(uintptr_t)target);
    plate_style(button);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x75553f), LV_STATE_PRESSED);
    (void)plate_caption(button, label);
}

static void controls_create(void)
{
    const bool kitchen = view.room == LW_V6_SPACE_KITCHEN;
    const room_hotspot_t *hotspots = kitchen ? kitchen_hotspots : bedroom_hotspots;
    const unsigned count = kitchen ? sizeof(kitchen_hotspots) / sizeof(kitchen_hotspots[0]) :
                                     sizeof(bedroom_hotspots) / sizeof(bedroom_hotspots[0]);
    view.controls = layer(view.scene, 0, 0, LW_V6_ROOM_WIDTH, LW_V6_ROOM_HEIGHT);
    for (unsigned i = 0; i < count; ++i) {
        const room_hotspot_t *hotspot = &hotspots[i];
        view.targets[hotspot->target] = touch_region(view.controls, hotspot->x, hotspot->y, hotspot->w, hotspot->h,
                                                    input_target, (void *)(uintptr_t)hotspot->target);
    }
    door_badge(LW_V6_ROOM_LEFT_DOOR, false, kitchen ? "< 客厅" : "< 厨房");
    if (kitchen) door_badge(LW_V6_ROOM_RIGHT_DOOR, true, "卧室 >");
    if (kitchen) (void)touch_region(view.controls, 590, 37, 77, 126, input_lamp, NULL);
    else (void)touch_region(view.controls, 562, 102, 90, 88, input_lamp, NULL);

    view.note = layer(view.controls, 362, 27, 300, 46);
    plate_style(view.note);
    view.note_text = plate_caption(view.note, "");
    lv_obj_add_flag(view.note, LV_OBJ_FLAG_HIDDEN);
}

#include "lw_v6_bedside_art.inc"

static void scene_deleted(lv_event_t *event)
{
    (void)event;
    (void)lv_anim_delete(view.scene, NULL);
    if (view.note_timer != NULL) lv_timer_delete(view.note_timer);
    bedside_art_unmount();
    lw_v6_rooms_fixtures_unmount();
    request_cancel(&view.refresh);
    unbind_plate(0);
    unbind_plate(1);
    memset(&view, 0, sizeof(view));
}

bool lw_v6_rooms_mount(lv_obj_t *parent, lw_v6_space_t room, lw_v6_room_route_cb_t route, void *user)
{
    if (parent == NULL || !lw_v6_rooms_ready(room)) return false;
    lw_v6_rooms_unmount();

    view.room = room;
    view.lighting = preparation.lighting;
    view.route = route;
    view.route_user = user;
    view.load_ms = lv_tick_elaps(preparation.started);
    memcpy(view.resource_root, preparation.root, strlen(preparation.root) + 1u);
    lw_v6_room_pixels_t pixels = request_take(&preparation.request);
    lw_v6_rooms_cancel_prepare();

    view.scene = layer(parent, 0, 0, LW_V6_ROOM_WIDTH, LW_V6_ROOM_HEIGHT);
    view.base[0] = picture(view.scene, 0, 0);
    view.base[1] = picture(view.scene, 0, 0);
    view.behind = layer(view.scene, 0, 0, LW_V6_ROOM_WIDTH, LW_V6_ROOM_HEIGHT);
    view.table[0] = picture(view.scene, LW_V6_ROOM_TABLE_X, LW_V6_ROOM_TABLE_Y);
    view.table[1] = picture(view.scene, LW_V6_ROOM_TABLE_X, LW_V6_ROOM_TABLE_Y);
    view.props = layer(view.scene, 0, 0, LW_V6_ROOM_WIDTH, LW_V6_ROOM_HEIGHT);
    view.front = layer(view.scene, 0, 0, LW_V6_ROOM_WIDTH, LW_V6_ROOM_HEIGHT);
    bind_plate(0, pixels, LV_OPA_COVER);
    controls_create();
    if (room == LW_V6_SPACE_KITCHEN) {
        lw_v6_rooms_fixtures_mount(view.props, view.controls);
        lw_v6_rooms_fixtures_tick(&view.lighting);
    } else if (room == LW_V6_SPACE_BEDROOM) {
        bedside_art_mount(view.behind, pixels.base, &view.lighting);
    }
    lv_obj_add_event_cb(view.scene, scene_deleted, LV_EVENT_DELETE, NULL);
    return true;
}

void lw_v6_rooms_unmount(void)
{
    if (view.scene != NULL) lv_obj_delete(view.scene);
}

void lw_v6_rooms_shutdown(void)
{
    lw_v6_rooms_cancel_prepare();
    lw_v6_rooms_unmount();
    lw_v6_rooms_set_kitchen(NULL, NULL, NULL);
    memset(&input, 0, sizeof(input));
}

static void fade_exec(void *object, int32_t value)
{
    if (view.scene == object && view.fading) set_opacity(view.slot ^ 1u, (lv_opa_t)value);
}

static void fade_complete(lv_anim_t *anim)
{
    if (anim->var != view.scene || !view.fading) return;
    unbind_plate(view.slot);
    view.slot ^= 1u;
    view.fading = false;
    set_opacity(view.slot, LV_OPA_COVER);
}

static void place_above(lv_obj_t *upper, lv_obj_t *lower)
{
    const int32_t index = lv_obj_get_index(lower);
    if (lv_obj_get_index(upper) < index) lv_obj_move_to_index(upper, index);
}

static void start_fade(lw_v6_room_pixels_t pixels)
{
    const unsigned incoming = view.slot ^ 1u;
    place_above(view.base[incoming], view.base[view.slot]);
    place_above(view.table[incoming], view.table[view.slot]);
    bind_plate(incoming, pixels, LV_OPA_TRANSP);
    view.fading = true;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, view.scene);
    lv_anim_set_values(&anim, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&anim, FADE_MS);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
    lv_anim_set_exec_cb(&anim, fade_exec);
    lv_anim_set_completed_cb(&anim, fade_complete);
    if (lv_anim_start(&anim) == NULL) {
        unbind_plate(view.slot);
        view.slot ^= 1u;
        view.fading = false;
        set_opacity(view.slot, LV_OPA_COVER);
    }
}

void lw_v6_rooms_tick(const lw_v6_room_lighting_t *lighting)
{
    service_preparation();
    if (view.scene == NULL || lighting == NULL) return;
    const lw_weather_kind_t prior_weather = view.lighting.weather;
    view.lighting = *lighting;
    lw_v6_rooms_fixtures_tick(lighting);
    if (view.room == LW_V6_SPACE_BEDROOM) bedside_art_tick(lighting);
    if (view.lighting.weather != prior_weather) {
        shade_plate(view.slot);
        if (view.fading) shade_plate(view.slot ^ 1u);
    }
    if (preparation.status == LW_V6_ROOM_LOAD_PENDING || preparation.status == LW_V6_ROOM_LOAD_READY ||
        view.fading) return;

    const lw_v6_room_asset_key_t desired = lw_v6_room_asset_key(view.room, lighting);
    if (view.refresh != NULL) {
        if (!lw_v6_room_asset_key_equal(view.refresh->key, desired)) {
            request_cancel(&view.refresh);
        } else {
            const lw_v6_room_load_t status = (lw_v6_room_load_t)atomic_get(&view.refresh->stage);
            if (status == LW_V6_ROOM_LOAD_PENDING) return;
            if (status == LW_V6_ROOM_LOAD_READY) {
                start_fade(request_take(&view.refresh));
                return;
            }
            view.unavailable = true;
            view.unavailable_key = desired;
            request_cancel(&view.refresh);
        }
    }
    if (view.unavailable && !lw_v6_room_asset_key_equal(desired, view.unavailable_key))
        view.unavailable = false;
    if (!view.unavailable && !lw_v6_room_asset_key_equal(view.plate[view.slot].pixels.key, desired)) {
        const lw_v6_room_load_t response = request_start(&view.refresh, view.resource_root, desired);
        if (response != LW_V6_ROOM_LOAD_PENDING) {
            view.unavailable = true;
            view.unavailable_key = desired;
        }
    }
}

void lw_v6_rooms_set_interaction(lw_v6_room_interact_cb_t interact, lw_v6_room_lamp_cb_t lamp,
                                  void *user, const lv_font_t *font)
{
    input.action = interact;
    input.lamp = lamp;
    input.user = user;
    /* This is deliberately the compiled sparse room font in the common
     * case. Lets an embedding application supply its full Unicode font. */
    input.font = font;
    if (view.note_text) lv_obj_set_style_text_font(view.note_text, room_font(), LV_PART_MAIN);
}

lv_obj_t *lw_v6_rooms_actor_layer(void) { return view.front; }
lv_obj_t *lw_v6_rooms_rear_actor_layer(void) { return view.behind; }

bool lw_v6_rooms_sprite_light(lw_light_scene_t *out)
{
    return view.scene != NULL && lw_v6_room_light_values(view.room, &view.lighting, out);
}

lw_v6_space_t lw_v6_rooms_visible(void) { return view.scene != NULL ? view.room : LW_V6_SPACE_LIVING; }

size_t lw_v6_rooms_pixel_bytes(void)
{
    size_t bytes = 0;
    for (unsigned i = 0; i < 2; ++i) {
        if (view.plate[i].pixels.base) bytes += LW_V6_ROOM_BITMAP_BYTES;
        if (view.plate[i].pixels.table) bytes += LW_V6_ROOM_TABLE_BYTES;
    }
    return bytes;
}

uint32_t lw_v6_rooms_load_ms(void) { return view.load_ms; }

lv_obj_t *lw_v6_rooms_hotspot(lw_v6_room_target_t target)
{
    return (unsigned)target < LW_V6_ROOM_TARGET_COUNT ? view.targets[target] : NULL;
}
