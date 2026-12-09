/* V5.2 resident bridge wire boundary. No transport, storage or model calls.
 * SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef enum { LW_DUO_AI_ROOM, LW_DUO_AI_YARD } lw_duo_ai_scene_t;
typedef enum { LW_DUO_AI_CLEAR, LW_DUO_AI_RAIN, LW_DUO_AI_SNOW, LW_DUO_AI_OTHER } lw_duo_ai_weather_t;
typedef enum { LW_DUO_AI_REST, LW_DUO_AI_LOOK_WINDOW, LW_DUO_AI_LOOK_YARD } lw_duo_ai_action_t;
typedef enum { LW_DUO_AI_LOCAL, LW_DUO_AI_PENDING, LW_DUO_AI_REMOTE } lw_duo_ai_source_t;

enum {
    LW_DUO_AI_LINE_MAX = 144,
    LW_DUO_AI_TEXT_CHAR_MAX = 36,
    LW_DUO_AI_REQUEST_SIZE = 20,
    LW_DUO_AI_BODY_MAX = 20 + 2 * (LW_DUO_AI_LINE_MAX + 6),
    LW_DUO_AI_REQUEST_MS = 2400,
    LW_DUO_AI_SHOW_MS = 18000,
};

typedef struct {
    lw_duo_ai_scene_t scene;
    lw_duo_ai_weather_t weather;
    bool night;
    bool visible;
} lw_duo_ai_context_t;

typedef struct {
    lw_duo_ai_action_t action;
    uint8_t actor;
    char text[LW_DUO_AI_LINE_MAX + 1];
} lw_duo_ai_turn_t;

typedef struct {
    lw_duo_ai_scene_t scene;
    lw_duo_ai_weather_t weather;
    bool night;
    uint8_t first;
} lw_duo_ai_episode_t;

/* Session nonce seed is supplied by the future authenticated transport.
 * IDs are correlations, not security tokens. No identity/private input
 * appears in this state, the request body, or the journal event. */
typedef struct {
    lw_duo_ai_context_t context;
    lw_duo_ai_turn_t turns[2];
    uint32_t sequence, started_ms;
    uint8_t first, displayed;
    lw_duo_ai_source_t source;
    bool allow[2];
} lw_duo_ai_t;

static inline void lw_duo_ai_init(lw_duo_ai_t *session, uint32_t nonce_seed)
{
    memset(session, 0, sizeof(*session));
    session->sequence = nonce_seed;
}

static inline void lw_duo_ai_local(lw_duo_ai_t *session)
{
    session->source = LW_DUO_AI_LOCAL;
    session->displayed = 0;
    memset(session->turns, 0, sizeof(session->turns));
}

static inline void lw_duo_ai_consent(lw_duo_ai_t *session, unsigned actor, bool allowed)
{
    if (actor > 1u) return;
    session->allow[actor] = allowed;
    if (!allowed) lw_duo_ai_local(session);
}

static inline void lw_duo_ai_hex(char dst[8], uint32_t id)
{
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 8; ++i) dst[i] = digits[(id >> (28u - i * 4u)) & 15u];
}

static inline bool lw_duo_ai_context_same(lw_duo_ai_context_t a, lw_duo_ai_context_t b)
{
    return a.visible && b.visible && a.scene == b.scene && a.weather == b.weather && a.night == b.night;
}

/* The local scheduler calls this only when it has a visible conversation
 * opportunity. No sockets here: the return value is a fixed-size HTTP body. */
static inline size_t lw_duo_ai_begin(lw_duo_ai_t *session, lw_duo_ai_context_t context,
                                     uint8_t first, uint32_t now, char request[LW_DUO_AI_REQUEST_SIZE])
{
    if (!session->allow[0] || !session->allow[1] || session->source != LW_DUO_AI_LOCAL ||
        !request || !context.visible || first > 1u || (unsigned)context.scene > LW_DUO_AI_YARD ||
        (unsigned)context.weather > LW_DUO_AI_OTHER || session->sequence == UINT32_MAX) return 0;
    memcpy(request, "LWAI1 ", 6);
    lw_duo_ai_hex(request + 6, ++session->sequence);
    request[14] = ' ';
    request[15] = context.scene == LW_DUO_AI_ROOM ? 'r' : 'y';
    request[16] = "crso"[context.weather];
    request[17] = context.night ? 'n' : 'd';
    request[18] = (char)('0' + first);
    request[19] = '\n';
    session->context = context;
    session->started_ms = now;
    session->first = first;
    session->source = LW_DUO_AI_PENDING;
    return LW_DUO_AI_REQUEST_SIZE;
}

static inline lw_duo_ai_source_t lw_duo_ai_poll(lw_duo_ai_t *session, lw_duo_ai_context_t current,
                                               uint32_t now)
{
    if (session->source != LW_DUO_AI_LOCAL) {
        const uint32_t max_ms = session->source == LW_DUO_AI_PENDING ? LW_DUO_AI_REQUEST_MS : LW_DUO_AI_SHOW_MS;
        if (!lw_duo_ai_context_same(session->context, current) || now - session->started_ms >= max_ms)
            lw_duo_ai_local(session);
    }
    return session->source;
}

