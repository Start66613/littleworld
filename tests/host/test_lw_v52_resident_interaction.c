/* Validate book handoffs independently of I/O and renderer clocks. SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include "lw_v52_resident_interaction.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s\n", __LINE__, #x); exit(1); } } while (0)
static const lw_book_context_t full = {1, LW_BOOK_STANDING_ART | LW_BOOK_SEATED_ART, true};
static const lw_resident_pose_t seat = {
    .feet = {573, 391}, .phase = LW_RESIDENT_SIT,
    .activity = LW_RESIDENT_BOOKS, .facing = LW_RESIDENT_DOWN
};
static lw_resident_pose_t planner_shelf(void)
{
    lw_resident_room_motion_t room;
    lw_resident_room_motion_init(&room, 9, 2);
    for (unsigned i = 0; i < 1000u; ++i) {
        lw_resident_room_motion_tick(&room, 100, true);
        if (room.actors[1].pose.phase == LW_RESIDENT_ACTIVITY &&
            room.actors[1].pose.activity == LW_RESIDENT_BOOKS) return room.actors[1].pose;
    }
    CHECK(false);
    return (lw_resident_pose_t){0};
}

static void complete(lw_book_interaction_t *s, lw_book_step_t step,
                     lw_book_owner_t before, const lw_resident_pose_t *arrived)
{
    const lw_book_request_t req = lw_book_request(s, full);
    CHECK(req.step == step && req.owner == before && req.token);
    CHECK(!lw_book_complete(s, full, 0, req.token, step, arrived));
    CHECK(!lw_book_complete(s, full, 1, req.token - 1, step, arrived));
    CHECK(!lw_book_complete(s, full, 1, req.token, LW_BOOK_NONE, arrived));
    CHECK(lw_book_complete(s, full, 1, req.token, step, arrived));
    CHECK(lw_book_request(s, full).step != step);
}

int main(void)
{
    const lw_resident_pose_t shelf = planner_shelf();
    lw_resident_pose_t near_shelf = shelf, far_shelf = shelf, walking = shelf;
    near_shelf.feet.x -= 4;
    far_shelf.feet.y += 5;
    walking.phase = LW_RESIDENT_WALK;
    lw_book_interaction_t book = {0};
    lw_book_context_t partial = full;
    partial.approved_art &= (uint16_t)~LW_BOOK_MASK(LW_BOOK_SIT_HOLDING);
    CHECK(!lw_book_offer(&book, full, 0, &shelf, LW_BOOK_STANDING));
    CHECK(!lw_book_offer(&book, full, 1, &walking, LW_BOOK_STANDING));
    CHECK(!lw_book_offer(&book, full, 1, &far_shelf, LW_BOOK_STANDING));
    CHECK(!lw_book_offer(&book, partial, 1, &shelf, LW_BOOK_SEATED));
    CHECK(lw_book_offer(&book, partial, 1, &near_shelf, LW_BOOK_STANDING));
    CHECK(!lw_book_offer(&book, full, 1, &shelf, LW_BOOK_STANDING));
    complete(&book, LW_BOOK_TAKE, LW_BOOK_ON_SHELF, NULL);
    complete(&book, LW_BOOK_READ_STANDING, LW_BOOK_HELD_BY_B, NULL);
    complete(&book, LW_BOOK_PUT_BACK, LW_BOOK_HELD_BY_B, NULL);
    CHECK(lw_book_request(&book, full).owner == LW_BOOK_ON_SHELF);

    CHECK(lw_book_offer(&book, full, 1, &shelf, LW_BOOK_SEATED));
    complete(&book, LW_BOOK_TAKE, LW_BOOK_ON_SHELF, NULL);
    const uint32_t walk_token = lw_book_request(&book, full).token;
    CHECK(!lw_book_complete(&book, full, 1, walk_token, LW_BOOK_WALK_TO_SEAT, &shelf));
    CHECK(lw_book_request(&book, full).owner == LW_BOOK_HELD_BY_B);
    complete(&book, LW_BOOK_WALK_TO_SEAT, LW_BOOK_HELD_BY_B, &seat);
    complete(&book, LW_BOOK_SIT_HOLDING, LW_BOOK_HELD_BY_B, NULL);
    complete(&book, LW_BOOK_READ_SEATED, LW_BOOK_HELD_BY_B, NULL);
    complete(&book, LW_BOOK_RISE_HOLDING, LW_BOOK_HELD_BY_B, NULL);
    complete(&book, LW_BOOK_WALK_TO_SHELF, LW_BOOK_HELD_BY_B, &near_shelf);
    complete(&book, LW_BOOK_PUT_BACK, LW_BOOK_HELD_BY_B, NULL);
    CHECK(lw_book_request(&book, full).owner == LW_BOOK_ON_SHELF);

    CHECK(lw_book_offer(&book, full, 1, &shelf, LW_BOOK_SEATED));
    complete(&book, LW_BOOK_TAKE, LW_BOOK_ON_SHELF, NULL);
    const uint32_t interrupted = lw_book_request(&book, full).token;
    const lw_book_context_t other_scene = {2, full.approved_art, true};
    CHECK(lw_book_request(&book, other_scene).step == LW_BOOK_NONE);
    CHECK(lw_book_request(&book, other_scene).owner == LW_BOOK_ON_SHELF);
    CHECK(lw_book_offer(&book, full, 1, &shelf, LW_BOOK_SEATED));
    CHECK(!lw_book_complete(&book, full, 1, interrupted, LW_BOOK_WALK_TO_SEAT, &seat));
    CHECK(lw_book_request(&book, partial).step == LW_BOOK_NONE);

    puts("book interaction: real planner arrival, both acts, ownership and interruption passed");
    return 0;
}
