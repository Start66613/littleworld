/* Our Little Home room entry. SPDX-License-Identifier: MIT */
#pragma once

#include "lw_ui_clock.h"
#include "lw_v52_wardrobe.h"
#include "lw_v52_resident_decision.h"
#include "lvgl.h"

typedef enum {
    LW_V51_ROOM_ALBUM, LW_V51_ROOM_MEMOIR, LW_V51_ROOM_LETTER, LW_V51_ROOM_REMINDERS,
    LW_V51_ROOM_CLOCK, LW_V51_ROOM_NIGHT, LW_V51_ROOM_CONTROL, LW_V51_ROOM_SETTINGS,
    LW_V51_ROOM_TOUCH, LW_V51_ROOM_COURTYARD, LW_V51_ROOM_DIARY
} lw_v51_room_action_t;

typedef enum {
    LW_V51_GLASS_FROSTED, LW_V51_GLASS_REFRACTED, LW_V51_GLASS_SOFT
} lw_v51_glass_style_t;

void lw_v51_room_set_embedded(const uint8_t *room, size_t room_bytes,
                             const uint8_t *pair, size_t pair_bytes);
void lw_v51_room_set_fallback_root(const char *root);
bool lw_v51_room_mount(lv_obj_t *parent, const char *resource_root, bool courtyard_available,
                       void (*action)(lw_v51_room_action_t));
void lw_v51_room_tick(const lw_ui_clock_t *clock, bool night);
void lw_v51_room_set_lamp_warm(bool warm);
void lw_v51_room_pause(bool pause);
void lw_v51_room_unmount(void);
void lw_v51_room_shutdown(void);

/* Unbind the borrowed photo before dropping the shared photo-service buffer. */
void lw_v51_room_photo(const lv_image_dsc_t *photo);
/* Rendered photo area in the room canvas, excluding the frame border. */
void lw_v51_room_clock_style(lw_v51_glass_style_t style);
void lw_v51_room_set_dock(bool visible);
bool lw_v51_room_dock_visible(void);
/* A separating observation: visible preview does not imply a committed open. */
bool lw_v51_room_dock_position(int *translate_y);
bool lw_v51_room_has_pair(void);

typedef enum { LW_V51_ROOM_EVENT_READ_AND_RETURN } lw_v51_room_event_action_t;
typedef enum { LW_V51_ROOM_OBJECT_BOOKSHELF } lw_v51_room_object_t;
typedef struct {
    uint8_t actor;
    lw_v51_room_event_action_t action;
    lw_v51_room_object_t object;
} lw_v51_room_event_t;
/* Finished visible actions only; drain on the UI thread. */
bool lw_v51_room_event_poll(lw_v51_room_event_t *out);
/* Visible actor horizontal anchor and upper edge of the tight rendered clip. */
bool lw_v51_room_resident_head(unsigned actor, int16_t *x, int16_t *y);
/* Optional user action, accepted only in the room with complete clothes/prop art. */
bool lw_v51_room_request_bookshelf(void);
/* Brief UI/app overlays pause actors and cancel pending object acts only.
 * Do not use this for the second-by-second render budget or screen power. */
void lw_v51_room_residents_occlude(bool occluded);

/* Optional provider interface; off per role by default. UI-thread only.
 * The caller schedules any provider work off-thread and marshals the result
 * back here. No waiting, authentication, network or model text in the room. */
void lw_v51_room_decision_enable(unsigned role, bool enabled);
bool lw_v51_room_decision_begin(unsigned role, lw_resident_decision_query_t *out);
bool lw_v51_room_decision_accept(unsigned role, uint32_t id, lw_resident_activity_t action);
#ifndef ESP_PLATFORM
bool lw_v51_room_resident_state(unsigned role, int *x, int *y, unsigned *phase);
#endif
bool lw_v51_room_has_full_scene(void);
const char *lw_v51_room_reaction_asset(void);
unsigned lw_v51_room_pair_frame(void);
bool lw_v51_room_pair_relit(void);
uint32_t lw_v51_room_pair_holds(void);

/* Geometry of one room entry, for callers that need a real widget to point at
 * (the native test taps a control's centre). The returned object is invisible
 * and not clickable: touches still land on the room itself. */
lv_obj_t *lw_v51_room_control(lw_v51_room_action_t action);

/* Native simulator diagnostic: visible backdrop is from the weather pack. */
bool lw_v51_room_has_weather_scene(void);
unsigned lw_v51_room_window_fraction(void);
/* Also valid while the living room is unmounted; resets with the session. */
bool lw_v51_room_window_target(void);
void lw_v51_room_life_react(void);
/* Foot contact of the visible roaming pet; false on cards without its clip. */
bool lw_v51_room_pet_position(int *x, int *y);
bool lw_v51_room_pet_has_normal_map(void);
bool lw_v51_room_cat_napping(void);
int lw_v51_room_cat_bed_motion(void);

/* Native diagnostics for the optional seated winter clip. */
lw_outfit_t lw_v51_room_outfit(void);
bool lw_v51_room_winter_visible(void);
unsigned lw_v51_room_winter_frame(void);
unsigned lw_v51_room_winter_frame_count(void);
unsigned lw_v51_room_winter_blink(unsigned role);
