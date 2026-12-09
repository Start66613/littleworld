/* On-demand controls for the room desktop. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"
#include "lw_system.h"
#include "lw_device_persist.h"

typedef enum {
    LW_V51_CONTROL_NIGHT,
    LW_V51_CONTROL_TIME,
    LW_V51_CONTROL_BLANK,
    LW_V51_CONTROL_MUSIC
} lw_v51_control_action_t;

typedef struct {
    void (*action)(lw_v51_control_action_t action);
    bool (*music_available)(void);
    bool (*music_playing)(void);
    bool (*sync_time)(void);
    lw_persist_status_t (*persist_status)(void);
} lw_v51_control_hooks_t;

void lw_v51_controls_open(lv_obj_t *parent, lw_system_t *system,
                         const lw_v51_control_hooks_t *hooks);
void lw_v51_controls_refresh(void);
void lw_v51_controls_close(void);
bool lw_v51_controls_active(void);
bool lw_v51_controls_wifi_active(void);
