/* Little World courtyard scene. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"

/* Check fixed asset names at startup. open() reads pixel data on a worker.
 * The root directory string is copied, and children are owned by parent. */
bool lw_v51_courtyard_available(const char *root);
bool lw_v51_courtyard_open(lv_obj_t *parent, const char *root, bool night,
                          void (*return_room)(void));
void lw_v51_courtyard_close(void);

/* The background is displayable even while the optional motion pack loads. */
bool lw_v51_courtyard_backdrop_ready(void);
/* Optional asset loading is finished; a missing pack leaves a static yard. */
bool lw_v51_courtyard_ready(void);
bool lw_v51_courtyard_is_night(void);
/* Inhale extent for each visible winter torso, or -1 when not drawn. */
int lw_v51_courtyard_winter_breath_level(unsigned person);
int lw_v51_courtyard_winter_idle_frame(void);
/* True once the wet painting and its matched pet layers have settled. */
bool lw_v51_courtyard_sheltered(void);
bool lw_v51_courtyard_approaching_shelter(void);
unsigned lw_v51_courtyard_rain_head_mask(void);
unsigned lw_v51_courtyard_shelter_frames(void);

bool lw_v51_courtyard_dragon_visible(void);

/* Native diagnostics: visible sprite's ground anchor and whether this exact
 * rendered frame used an aligned normal map rather than the local fallback. */
typedef enum { LW_V51_YARD_DOG, LW_V51_YARD_CAT, LW_V51_YARD_SLIME } lw_v51_yard_pet_t;
bool lw_v51_courtyard_pet_position(lw_v51_yard_pet_t pet, int *x, int *y);
bool lw_v51_courtyard_cat_position(int *x, int *y);
bool lw_v51_courtyard_cat_has_normal_map(void);

/* Resident authored dry pixels, not the complete scene/PSRAM footprint. */
typedef struct {
    size_t backdrop_bytes, motion_bytes, largest_motion_clip;
    bool requested_plate_ready;
} lw_v51_courtyard_assets_t;
lw_v51_courtyard_assets_t lw_v51_courtyard_asset_stats(void);
