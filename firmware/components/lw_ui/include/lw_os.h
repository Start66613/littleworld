/* Independent OS prototype entry; stable shell stays available. SPDX-License-Identifier: MIT */
#pragma once
#include "lw_system.h"
#include "lw_duo_view.h"
#include "lw_rpg_view.h"
typedef enum { OS_DESKTOP,OS_WORLD,OS_SETTINGS,OS_THEMES,OS_ALBUM,OS_MEMORIES,OS_MUSIC,OS_GAMES,OS_PET,OS_RPG,OS_ALMANAC } lw_os_page_t;
typedef enum { OS_OVER_NONE,OS_OVER_CONTROL,OS_OVER_WIFI,OS_OVER_PASSWORD,OS_OVER_LOCK,OS_OVER_LETTER,OS_OVER_EDIT,OS_OVER_STORY } lw_os_overlay_t;
typedef enum {
    OC_HOME,OC_WORLD,OC_ALBUM,OC_MEMORIES,OC_MUSIC,OC_GAMES,OC_SETTINGS,OC_CONTROL,OC_CLOSE,OC_BACK,
    OC_WIFI,OC_WIFI_TOGGLE,OC_SCAN,OC_AP0,OC_AP1,OC_AP2,OC_PASSWORD,OC_CONNECT,OC_DISCONNECT,OC_FORGET,
    OC_BRIGHTNESS,OC_VOLUME,OC_MUTE,OC_DND,OC_THEMES,OC_THEME0,OC_THEME1,OC_THEME2,OC_APPLY,OC_CANCEL,
    OC_LOCK,OC_UNLOCK,OC_EDITOR,OC_ENVELOPE,OC_WIDGETS,OC_WALLPAPER,OC_PLAY,OC_SCREEN_OFF,
    OC_NETWORK,OC_DISPLAY,OC_SOUND,OC_PERSONAL,OC_TIME,OC_STORAGE,OC_ABOUT,OC_DEVELOPER,
    OC_GREET,OC_LETTER,OC_REST,OC_BRIGHT_VALUE,OC_VOLUME_VALUE,OC_WIFI_STATUS,OC_KEYBOARD,OC_PET,OC_REFRESH,OC_LOCK_CLOCK,OC_LOCK_DATE,OC_LOCK_LOVE,OC_RPG,
    OC_MOTION,OC_MOTION_FULL,OC_MOTION_REDUCED,OC_MOTION_OFF,OC_SETTINGS_BACK,OC_ANNIVERSARY,OC_WINDOW,OC_SOFA,OC_ROOM_PHOTO,OC_DOCK_TOGGLE,OC_TIME_AUTO,OC_DAWN,OC_DAY,OC_DUSK,OC_NIGHT,OC_DEEP_NIGHT,OC_STORY_NEXT,OC_STORY_SKIP,OC_STORY_ENTER,
    OC_ALMANAC,OC_ALMANAC_WALK,OC_ALMANAC_COLLECTION,OC_ALMANAC_TRAIL0,OC_ALMANAC_TRAIL1,OC_ALMANAC_TRAIL2,OC_ALMANAC_CLAIM,OC_ALMANAC_NEWER,OC_ALMANAC_OLDER,OC_TIME_MANUAL,OC_COUNT
} lw_os_control_t;
bool lw_os_start(lw_system_t *,const lw_actor_art_t [2]);
void lw_os_stop(void);
void lw_os_open(lw_os_page_t);
void lw_os_show(lw_os_overlay_t);
/* Ask the OS to run a control as if it had been tapped. The click handlers only
 * queue the id and the tick applies it, so this is safe to call from another
 * task (for example the console), unlike sending an LVGL event by hand. */
void lw_os_activate(lw_os_control_t id);
/* The lakeside almanac also has a console entry: the board has no obvious way
 * to open a page the launcher does not list, and it is the only screen that
 * needs a clock the user can set by hand. */
void lw_os_open_almanac(void);
uint32_t lw_os_almanac_count(void);
/* Replay the 《拾取回忆》 story from the start (memories page entry);
 * never lowers the stored progress. */
void lw_os_story_replay(void);
/* 《拾取回忆》 progress: 0 = not started, 1..LW_STORY_FRAGMENTS = that many
 * fragments collected, LW_STORY_DONE = finished.  Kept in its own versioned
 * record ("lwstory"), so the .lwr save format is not involved.  Declared here
 * as well as in lw_ui/src/lw_app_state.h because the console command lives in
 * the main component, which cannot see that private header. */
#define LW_STORY_FRAGMENTS 6u
#define LW_STORY_DONE 7u
unsigned lw_story_progress(void);
void lw_story_progress_set(unsigned progress);
lv_obj_t *lw_os_control(lw_os_control_t);
lv_obj_t *lw_os_root(void);
lw_os_page_t lw_os_page(void);
lw_os_overlay_t lw_os_overlay(void);
void lw_os_notify(const char *);
/* Configure before start; backend must outlive the OS. NULL = session-only. */
void lw_os_rpg_storage(const lw_rpg_view_host_t *);
const lw_rpg_state_t *lw_os_rpg_state(void);
bool lw_os_rpg_has_art(void);
lv_obj_t *lw_os_rpg_actor(unsigned);
/* RPG page cost counters; zeroed when the page is closed. */
void lw_os_rpg_perf(lw_rpg_perf_t *out);
void lw_os_rpg_perf_reset(void);
/* UI-thread capability snapshot; no driver initialization. Call before start
 * or after a backend capability change. NULL derives existing backend callbacks. */
