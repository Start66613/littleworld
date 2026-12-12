/* Little World Anniversary Edition. SPDX-License-Identifier: MIT */
#pragma once

#include "lvgl.h"
#include "lw_system.h"
#include "lw_device_persist.h"
#include "lw/lw_time.h"

typedef enum {
    LW_V5_HOME, LW_V5_ALBUM, LW_V5_FULLSCREEN, LW_V5_LETTER,
    LW_V5_SETTINGS, LW_V5_NIGHT, LW_V5_COURTYARD,
    LW_V5_KITCHEN, LW_V5_BEDROOM
} lw_v5_page_t;

typedef enum {
    LW_V5_BACK, LW_V5_PHOTO, LW_V5_PREVIOUS, LW_V5_NEXT, LW_V5_PAUSE,
    LW_V5_OPEN_ALBUM, LW_V5_OPEN_LETTER, LW_V5_OPEN_REMINDERS,
    LW_V5_OPEN_SETTINGS, LW_V5_OPEN_NIGHT, LW_V5_SET_TIME,
    LW_V5_SET_ANNIVERSARY, LW_V5_SET_INTERVAL, LW_V5_SET_NIGHT,
    LW_V5_SET_BRIGHTNESS, LW_V5_SET_VOLUME, LW_V5_CONFIRM,
    LW_V5_CANCEL, LW_V5_OPEN_COURTYARD, LW_V5_SET_WEATHER,
    LW_V5_WEATHER_AUTO, LW_V5_WEATHER_CLEAR, LW_V5_WEATHER_CLOUDY,
    LW_V5_WEATHER_OVERCAST, LW_V5_WEATHER_RAIN, LW_V5_WEATHER_STORM, LW_V5_WEATHER_SNOW,
    LW_V5_WIFI_BACKUP, LW_V5_WIFI_BACKUP_TOGGLE, LW_V5_WIFI_BACKUP_RETRY,
    LW_V5_WIFI_BACKUP_SWITCH, LW_V5_SET_MORE, LW_V5_MORE_EFFECTS,
    LW_V5_MORE_AMBIENCE, LW_V5_MORE_MUSIC, LW_V5_MORE_TEMPERATURE,
    LW_V5_LIFE_DIARY, LW_V5_LIFE_PREVIOUS, LW_V5_LIFE_NEXT, LW_V5_CONTROL_COUNT
} lw_v5_control_t;

/* Call on the LVGL thread after installing the clock and loading lw_content.
 * resource_root is already the littleworld directory. An empty root is valid. */
bool lw_v5_start(lw_system_t *system, const char *resource_root);

typedef struct {
    bool (*music)(bool play);
    void (*touch)(void);
    void (*screen)(bool blank);
    bool (*sync_time)(void);
    lw_persist_status_t (*persist_status)(void);
    bool (*wifi_backup_set)(bool enabled);
    bool (*wifi_backup_retry)(void);
} lw_v51_services_t;

bool lw_v51_start(lw_system_t *system, const char *resource_root,
                  const lw_v51_services_t *services);
void lw_v51_wake(void);
lw_date_t lw_v5_anniversary_start(void);
void lw_v5_stop(void);
lv_obj_t *lw_v5_root(void);
lw_v5_page_t lw_v5_page(void);
void lw_v5_show(lw_v5_page_t page);
lv_obj_t *lw_v5_control(lw_v5_control_t control);
lv_obj_t *lw_v5_letter_scroll(void);
const lv_font_t *lw_v5_body_font(void);

/* Where the SD card content lives; the typing font is read from there. */
const char *lw_v5_resource_root(void);

/* Diagnostics for the real simulator. Zero bytes means no decoded photo. */
unsigned lw_v5_photo_index(void);
size_t lw_v5_photo_bytes(void);
bool lw_v5_photo_paused(void);

#ifndef ESP_PLATFORM
/* Native acceptance test: observes only completed actor-owned bookshelf facts. */
unsigned lw_v51_resident_book_entries(unsigned actor);
#endif
