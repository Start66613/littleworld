/* Native kitchen and bedroom scene adapter for Little World V6. SPDX-License-Identifier: MIT */
#pragma once

#include "lw_v6_rooms_geometry.h"
#include "lw_v6_rooms_kitchen.h"
#include "lw_v52_lighting.h"
#include "lw_weather.h"
#include "lvgl.h"

typedef struct {
    uint8_t daylight;             /* Shared sky, 0 at night, 255 in full daylight. */
    uint8_t dusk;                 /* Shared twilight warmth, 0..255. */
    lw_weather_kind_t weather;
    bool lamp_on;                 /* Caller's world state. */
} lw_v6_room_lighting_t;

typedef enum {
    LW_V6_ROOM_LOAD_IDLE,
    LW_V6_ROOM_LOAD_PENDING,
    LW_V6_ROOM_LOAD_READY,
    LW_V6_ROOM_LOAD_MISSING,
    LW_V6_ROOM_LOAD_INVALID,
    LW_V6_ROOM_LOAD_MEMORY,
    LW_V6_ROOM_LOAD_IO
} lw_v6_room_load_t;

typedef void (*lw_v6_room_route_cb_t)(lw_v6_space_t destination, void *user);
typedef void (*lw_v6_room_interact_cb_t)(lw_v6_room_target_t target, void *user);
typedef void (*lw_v6_room_lamp_cb_t)(bool on, void *user);
typedef bool (*lw_v6_room_kitchen_cb_t)(lw_v6_kitchen_command_t command, lw_v6_kitchen_recipe_t recipe, void *user);

/* All calls are on the LVGL thread. The resource root already ends in littleworld.
 * prepare is nonblocking. Keep the old view until load_status reports READY.
 * Never move a resident, update the camera, or commit a world event from prepare. */
bool lw_v6_rooms_prepare(lw_v6_space_t room, const char *resource_root,
                         const lw_v6_room_lighting_t *lighting);
lw_v6_room_load_t lw_v6_rooms_load_status(lw_v6_space_t room);
bool lw_v6_rooms_ready(lw_v6_space_t room);
void lw_v6_rooms_cancel_prepare(void);

/* Adopt the ready picture without disk I/O. The caller owns transition timing
 * and room entry. A call without a ready picture leaves the current view intact. */
bool lw_v6_rooms_mount(lv_obj_t *parent, lw_v6_space_t room,
                       lw_v6_room_route_cb_t route, void *user);
void lw_v6_rooms_unmount(void);
void lw_v6_rooms_shutdown(void);
void lw_v6_rooms_tick(const lw_v6_room_lighting_t *lighting);
void lw_v6_rooms_set_interaction(lw_v6_room_interact_cb_t interact, lw_v6_room_lamp_cb_t lamp,
                                  void *user, const lv_font_t *font);
/* State is owned by the world and must outlive the mounted view. The player
 * callback handles fixture commands only with actor LW_V6_KITCHEN_PLAYER. */
void lw_v6_rooms_set_kitchen(const lw_v6_kitchen_t *state, lw_v6_room_kitchen_cb_t command, void *user);

/* Actor drawing is owned by the caller. Use the rear layer when the foot
 * anchor is behind the table. Both layers have the same room origin. */
lv_obj_t *lw_v6_rooms_actor_layer(void);
lv_obj_t *lw_v6_rooms_rear_actor_layer(void);
bool lw_v6_rooms_sprite_light(lw_light_scene_t *out);

/* Actual loaded resource state and native event target for simulator tests. */
lw_v6_space_t lw_v6_rooms_visible(void);
size_t lw_v6_rooms_pixel_bytes(void);
uint32_t lw_v6_rooms_load_ms(void);
lv_obj_t *lw_v6_rooms_hotspot(lw_v6_room_target_t target);
/* The real visible control, if this menu offers a command in that slot. */
lv_obj_t *lw_v6_rooms_kitchen_button(unsigned slot);
