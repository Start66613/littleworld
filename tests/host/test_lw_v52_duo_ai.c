/* Strict local bridge mock: two fictional residents, no sockets. SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include "lw_v52_duo_ai.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s\n", __LINE__, #x); exit(1); } } while (0)

/* Simulate a LAN adapter selecting two separate authored personas using the
 * exact request body. No inherited session/actor data bypasses the wire. */
static size_t mock(const char *r, size_t n, char response[LW_DUO_AI_BODY_MAX + 1])
{
    if (n != LW_DUO_AI_REQUEST_SIZE || memcmp("LWAI1 ", r, 6) || r[14] != ' ' || r[19] != '\n' ||
        !strchr("ry", r[15]) || !strchr("crso", r[16]) || !strchr("dn", r[17]) ||
        (r[18] != '0' && r[18] != '1')) return 0;
    const unsigned first = (unsigned)(r[18] - '0');
    static const char *const lines[2] = {"窗外下雪了。", "再坐一会吧。"};
    const int size = snprintf(response, LW_DUO_AI_BODY_MAX + 1,
        "LWAI1 %.8s\n%u\t%c\t%s\n%u\t0\t%s\n", r + 6, first, r[15] == 'r' ? '1' : '2',
        lines[first], first ^ 1u, lines[first ^ 1u]);
    return size > 0 && size <= LW_DUO_AI_BODY_MAX ? (size_t)size : 0;
}

int main(void)
{
    char req[LW_DUO_AI_REQUEST_SIZE], response[LW_DUO_AI_BODY_MAX + 1];
    lw_duo_ai_t bridge;
    const lw_duo_ai_context_t room = {LW_DUO_AI_ROOM, LW_DUO_AI_SNOW, false, true};
    const lw_duo_ai_context_t courtyard = {LW_DUO_AI_YARD, LW_DUO_AI_SNOW, false, true};
    const lw_duo_ai_context_t covered = {LW_DUO_AI_ROOM, LW_DUO_AI_SNOW, false, false};
    lw_duo_ai_episode_t episode;
    lw_duo_ai_init(&bridge, 0x10);
    CHECK(lw_duo_ai_begin(&bridge, room, 0, 0, req) == 0);
    lw_duo_ai_consent(&bridge, 0, true);
    CHECK(lw_duo_ai_begin(&bridge, room, 0, 0, req) == 0);
    lw_duo_ai_consent(&bridge, 1, true);
    CHECK(lw_duo_ai_begin(&bridge, covered, 0, 0, req) == 0);
    CHECK(lw_duo_ai_begin(&bridge, room, 2, 0, req) == 0);

    const size_t request_size = lw_duo_ai_begin(&bridge, room, 1, 0, req);
    CHECK(request_size == sizeof(req));
    CHECK(!memcmp(req, "LWAI1 00000011 rsd1\n", sizeof(req)));
    CHECK(lw_duo_ai_begin(&bridge, room, 1, 0, req) == 0);
    size_t response_size = mock(req, request_size, response);
    CHECK(response_size != 0);
    CHECK(!lw_duo_ai_complete(&bridge, room, 50, 1, &episode));
    CHECK(lw_duo_ai_accept(&bridge, room, 80, (const uint8_t *)response, response_size));
    CHECK(!lw_duo_ai_accept(&bridge, room, 81, (const uint8_t *)response, response_size));
    const lw_duo_ai_turn_t *turn = lw_duo_ai_current(&bridge, room, 82);
    CHECK(turn && turn->actor == 1 && turn->action == LW_DUO_AI_LOOK_WINDOW &&
          !strcmp(turn->text, "再坐一会吧。"));
    CHECK(!lw_duo_ai_complete(&bridge, room, 90, 0, &episode));
    CHECK(!lw_duo_ai_complete(&bridge, room, 3000, 1, &episode));
    turn = lw_duo_ai_current(&bridge, room, 3001);
    CHECK(turn && turn->actor == 0 && turn->action == LW_DUO_AI_REST);
    CHECK(lw_duo_ai_complete(&bridge, room, 6000, 0, &episode));
    CHECK(episode.scene == room.scene && episode.weather == room.weather && episode.first == 1);
    CHECK(!lw_duo_ai_complete(&bridge, room, 6001, 0, &episode));
    CHECK(lw_duo_ai_current(&bridge, room, 6001) == NULL);

    CHECK(lw_duo_ai_begin(&bridge, room, 0, 10000, req));
    CHECK(!lw_duo_ai_accept(&bridge, room, 10001, (const uint8_t *)response, response_size));
    CHECK(lw_duo_ai_poll(&bridge, room, 10001) == LW_DUO_AI_LOCAL);
    CHECK(lw_duo_ai_begin(&bridge, courtyard, 0, 20000, req));
    response_size = mock(req, sizeof(req), response);
    response[17] = '1'; /* window action not allowed outdoors */
    CHECK(!lw_duo_ai_accept(&bridge, courtyard, 20001, (const uint8_t *)response, response_size));
    CHECK(lw_duo_ai_poll(&bridge, courtyard, 20001) == LW_DUO_AI_LOCAL);
    CHECK(lw_duo_ai_begin(&bridge, room, 0, UINT32_MAX - 999u, req));
    CHECK(lw_duo_ai_poll(&bridge, room, 1399u) == LW_DUO_AI_PENDING);
    CHECK(lw_duo_ai_poll(&bridge, room, 1400u) == LW_DUO_AI_LOCAL);
    CHECK(lw_duo_ai_begin(&bridge, room, 0, 30000, req));
    response_size = mock(req, sizeof(req), response);
    CHECK(lw_duo_ai_accept(&bridge, room, 30200, (const uint8_t *)response, response_size));
    CHECK(!lw_duo_ai_complete(&bridge, room, 33000, 0, &episode));
    CHECK(lw_duo_ai_current(&bridge, covered, 33001) == NULL);
    CHECK(!lw_duo_ai_complete(&bridge, room, 36000, 1, &episode));
    CHECK(lw_duo_ai_begin(&bridge, room, 0, 37000, req));
    lw_duo_ai_consent(&bridge, 1, false);
    CHECK(lw_duo_ai_poll(&bridge, room, 37001) == LW_DUO_AI_LOCAL);
    CHECK(!lw_duo_ai_begin(&bridge, room, 0, 37002, req));

    unsigned char overlong[] = {0xc0, 0x80}, surrogate[] = {0xed, 0xa0, 0x80},
        bidi[] = {0xe2, 0x80, 0xae}, noncharacter[] = {0xef, 0xbf, 0xbf},
        nul[] = {'a', 0, 'b'}, too_many[37];
    memset(too_many, 'a', sizeof(too_many));
    CHECK(lw_duo_ai_text((const uint8_t *)"雪落了。", strlen("雪落了。")));
    CHECK(!lw_duo_ai_text(overlong, sizeof(overlong)));
    CHECK(!lw_duo_ai_text(surrogate, sizeof(surrogate)));
    CHECK(!lw_duo_ai_text(bidi, sizeof(bidi)));
    CHECK(!lw_duo_ai_text(noncharacter, sizeof(noncharacter)));
    CHECK(!lw_duo_ai_text(nul, sizeof(nul)));
    CHECK(!lw_duo_ai_text(too_many, sizeof(too_many)));
    CHECK(!lw_duo_ai_text((const uint8_t *)"#legend", 7));
    puts("resident bridge: mock roundtrip, local fallback, journal gate and UTF-8 checks passed");
    return 0;
}
