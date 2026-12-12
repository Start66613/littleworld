/* Kitchen view of the shared fixture state. SPDX-License-Identifier: MIT */
#pragma once

#include "lw_v6_rooms.h"

void lw_v6_rooms_fixtures_mount(lv_obj_t *props, lv_obj_t *controls);
void lw_v6_rooms_fixtures_unmount(void);
void lw_v6_rooms_fixtures_tick(const lw_v6_room_lighting_t *light);
bool lw_v6_rooms_fixtures_interact(lw_v6_room_target_t target);
