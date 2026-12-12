/* Checked foot-contact geometry for the approved room art. SPDX-License-Identifier: MIT */
#include "lw_v6_rooms_geometry.h"

#include <limits.h>
#include <stddef.h>
#include <stdlib.h>

typedef struct {
    lw_v6_room_target_t target;
    lw_v6_room_point_t point[2];
} room_anchor_t;

static const room_anchor_t kitchen_anchors[] = {
    {LW_V6_ROOM_LEFT_DOOR,  {{94, 486}, {122, 516}}},
    {LW_V6_ROOM_RIGHT_DOOR, {{921, 481}, {929, 521}}},
    {LW_V6_ROOM_FRIDGE,     {{818, 433}, {873, 455}}},
    {LW_V6_ROOM_STOVE,      {{218, 469}, {280, 474}}},
    {LW_V6_ROOM_COUNTER,    {{465, 468}, {523, 484}}},
    {LW_V6_ROOM_SINK,       {{399, 469}, {454, 476}}},
    {LW_V6_ROOM_TABLE,      {{630, 572}, {770, 572}}},
    {LW_V6_ROOM_WAIT,       {{323, 521}, {485, 533}}},
    {LW_V6_ROOM_WINDOW,     {{374, 463}, {433, 463}}},
    {LW_V6_ROOM_CHAIR_ENTRY,{{530, 509}, {887, 505}}},
};

static const room_anchor_t bedroom_anchors[] = {
    {LW_V6_ROOM_LEFT_DOOR,  {{66, 496}, {100, 531}}},
    {LW_V6_ROOM_WINDOW,     {{900, 499}, {848, 510}}},
    {LW_V6_ROOM_BED_SIDE,   {{247, 491}, {613, 477}}},
    {LW_V6_ROOM_WARDROBE,   {{692, 427}, {725, 453}}},
    {LW_V6_ROOM_STORAGE,    {{948, 524}, {899, 556}}},
    {LW_V6_ROOM_BATH_DOOR,  {{157, 428}, {195, 443}}},
    {LW_V6_ROOM_WAIT,       {{363, 519}, {670, 523}}},
};

/* Fixed waypoints around the solid furniture. Direct links are checked against
 * the same floor as per-frame movement so a diagonal can never cut a corner. */
static const lw_v6_room_point_t kitchen_links[] = {
    {123, 480}, {530, 483}, {531, 569}, {873, 571},
    {879, 475}, {869, 448}, {845, 434}, {814, 434},
};
static const lw_v6_room_point_t bedroom_links[] = {
    {122, 466}, {188, 474}, {191, 490}, {224, 491},
    {619, 491}, {620, 450}, {744, 492}, {895, 518},
};
static const lw_v6_room_point_t chair_lane[2][4] = {
    {{530, 509}, {565, 503}, {603, 521}, {643, 527}},
    {{887, 505}, {843, 503}, {797, 521}, {754, 527}}
};

#define ARRAY_LEN(array) (sizeof(array) / sizeof((array)[0]))

static bool kitchen_floor(int x, int y)
{
    if (x < 58 || x > 966 || y > 581) return false;

    /* The threshold angles toward the front-left. The cabinets' toe kick and
     * the fridge casting sit above their reserved standing floor. */
    if (x < 130) {
        const int roof = 498 - (x - 50) * 55 / 80;
        if (y < roof + 8) return false;
    } else if (x < 801) {
        if (y < 456) return false;
    } else {
        const int roof = x <= 852 ? 428 : 428 + (x - 852) / 4;
        if (y < roof) return false;
    }

    /* Clear the overhanging tabletop at its diagonal upper-right edge.
     * y >= 565 is the route in front of the table and both near legs. */
    if (x >= 548 && y >= 439 && y < 565) {
        const int right = y < 476 ? 837 + (y - 439) * 28 / 37 : 865;
        if (x <= right) return false;
    }
    return true;
}

