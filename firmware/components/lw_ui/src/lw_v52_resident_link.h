/* Optional Little World resident request bridge. SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    LW_RESIDENT_LINK_ACTION, LW_RESIDENT_LINK_WARDROBE, LW_RESIDENT_LINK_DIALOGUE
} lw_resident_link_kind_t;

typedef enum {
    LW_RESIDENT_LINK_CLEAR, LW_RESIDENT_LINK_CLOUDY, LW_RESIDENT_LINK_RAIN,
    LW_RESIDENT_LINK_STORM, LW_RESIDENT_LINK_SNOW, LW_RESIDENT_LINK_UNKNOWN
} lw_resident_link_weather_t;

typedef enum {
    LW_RESIDENT_LINK_EVENT_NONE, LW_RESIDENT_LINK_EVENT_READ_AND_RETURN
} lw_resident_link_event_t;

typedef enum { LW_RESIDENT_LINK_OFFLINE, LW_RESIDENT_LINK_MODEL } lw_resident_link_source_t;
enum { LW_RESIDENT_LINK_LINE_BYTES = 144, LW_RESIDENT_LINK_LINE_SCALARS = 48 };

typedef struct {
    uint32_t id;
    uint32_t options;                 /* move/outfit: nonempty subset of bits 0..3; dialogue: 0 */
    uint8_t role, kind, scene, weather, event; /* scene 0 room, 1 yard */
} lw_resident_link_request_t;

typedef struct {
    uint32_t id;
    uint8_t role, kind, choice, source; /* dialogue choice = UINT8_MAX */
    char line[LW_RESIDENT_LINK_LINE_BYTES + 1];
} lw_resident_link_reply_t;

/* Once per normal boot, never in safe mode. Only accepts a numerical RFC1918
 * URL with explicit port, and a separate 32..64 character bearer token.
 * No network runs here; the worker is idle until submit() succeeds. */
bool lw_resident_link_start(const char *url, const char *bearer);
/* Optional private card file: <resource_root>/device/reslink.cfg (LWAI1).
 * Performs only a bounded local file read; call once, not from the frame loop. */
bool lw_resident_link_start_configured(const char *resource_root);
bool lw_resident_link_enabled(void);
/* UI-thread-only, both nonblocking; no callbacks from the worker. A queued
 * result is only a proposal: the caller still checks scene, lease and
 * latest per-role request ID before applying. */
bool lw_resident_link_submit(const lw_resident_link_request_t *request);
bool lw_resident_link_poll(lw_resident_link_reply_t *reply);
