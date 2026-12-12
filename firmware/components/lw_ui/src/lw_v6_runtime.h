/* Native integration. Room choice is a view, not a command to a resident.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v6_io.h"
#include "lw_v6_rooms.h"
#include "lw_v5.h"

typedef struct {
    uint32_t frames, drawn[2], background[2], failures, boot_ms, last_load_ms, peak_load_ms;
    uint32_t switches, late_frames, max_tick_ms, visible_frames, ticks, live_bytes;
    uint16_t fps10;
    bool ready, transitioning, follow;
    uint8_t speed;
    lw_life_io_stats_t io;
} lw_life_metrics_t;

typedef struct {
    bool (*blocked)(void);
    void (*activate)(void);
    void (*legacy)(void);
    void (*present)(lw_v5_page_t page);
} lw_v6_hooks_t;

void lw_v6_host_setup(const char *save,bool experiment,unsigned seed,unsigned speed,bool follow);
bool lw_v6_runtime_begin(lv_obj_t *root,const char *resources,bool yard,lw_v6_hooks_t hooks);
bool lw_v6_active(void);
bool lw_v6_starting(void);
void lw_v6_runtime_stop(void);
void lw_v6_detach(void);
bool lw_v6_attach(lv_obj_t *parent,lw_v5_page_t page);
void lw_v6_hall_plane(lv_obj_t *owner);
bool lw_v6_hall_tap(int x,int y);
bool lw_v6_journal_open(void);
bool lw_v6_shelf_open(void);
bool lw_v6_switch(lw_v6_space_t room);
bool lw_v6_cat_touching(void);
bool lw_v6_overlay(void);
void lw_v6_lamp(unsigned room,bool on);
bool lw_v6_lamp_on(unsigned room);
const lw_life_t *lw_v6_world(void);
void lw_v6_metrics(lw_life_metrics_t *out);
void lw_v6_host_speed(unsigned speed,bool follow);
bool lw_v6_host_suggest(unsigned actor,unsigned action,unsigned target);
void lw_v6_host_interrupt(unsigned actor);
bool lw_v6_host_rollback(unsigned actor,uint16_t version);
lw_light_scene_t lw_v6_hall_light(void);
lw_light_scene_t lw_v6_yard_light(void);

bool lw_v6_host_testing(void);
