/* SPDX-License-Identifier: MIT */
#include "../../firmware/components/lw_ui/src/lw_v52_resident_motion.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void frame(const lw_resident_room_motion_t *room, unsigned time)
{
    printf("%u", time);
    for (unsigned i = 0; i < LW_RESIDENT_COUNT; ++i) {
        const lw_resident_pose_t *pose = &room->actors[i].pose;
        printf(",%d,%d,%d,%d,%d,%u", pose->feet.x, pose->feet.y, pose->phase,
               pose->activity, pose->facing, pose->walk_ms);
    }
    putchar('\n');
}

static void assert_equal_poses(const lw_resident_pose_t *a, const lw_resident_pose_t *b)
{
    assert(a->feet.x == b->feet.x && a->feet.y == b->feet.y);
    assert(a->activity == b->activity && a->facing == b->facing && a->phase == b->phase);
    assert(a->phase_ms == b->phase_ms && a->walk_ms == b->walk_ms);
}

int main(int argc, char **argv)
{
    lw_resident_room_motion_t room, split, partial;
    lw_resident_room_motion_init(&room, 42, 3);
    if (argc == 2 && strcmp(argv[1], "--csv") == 0) {
        for (unsigned time = 0; time <= 36000; time += 100) {
            frame(&room, time);
            lw_resident_room_motion_tick(&room, 100, true);
        }
        return 0;
    }
    lw_resident_room_motion_init(&split, 42, 3);
    lw_resident_room_motion_init(&partial, 42, 1);
    unsigned phases[2] = {0}, activities[2] = {0};
    bool crossed = false, both_active = false, independently_active = false;
    for (unsigned i = 0; i < 16000; ++i) {
        lw_resident_room_motion_t last = room;
        lw_resident_room_motion_tick(&room, 25, true);
        lw_resident_room_motion_tick(&split, 7, true);
        lw_resident_room_motion_tick(&split, 18, true);
        lw_resident_room_motion_tick(&partial, 25, true);
        for (unsigned n = 0; n < LW_RESIDENT_COUNT; ++n) {
            const lw_resident_pose_t *pose = &room.actors[n].pose;
            const lw_resident_pose_t *old = &last.actors[n].pose;
            assert_equal_poses(pose, &split.actors[n].pose);
            phases[n] |= 1u << pose->phase;
            if (pose->phase == LW_RESIDENT_ACTIVITY) activities[n] |= 1u << pose->activity;
            assert(pose->feet.x >= (n ? 575 : 207) && pose->feet.x <= (n ? 804 : 455));
            assert(pose->feet.y >= 367 && pose->feet.y <= 490);
            assert(abs(pose->feet.x - old->feet.x) <= 2 && abs(pose->feet.y - old->feet.y) <= 2);
            if (pose->feet.y < 389) assert(pose->feet.x == (n ? 575 : 455));
            if (pose->feet.x != old->feet.x) {
                assert(pose->feet.y == 418 || old->feet.y == 418);
                crossed = true;
            }
        }
        bool left = room.actors[0].pose.phase != LW_RESIDENT_SEATED;
        bool right = room.actors[1].pose.phase != LW_RESIDENT_SEATED;
        independently_active |= left != right;
        both_active |= left && right;
        assert(partial.actors[1].pose.phase == LW_RESIDENT_SEATED);
        assert_equal_poses(&partial.actors[0].pose, &room.actors[0].pose);
    }
    assert(crossed && both_active && independently_active);
    assert(phases[0] == 31 && phases[1] == 31);
    assert(activities[0] == ((1u << LW_RESIDENT_WINDOW) | (1u << LW_RESIDENT_RUG)));
    assert(activities[1] == ((1u << LW_RESIDENT_BOOKS) | (1u << LW_RESIDENT_WATCH_PET)));
    lw_resident_room_motion_t test = room;
    lw_resident_room_motion_tick(&room, UINT32_MAX, true);
    lw_resident_room_motion_tick(&test, LW_RESIDENT_MAX_TICK_MS, true);
    for (unsigned i = 0; i < LW_RESIDENT_COUNT; ++i) assert_equal_poses(&room.actors[i].pose, &test.actors[i].pose);
    for (unsigned i = 0; i < 500; ++i) lw_resident_room_motion_tick(&room, 200, false);
    for (unsigned i = 0; i < LW_RESIDENT_COUNT; ++i) assert(room.actors[i].pose.phase == LW_RESIDENT_SEATED);
    lw_resident_room_motion_init(&room, 0, 0);
    for (unsigned i = 0; i < 500; ++i) lw_resident_room_motion_tick(&room, 200, true);
    for (unsigned i = 0; i < LW_RESIDENT_COUNT; ++i) assert(room.actors[i].pose.phase == LW_RESIDENT_SEATED);
    puts("Resident motion: independent timers, four activities, time partition, foot lanes, pause and art gating passed.");
    return 0;
}