typedef enum { LW_SERVICE_UNAVAILABLE,LW_SERVICE_SIMULATED,LW_SERVICE_READY } lw_service_state_t;
typedef struct { lw_service_state_t brightness,volume,wifi,audio,storage; } lw_os_capabilities_t;
void lw_os_capabilities(const lw_os_capabilities_t *);
bool lw_os_volume_available(void);
void lw_os_boot(void);
bool lw_os_boot_active(void);
lv_obj_t *lw_os_control_panel(void);
const lw_duo_t *lw_os_duo_state(void);
const char *lw_os_actor_clip(unsigned);
uint16_t lw_os_actor_frame(unsigned);
bool lw_os_dock_expanded(void);
/* UI-only attention hint; no saved preference or backend operation. */
void lw_os_scene_focus(bool focused);
/* Scheduler evidence for the performance work. The OS tick is an LVGL timer
 * registered for 20 ms; the gap between two calls is the real latency the user
 * feels. A gap far above 20 ms means the LVGL task is starved (slow draw, slow
 * flush or a blocking call inside a timer), not that the animation is too slow.
 * Returns the number of ticks and the worst/average gap in milliseconds. */
void lw_os_tick_stats(uint32_t *calls, uint32_t *max_gap_ms, uint32_t *avg_gap_ms);
void lw_os_tick_stats_reset(void);
/* Why a page can stop moving.  Three things gate the desktop animation and the
 * panel repaint, and from a screenshot they all look the same: invalidation
 * left disabled by a leaked freeze, a splash overlay that never got deleted, or
 * a splash that is still holding the "don't animate yet" gate.  Reading them
 * here saves guessing from pictures. */
typedef struct {
    int frozen;              /* 1 while build-time invalidation freeze is held */
    int boot_alive;          /* 1 while the splash overlay object still exists */
    uint32_t boot_visible_ms;/* 0 until the splash starts fading */
    int invalidation_enabled;/* what the display itself thinks */
} lw_os_gate_t;
void lw_os_gates(lw_os_gate_t *out);
/* Ambient standby: after 30 s without a touch the desk ornament turns into its
 * lock-screen face. Armed by default. The host contract suite disarms it - it
 * simulates far more than 30 s of idle time in most scenarios, so with the
 * standby screen armed the harness kept landing behind the lock overlay. */
void lw_os_ambient_autolock(bool on);
bool lw_os_ambient_autolock_enabled(void);

/* Boot-animation evidence (V4.4 P0-D). The boot overlay is the first thing the
 * user sees, and it is also the first frame the LVGL task has to produce while
 * the card read-ahead worker and the character sprites are already running.
 *
 * `frames` counts OS ticks that ran while the boot overlay existed, so
 * frames/elapsed is the rate the overlay was actually animated at - a 2000 ms
 * animation at 20 ms/tick is 100 frames, and anything far below that is the
 * scheduler, not the animation, deciding the look.
 *
 * `elapsed_ms` is wall clock from lw_os_boot() to the overlay being deleted
 * (or to now, while it is still up). `visible_ms` is the same but stops at the
 * fade-out start, i.e. how long the logo and leaves were fully visible. */
typedef struct {
    uint32_t frames, elapsed_ms, visible_ms;
    bool active, skipped;
} lw_os_boot_stats_t;
void lw_os_boot_stats(lw_os_boot_stats_t *out);

/* Where the first-frame budget goes (V4.6). `lw_os_start()` builds the whole
 * first screen synchronously inside the LVGL lock, and on the board that
 * measured 1.2 s before the panel showed anything. These are the times of the
 * last build, so a capture taken later still reports the numbers:
 *
 *   wall_ms   clean + wallpaper + ambience tint + content box
 *   page_ms   the page itself (desk objects, furniture, RSS sprites, app)
 *   status_ms the top bar
 *   dock_ms   the six dock items (each one is a skinned 9-piece button)
 *   tail_ms   refresh() + first sprite paint + page motion
 *
 * `splash_ms` is wall clock to the first flush: before V4.6 that whole stretch
 * was spent in front of a black screen, now it is where the title card shows.
 * `build_ms` is the end of the synchronous build, where the intro animation
 * starts, so the boot timeline runs from there.
 * `first_frame_ms` is the display's own FLUSH_FINISH, which on this panel can
 * lag the flush request by a whole build because the event arrives from the
 * DPI signal rather than from lv_refr_now(). */
typedef struct {
    uint32_t renders;
    uint32_t last_total_ms, wall_ms, page_ms, status_ms, dock_ms, tail_ms;
    uint32_t splash_ms, build_ms, first_frame_ms;
    /* Overlays (control centre, Wi-Fi, password, lock, letter) are built on the
     * running page instead of through render(), so they need their own two
     * numbers: how many have been built, and how long the last one took. */
    uint32_t overlays, overlay_ms;
    /* Frames that took 50 ms or more, and the last one's cost. A page that
     * averages 20 ms can still hide a one second stall, and sched's max_gap
     * cannot say whether that stall was one frame or twenty. */
    uint32_t frame_slow, frame_last_ms;
} lw_os_frame_stats_t;
void lw_os_frame_stats(lw_os_frame_stats_t *out);

/* Diagnostics only: the overlay probe reports how much read-ahead is still
 * queued, because a user tap that lands while the boot prefetch is draining
 * waits behind it. Host builds never bind a cache and simply report zero. */
struct lw_file_cache;
void lw_os_bind_cache(struct lw_file_cache *);

