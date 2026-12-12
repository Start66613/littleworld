/* Check the public foot anchors and navigation corridors over approved art. SPDX-License-Identifier: MIT */
#include "lw_v6_rooms_geometry.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); \
} } while (0)

static void all_pairs(lw_v6_space_t room)
{
    unsigned runs = 0;
    unsigned bends = 0;
    for (unsigned first = 0; first < LW_V6_ROOM_TARGET_COUNT; ++first) {
        for (unsigned a = 0; a < 2; ++a) {
            lw_v6_room_point_t from;
            if (!lw_v6_rooms_target(room, (lw_v6_room_target_t)first, a, &from)) continue;
            CHECK(lw_v6_rooms_walkable(room, from));
            for (unsigned last = 0; last < LW_V6_ROOM_TARGET_COUNT; ++last) {
                for (unsigned b = 0; b < 2; ++b) {
                    lw_v6_room_point_t to;
                    if (!lw_v6_rooms_target(room, (lw_v6_room_target_t)last, b, &to)) continue;
                    lw_v6_room_route_t route;
                    if (!lw_v6_rooms_route(room, from, to, &route)) {
                        fprintf(stderr, "room %u, anchor %u/%u at %d,%d to %u/%u at %d,%d\n",
                                (unsigned)room, first, a, from.x, from.y, last, b, to.x, to.y);
                        exit(1);
                    }
                    CHECK(route.length < LW_V6_ROOM_ROUTE_MAX);
                    lw_v6_room_point_t previous = from;
                    for (unsigned x = 0; x < route.length; ++x) {
                        CHECK(lw_v6_rooms_segment(room, previous, route.point[x]));
                        previous = route.point[x];
                    }
                    CHECK(previous.x == to.x && previous.y == to.y);
                    if (route.length > 1) ++bends;
                    ++runs;
                }
            }
        }
    }
    CHECK(runs > 100 && bends > 10);
    printf("room %u: %u reachable anchor pairs, %u routes avoid furniture\n", (unsigned)room, runs, bends);
}

int main(void)
{
    lw_v6_space_t destination;
    CHECK(lw_v6_rooms_destination(LW_V6_SPACE_KITCHEN, LW_V6_ROOM_LEFT_DOOR, &destination) &&
          destination == LW_V6_SPACE_LIVING);
    CHECK(lw_v6_rooms_destination(LW_V6_SPACE_KITCHEN, LW_V6_ROOM_RIGHT_DOOR, &destination) &&
          destination == LW_V6_SPACE_BEDROOM);
    CHECK(lw_v6_rooms_destination(LW_V6_SPACE_BEDROOM, LW_V6_ROOM_LEFT_DOOR, &destination) &&
          destination == LW_V6_SPACE_KITCHEN);
    CHECK(!lw_v6_rooms_destination(LW_V6_SPACE_BEDROOM, LW_V6_ROOM_BATH_DOOR, &destination));
    CHECK(!lw_v6_rooms_destination(LW_V6_SPACE_LIVING, LW_V6_ROOM_LEFT_DOOR, &destination));
    CHECK(!lw_v6_rooms_target(LW_V6_SPACE_KITCHEN, LW_V6_ROOM_BED_SIDE, 0, NULL));
    CHECK(!lw_v6_rooms_walkable(LW_V6_SPACE_KITCHEN, (lw_v6_room_point_t){703, 516}));
    CHECK(!lw_v6_rooms_walkable(LW_V6_SPACE_BEDROOM, (lw_v6_room_point_t){435, 451}));
    CHECK(!lw_v6_rooms_walkable(LW_V6_SPACE_BEDROOM, (lw_v6_room_point_t){874, 445}));
    CHECK(!lw_v6_rooms_walkable(LW_V6_SPACE_BEDROOM, (lw_v6_room_point_t){985, 470}));
    CHECK(!lw_v6_rooms_walkable(LW_V6_SPACE_KITCHEN, (lw_v6_room_point_t){1018, 580}));
    CHECK(!lw_v6_rooms_walkable(LW_V6_SPACE_BEDROOM, (lw_v6_room_point_t){-1, -1}));
    CHECK(lw_v6_rooms_behind_furniture(LW_V6_SPACE_KITCHEN, (lw_v6_room_point_t){818, 433}));
    CHECK(!lw_v6_rooms_behind_furniture(LW_V6_SPACE_KITCHEN, (lw_v6_room_point_t){630, 572}));
    all_pairs(LW_V6_SPACE_KITCHEN);
    all_pairs(LW_V6_SPACE_BEDROOM);
    return 0;
}
