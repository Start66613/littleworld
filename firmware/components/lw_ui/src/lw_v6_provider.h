/* Little World V6 optional resident advice. SPDX-License-Identifier: MIT */
#ifndef LW_V6_PROVIDER_H
#define LW_V6_PROVIDER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    LW_V6_PROVIDER_ACTORS = 2,
    LW_V6_PROVIDER_MAX_OPTIONS = 12,
    LW_V6_PROVIDER_MAX_MEMORIES = 3,
    LW_V6_PROVIDER_SLUG_BYTES = 48,
    LW_V6_PROVIDER_QUOTE_BYTES = 96,
    LW_V6_PROVIDER_REFLECTION_BYTES = 144,
    LW_V6_PROVIDER_LEASE_MS = 9000,
    LW_V6_PROVIDER_NO_SLOT = 255
};

typedef enum {
    LW_V6_ADVICE_IDLE = 0, LW_V6_ADVICE_MOVE, LW_V6_ADVICE_REST, LW_V6_ADVICE_READ,
    LW_V6_ADVICE_RETURN_BOOK, LW_V6_ADVICE_WATCH_PET, LW_V6_ADVICE_PET_CAT,
    LW_V6_ADVICE_PET_DOG, LW_V6_ADVICE_LOOK_WINDOW, LW_V6_ADVICE_STROLL,
    LW_V6_ADVICE_TALK, LW_V6_ADVICE_SLEEP, LW_V6_ADVICE_COOK, LW_V6_ADVICE_EAT,
    LW_V6_ADVICE_CHANGE, LW_V6_ADVICE_TIDY, LW_V6_ADVICE_INSPECT_FRIDGE,
    LW_V6_ADVICE_WAIT_AT_TABLE, LW_V6_ADVICE_OBSERVE_GARDEN, LW_V6_ADVICE_THINK,
    LW_V6_ADVICE_SHARE_READING, LW_V6_ADVICE_WATCH_STOVE, LW_V6_ADVICE_CHECK_WARDROBE,
    LW_V6_ADVICE_WAKE, LW_V6_ADVICE_ACTION_COUNT
} lw_v6_advice_action_t;

typedef enum {
    LW_V6_PROVIDER_OFFLINE = 0,
    LW_V6_PROVIDER_MODEL_LOCAL,
    LW_V6_PROVIDER_MODEL_DEEPSEEK,
    LW_V6_PROVIDER_THROTTLED,
    LW_V6_PROVIDER_BUDGET,
    LW_V6_PROVIDER_BUSY,
    LW_V6_PROVIDER_UPSTREAM,
    LW_V6_PROVIDER_INVALID,
    LW_V6_PROVIDER_TIMEOUT,
    LW_V6_PROVIDER_TRANSPORT,
    LW_V6_PROVIDER_STATUS_COUNT
} lw_v6_provider_status_t;

typedef enum {
    LW_V6_ADVICE_REASON_NONE = 0,
    LW_V6_ADVICE_REASON_NEED,
    LW_V6_ADVICE_REASON_WEATHER,
    LW_V6_ADVICE_REASON_INTEREST,
    LW_V6_ADVICE_REASON_COMPANY,
    LW_V6_ADVICE_REASON_CONTINUE,
    LW_V6_ADVICE_REASON_QUIET,
    LW_V6_ADVICE_REASON_NOVELTY,
    LW_V6_ADVICE_REASON_COUNT
} lw_v6_advice_reason_t;

enum {
    LW_V6_PROVIDER_USAGE_REPORTED = 1u,
    LW_V6_PROVIDER_CACHE_REPORTED = 2u,
    LW_V6_PROVIDER_ATTEMPTED = 4u
};

typedef struct { uint8_t action, target; } lw_v6_provider_choice_t;
/* Optional public summary of a genuine completed activity owned by the actor. */
typedef struct { uint8_t action, room, age_hours; } lw_v6_provider_memory_t;

typedef struct {
    uint32_t event;          /* verified native event ID, zero means no reading evidence */
    uint32_t revision;       /* exact book body CRC32 from the public index */
    uint32_t page;           /* zero-based spread number */
    uint32_t page_crc32;     /* CRC32 of the exact read range */
    char slug[LW_V6_PROVIDER_SLUG_BYTES];
} lw_v6_provider_evidence_t;

typedef struct {
    uint32_t id, generation, day;
    uint8_t actor;           /* 0 or 1 */
    uint8_t room;            /* living=0, yard=1, kitchen=2, bedroom=3, bath entry=4 */
    uint8_t weather;         /* clear=0, cloudy=1, rain=2, storm=3, snow=4, unknown=5, overcast=6 */
    uint8_t hour;            /* 0..23 */
    uint8_t energy, hunger, comfort, mood, affinity, plant, literary; /* 0..100 */
    uint8_t count, memory_count;
    lw_v6_provider_choice_t choices[LW_V6_PROVIDER_MAX_OPTIONS];
    lw_v6_provider_memory_t memories[LW_V6_PROVIDER_MAX_MEMORIES];
    lw_v6_provider_evidence_t reading;
} lw_v6_provider_request_t;

typedef struct {
    uint32_t id, generation;
    uint32_t evidence, prompt_tokens, completion_tokens, cached_tokens, elapsed_ms;
    uint8_t actor, slot, reason, status, usage_flags;
    char quote[LW_V6_PROVIDER_QUOTE_BYTES + 1];
    char reflection[LW_V6_PROVIDER_REFLECTION_BYTES + 1];
} lw_v6_provider_reply_t;

typedef struct {
    uint32_t submitted, busy;
    uint32_t status[LW_V6_PROVIDER_STATUS_COUNT];
    uint32_t upstream_attempts, attempts_without_usage;
    uint64_t prompt_tokens, completion_tokens, cached_tokens;
} lw_v6_provider_actor_stats_t;

/* Initialization is optional and boot-only. Once started, the endpoint is
 * immutable until process exit or reboot. The legacy resident bridge has its
 * own configuration. UI thread owns every API here. */
bool lw_v6_provider_start(const char *url, const char *bearer);
bool lw_v6_provider_start_configured(const char *resource_root);
bool lw_v6_provider_enabled(void);

/* Both operations return immediately. Each actor can own one in-flight
 * request. Caller retains the offered menu and checks generation, expiry
 * and current action legality before accepting a proposal into its plan. */
bool lw_v6_provider_submit(const lw_v6_provider_request_t *request);
bool lw_v6_provider_poll(lw_v6_provider_reply_t *reply);
bool lw_v6_provider_reply_matches(const lw_v6_provider_reply_t *reply,
                                  const lw_v6_provider_request_t *request);
void lw_v6_provider_stats(unsigned actor, lw_v6_provider_actor_stats_t *out);
const char *lw_v6_provider_status_name(unsigned status);

#endif