static inline bool lw_duo_ai_text(const uint8_t *bytes, size_t length)
{
    if (!length || length > LW_DUO_AI_LINE_MAX || bytes[0] == ' ' || bytes[length - 1] == ' ')
        return false;
    unsigned count = 0;
    for (size_t at = 0; at < length;) {
        const uint8_t first = bytes[at++];
        uint32_t cp = first;
        unsigned tails = 0;
        if (first >= 0xc2 && first <= 0xdf) { cp &= 31u; tails = 1; }
        else if (first >= 0xe0 && first <= 0xef) { cp &= 15u; tails = 2; }
        else if (first >= 0xf0 && first <= 0xf4) { cp &= 7u; tails = 3; }
        else if (first >= 0x80) return false;
        if (tails > length - at) return false;
        for (unsigned i = 0; i < tails; ++i) {
            const uint8_t c = bytes[at++];
            if ((c & 0xc0u) != 0x80u) return false;
            cp = (cp << 6) | (c & 63u);
        }
        /* Reject overlong UTF-8, surrogate halves, Unicode whitespace/control
         * escapes, bidi overrides, and LVGL's potential recolor delimiter. */
        if ((tails == 2u && cp < 0x800u) || (tails == 3u && cp < 0x10000u) ||
            cp > 0x10ffffu || (cp >= 0xd800u && cp <= 0xdfffu) ||
            cp < 0x20u || (cp >= 0x7fu && cp <= 0x9fu) || cp == '#' || cp == 0xadu ||
            (cp >= 0x200bu && cp <= 0x200fu) || (cp >= 0x2028u && cp <= 0x202eu) ||
            (cp >= 0x2060u && cp <= 0x206fu) || cp == 0xfeffu ||
            (cp >= 0xfdd0u && cp <= 0xfdefu) || (cp & 0xffffu) >= 0xfffeu)
            return false;
        if (++count > LW_DUO_AI_TEXT_CHAR_MAX) return false;
    }
    return true;
}

static inline bool lw_duo_ai_parse(const lw_duo_ai_t *session, const uint8_t *body, size_t n,
                                   lw_duo_ai_turn_t out[2])
{
    if (!body || n < 27u || n > LW_DUO_AI_BODY_MAX) return false;
    char id[8];
    lw_duo_ai_hex(id, session->sequence);
    if (memcmp(body, "LWAI1 ", 6) || memcmp(body + 6, id, 8) || body[14] != '\n') return false;
    size_t cursor = 15;
    for (unsigned i = 0; i < 2; ++i) {
        if (n - cursor < 6u) return false;
        const uint8_t expected = (uint8_t)(session->first ^ i);
        if (body[cursor] != '0' + expected || body[cursor + 1] != '\t' || body[cursor + 3] != '\t')
            return false;
        const uint8_t action = body[cursor + 2];
        if (action == '0') out[i].action = LW_DUO_AI_REST;
        else if (action == '1' && session->context.scene == LW_DUO_AI_ROOM) out[i].action = LW_DUO_AI_LOOK_WINDOW;
        else if (action == '2' && session->context.scene == LW_DUO_AI_YARD) out[i].action = LW_DUO_AI_LOOK_YARD;
        else return false;
        cursor += 4;
        const uint8_t *end = memchr(body + cursor, '\n', n - cursor);
        if (!end) return false;
        const size_t length = (size_t)(end - (body + cursor));
        if (!lw_duo_ai_text(body + cursor, length)) return false;
        memcpy(out[i].text, body + cursor, length);
        out[i].text[length] = 0;
        out[i].actor = expected;
        cursor += length + 1;
    }
    return cursor == n;
}

static inline bool lw_duo_ai_accept(lw_duo_ai_t *session, lw_duo_ai_context_t current,
                                    uint32_t now, const uint8_t *body, size_t n)
{
    if (lw_duo_ai_poll(session, current, now) != LW_DUO_AI_PENDING) return false;
    lw_duo_ai_turn_t turns[2] = {0};
    if (!lw_duo_ai_parse(session, body, n, turns)) {
        /* No retry ladder: the scheduler can present offline dialogue now. */
        lw_duo_ai_local(session);
        return false;
    }
    memcpy(session->turns, turns, sizeof(turns));
    session->source = LW_DUO_AI_REMOTE;
    session->started_ms = now;
    return true;
}

static inline const lw_duo_ai_turn_t *lw_duo_ai_current(lw_duo_ai_t *session,
                                                       lw_duo_ai_context_t ctx, uint32_t now)
{
    return lw_duo_ai_poll(session, ctx, now) == LW_DUO_AI_REMOTE && session->displayed < 2u ?
        &session->turns[session->displayed] : NULL;
}

/* Call after each turn has actually completed on screen. Only the completed
 * second turn yields a single journalable nontext event; no inference text
 * reaches durable storage through this boundary. */
static inline bool lw_duo_ai_complete(lw_duo_ai_t *session, lw_duo_ai_context_t ctx,
                                      uint32_t now, unsigned actor, lw_duo_ai_episode_t *event)
{
    const lw_duo_ai_turn_t *turn = lw_duo_ai_current(session, ctx, now);
    if (!turn || turn->actor != actor) return false;
    if (++session->displayed < 2u) return false;
    if (event) *event = (lw_duo_ai_episode_t){ctx.scene, ctx.weather, ctx.night, session->first};
    lw_duo_ai_local(session);
    return event != NULL;
}
