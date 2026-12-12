/* Loader and RGB565 treatment for verified native room resources. SPDX-License-Identifier: MIT */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "lw_v6_rooms.h"

typedef enum { LW_V6_ROOM_DAY, LW_V6_ROOM_DUSK, LW_V6_ROOM_NIGHT } lw_v6_room_profile_t;

typedef struct {
    lw_v6_space_t room;
    lw_v6_room_profile_t profile;
    bool lamp_on;
} lw_v6_room_asset_key_t;

enum {
    LW_V6_ROOM_BITMAP_BYTES = 2 * LW_V6_ROOM_WIDTH * LW_V6_ROOM_HEIGHT,
    LW_V6_ROOM_TABLE_X = 557,
    LW_V6_ROOM_TABLE_Y = 439,
    LW_V6_ROOM_TABLE_W = 300,
    LW_V6_ROOM_TABLE_H = 123,
    LW_V6_ROOM_TABLE_BYTES = 3 * LW_V6_ROOM_TABLE_W * LW_V6_ROOM_TABLE_H,
};

typedef struct {
    uint8_t *base;
    uint8_t *table;
    lw_v6_room_asset_key_t key;
} lw_v6_room_pixels_t;

typedef void *(*lw_v6_rooms_alloc_fn)(size_t bytes);
typedef bool (*lw_v6_rooms_canceled_fn)(void *user);

bool lw_v6_room_asset_key_equal(lw_v6_room_asset_key_t a, lw_v6_room_asset_key_t b);
lw_v6_room_asset_key_t lw_v6_room_asset_key(lw_v6_space_t room, const lw_v6_room_lighting_t *light);
lw_v6_room_load_t lw_v6_room_asset_read(const char *root, lw_v6_room_asset_key_t key,
                                       lw_v6_rooms_alloc_fn alloc, lw_v6_rooms_canceled_fn canceled,
                                       void *user, lw_v6_room_pixels_t *out);
void lw_v6_room_asset_free(lw_v6_room_pixels_t *pixels);
bool lw_v6_room_asset_table_alpha(unsigned local_x, unsigned local_y);
bool lw_v6_room_light_values(lw_v6_space_t room, const lw_v6_room_lighting_t *lighting,
                             lw_light_scene_t *out);
uint8_t lw_v6_room_weather_shade(lw_weather_kind_t weather);