static bool bedroom_floor(int x, int y)
{
    if (x < 43 || x > 978 || y > 579) return false;

    if (x < 100) return y >= 515 - (x - 33);
    if (x < 216) return y >= 413;
    if (x < 610) return y >= 485;  /* Full clearance from the quilt and footboard. */
    if (x < 619) return y >= 465;  /* Rounded floor at the right quilt edge. */
    if (x < 729) return y >= 422;
    if (x < 937) return y >= 493;  /* Keep below both revisions of the plush layout. */
    return y >= 510;
}

bool lw_v6_rooms_walkable(lw_v6_space_t room, lw_v6_room_point_t point)
{
    if (room == LW_V6_SPACE_KITCHEN) return kitchen_floor(point.x, point.y);
    if (room == LW_V6_SPACE_BEDROOM) return bedroom_floor(point.x, point.y);
    return false;
}

bool lw_v6_rooms_target(lw_v6_space_t room, lw_v6_room_target_t target, unsigned actor,
                        lw_v6_room_point_t *out)
{
    if (out == NULL || actor >= 2) return false;
    const room_anchor_t *anchors;
    size_t count;
    switch (room) {
    case LW_V6_SPACE_KITCHEN: anchors = kitchen_anchors; count = ARRAY_LEN(kitchen_anchors); break;
    case LW_V6_SPACE_BEDROOM: anchors = bedroom_anchors; count = ARRAY_LEN(bedroom_anchors); break;
    default: return false;
    }
    for (size_t index = 0; index < count; ++index) {
        if (anchors[index].target == target) {
            *out = anchors[index].point[actor];
            return true;
        }
    }
    return false;
}

bool lw_v6_rooms_destination(lw_v6_space_t room, lw_v6_room_target_t door, lw_v6_space_t *out)
{
    if (out == NULL) return false;
    if (room == LW_V6_SPACE_KITCHEN && door == LW_V6_ROOM_LEFT_DOOR)
        *out = LW_V6_SPACE_LIVING;
    else if (room == LW_V6_SPACE_KITCHEN && door == LW_V6_ROOM_RIGHT_DOOR)
        *out = LW_V6_SPACE_BEDROOM;
    else if (room == LW_V6_SPACE_BEDROOM && door == LW_V6_ROOM_LEFT_DOOR)
        *out = LW_V6_SPACE_KITCHEN;
    else
        return false;
    return true;
}

bool lw_v6_rooms_behind_furniture(lw_v6_space_t room, lw_v6_room_point_t foot)
{
    return room == LW_V6_SPACE_KITCHEN && foot.x >= 548 && foot.y < 565;
}

bool lw_v6_rooms_chair_point(unsigned actor, lw_v6_room_point_t *out)
{
    if (actor >= ARRAY_LEN(chair_lane) || out == NULL) return false;
    *out = chair_lane[actor][ARRAY_LEN(chair_lane[0]) - 1u];
    return true;
}

bool lw_v6_rooms_chair_path(unsigned actor, bool entering, lw_v6_room_route_t *out)
{
    if (out == NULL) return false;
    out->length = 0;
    if (actor >= ARRAY_LEN(chair_lane)) return false;
    const unsigned path_length = (unsigned)ARRAY_LEN(chair_lane[0]) - 1u;
    for (unsigned i = 0; i < path_length; ++i)
        out->point[i] = chair_lane[actor][entering ? i + 1u : path_length - 1u - i];
    out->length = (uint8_t)path_length;
    return true;
}

