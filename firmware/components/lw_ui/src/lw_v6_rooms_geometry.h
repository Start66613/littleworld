/* Room geometry measured on the 1024x600 Little World paintings. SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LW_V6_SPACE_LIVING = 0,
    LW_V6_SPACE_YARD,
    LW_V6_SPACE_KITCHEN,
    LW_V6_SPACE_BEDROOM,
    LW_V6_SPACE_BATH_ENTRY
} lw_v6_space_t;

typedef struct { int16_t x, y; } lw_v6_room_point_t;

typedef enum {
    LW_V6_ROOM_LEFT_DOOR,    /* Kitchen -> living room; bedroom -> kitchen. */
    LW_V6_ROOM_RIGHT_DOOR,   /* Kitchen -> bedroom. */
    LW_V6_ROOM_FRIDGE,
    LW_V6_ROOM_STOVE,
    LW_V6_ROOM_COUNTER,
    LW_V6_ROOM_SINK,
    LW_V6_ROOM_TABLE,        /* Standing on the near side. No seated animation. */
    LW_V6_ROOM_WAIT,
    LW_V6_ROOM_WINDOW,
    LW_V6_ROOM_BED_SIDE,     /* On the floor by the bed. No lying animation. */
    LW_V6_ROOM_WARDROBE,
    LW_V6_ROOM_STORAGE,
    LW_V6_ROOM_BATH_DOOR,    /* Closed door, no traversal. */
    LW_V6_ROOM_CHAIR_ENTRY,  /* Approach to fixed rear lane, followed by chair_path. */
    LW_V6_ROOM_TARGET_COUNT
} lw_v6_room_target_t;

enum { LW_V6_ROOM_WIDTH = 1024, LW_V6_ROOM_HEIGHT = 600, LW_V6_ROOM_ROUTE_MAX = 11 };

typedef struct {
    lw_v6_room_point_t point[LW_V6_ROOM_ROUTE_MAX]; /* Excludes start, includes destination. */
    uint8_t length;
} lw_v6_room_route_t;

bool lw_v6_rooms_target(lw_v6_space_t room, lw_v6_room_target_t target, unsigned actor,
                        lw_v6_room_point_t *out);
/* The foot point tests the floor, including clearance from furniture. */
bool lw_v6_rooms_walkable(lw_v6_space_t room, lw_v6_room_point_t point);
bool lw_v6_rooms_segment(lw_v6_space_t room, lw_v6_room_point_t from, lw_v6_room_point_t to);
bool lw_v6_rooms_route(lw_v6_space_t room, lw_v6_room_point_t from, lw_v6_room_point_t to,
                       lw_v6_room_route_t *out);
bool lw_v6_rooms_destination(lw_v6_space_t room, lw_v6_room_target_t door, lw_v6_space_t *out);
/* Traversal positions can use the rear drawing layer when beside the kitchen table. */
bool lw_v6_rooms_behind_furniture(lw_v6_space_t room, lw_v6_room_point_t foot);
/* Same anchoring is used from the final approach step through sit, eat and rise.
 * Seat lanes are reserved projected paths through the space behind the table.
 * They are disjoint and may be used only by the matching resident. */
bool lw_v6_rooms_chair_point(unsigned actor, lw_v6_room_point_t *out);
bool lw_v6_rooms_chair_path(unsigned actor, bool entering, lw_v6_room_route_t *out);