bool lw_v6_rooms_segment(lw_v6_space_t room, lw_v6_room_point_t from, lw_v6_room_point_t to)
{
    if (!lw_v6_rooms_walkable(room, from) || !lw_v6_rooms_walkable(room, to)) return false;
    const int dx = abs(to.x - from.x);
    const int dy = -abs(to.y - from.y);
    const int sx = from.x < to.x ? 1 : -1;
    const int sy = from.y < to.y ? 1 : -1;
    int error = dx + dy;
    while (from.x != to.x || from.y != to.y) {
        const int twice = 2 * error;
        const lw_v6_room_point_t before = from;
        if (twice >= dy) { error += dy; from.x = (int16_t)(from.x + sx); }
        if (twice <= dx) { error += dx; from.y = (int16_t)(from.y + sy); }
        if (!lw_v6_rooms_walkable(room, from)) return false;
        if (from.x != before.x && from.y != before.y &&
            (!lw_v6_rooms_walkable(room, (lw_v6_room_point_t){from.x, before.y}) ||
             !lw_v6_rooms_walkable(room, (lw_v6_room_point_t){before.x, from.y})))
            return false;
    }
    return true;
}

static unsigned route_cost(lw_v6_room_point_t a, lw_v6_room_point_t b)
{
    const unsigned dx = (unsigned)abs(a.x - b.x);
    const unsigned dy = (unsigned)abs(a.y - b.y);
    return 100u * (dx + dy) - 59u * (dx < dy ? dx : dy);
}

bool lw_v6_rooms_route(lw_v6_space_t room, lw_v6_room_point_t from, lw_v6_room_point_t to,
                       lw_v6_room_route_t *out)
{
    if (out == NULL) return false;
    out->length = 0;
    if (!lw_v6_rooms_walkable(room, from) || !lw_v6_rooms_walkable(room, to)) return false;
    if (from.x == to.x && from.y == to.y) return true;
    if (lw_v6_rooms_segment(room, from, to)) {
        out->point[0] = to;
        out->length = 1;
        return true;
    }

    const lw_v6_room_point_t *links = room == LW_V6_SPACE_KITCHEN ? kitchen_links : bedroom_links;
    const unsigned link_count = (unsigned)(room == LW_V6_SPACE_KITCHEN ?
                                           ARRAY_LEN(kitchen_links) : ARRAY_LEN(bedroom_links));
    lw_v6_room_point_t node[LW_V6_ROOM_ROUTE_MAX + 1] = {from, to};
    unsigned distance[LW_V6_ROOM_ROUTE_MAX + 1];
    uint8_t previous[LW_V6_ROOM_ROUTE_MAX + 1] = {0};
    bool done[LW_V6_ROOM_ROUTE_MAX + 1] = {false};
    const unsigned count = link_count + 2;
    if (count > ARRAY_LEN(node)) return false;
    distance[0] = 0;
    distance[1] = UINT_MAX;
    for (unsigned index = 2; index < count; ++index) {
        node[index] = links[index - 2];
        distance[index] = UINT_MAX;
    }
    for (unsigned step = 0; step < count; ++step) {
        unsigned closest = count;
        unsigned best = UINT_MAX;
        for (unsigned index = 0; index < count; ++index) {
            if (!done[index] && distance[index] < best) {
                best = distance[index];
                closest = index;
            }
        }
        if (closest == count) return false;
        if (closest == 1) break;
        done[closest] = true;
        for (unsigned next = 1; next < count; ++next) {
            if (done[next]) continue;
            const unsigned cost = best + route_cost(node[closest], node[next]);
            if (cost < distance[next] && lw_v6_rooms_segment(room, node[closest], node[next])) {
                distance[next] = cost;
                previous[next] = (uint8_t)closest;
            }
        }
    }
    if (distance[1] == UINT_MAX) return false;

    unsigned length = 0;
    for (unsigned index = 1; index != 0; index = previous[index]) {
        if (length >= LW_V6_ROOM_ROUTE_MAX) return false;
        out->point[length++] = node[index];
    }
    for (unsigned left = 0, right = length - 1; left < right; ++left, --right) {
        const lw_v6_room_point_t swap = out->point[left];
        out->point[left] = out->point[right];
        out->point[right] = swap;
    }
    out->length = (uint8_t)length;
    return true;
}
