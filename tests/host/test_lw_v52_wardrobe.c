/* Headless tests for the wardrobe renderer/AI adapter boundary. SPDX-License-Identifier: MIT */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "lw_v52_wardrobe.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define BASE LW_OUTFIT_BIT(LW_OUTFIT_BASE)
#define KNITS LW_OUTFIT_BIT(LW_OUTFIT_KNITS)
#define WINTER LW_OUTFIT_BIT(LW_OUTFIT_WINTER)
#define LOUNGE LW_OUTFIT_BIT(LW_OUTFIT_LOUNGE)
#define ALL (BASE | KNITS | WINTER | LOUNGE)

int main(void)
{
    lw_env_state_t *weather=lw_environment_shared();
    lw_env_neutral(weather);
    weather->sky=LW_ENV_SKY_CLEAR;
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, false, true, 30), ALL)==LW_OUTFIT_BASE);
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, false, true, 15), ALL)==LW_OUTFIT_LOUNGE);
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, true, true, 15), LOUNGE)==LW_OUTFIT_LOUNGE);
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, true, true, 3), ALL)==LW_OUTFIT_WINTER);
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, false, false, 3), ALL)==LW_OUTFIT_BASE);
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, true, true, NAN), ALL)==LW_OUTFIT_BASE);
    weather->sky=LW_ENV_SKY_RAIN;
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, true, false, 0), ALL)==LW_OUTFIT_KNITS);
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, true, false, 0), LOUNGE)==LW_OUTFIT_BASE);
    weather->sky=LW_ENV_SKY_SNOW;
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, true, true, 35), LOUNGE)==LW_OUTFIT_BASE);
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, true, true, 35), ALL)==LW_OUTFIT_WINTER);
    CHECK(lw_wardrobe_local(lw_wardrobe_context(weather, false, true, 35), ALL)==LW_OUTFIT_KNITS);

    lw_wardrobe_query_t req;
    CHECK(!lw_v52_wardrobe_ai_begin(0, false, ALL, 10, &req));
    CHECK(lw_v52_wardrobe_pick(0, false, 0, 10)==LW_OUTFIT_BASE);
    lw_v52_wardrobe_ai_enable(0, true);
    CHECK(!lw_v52_wardrobe_ai_begin(1, false, ALL, 11, &req));
    CHECK(!lw_v52_wardrobe_ai_begin(0, true, LOUNGE, 11, &req));
    CHECK(lw_v52_wardrobe_ai_begin(0, false, ALL, 12, &req));
    CHECK(req.actor==0 && req.suggested==LW_OUTFIT_KNITS && req.choices==(BASE|KNITS|LOUNGE));
    CHECK(!lw_v52_wardrobe_ai_begin(0, false, ALL, 13, &req));
    CHECK(!lw_v52_wardrobe_ai_accept(1, false, ALL, 14, req.id, LW_OUTFIT_LOUNGE));
    CHECK(!lw_v52_wardrobe_ai_accept(0, true, ALL, 14, req.id, LW_OUTFIT_LOUNGE));
    CHECK(!lw_v52_wardrobe_ai_accept(0, false, ALL, 14, req.id+1u, LW_OUTFIT_LOUNGE));
    CHECK(lw_v52_wardrobe_ai_accept(0, false, ALL, 15, req.id, LW_OUTFIT_LOUNGE));
    CHECK(!lw_v52_wardrobe_ai_accept(0, false, ALL, 16, req.id, LW_OUTFIT_LOUNGE));
    CHECK(lw_v52_wardrobe_pick(0, false, ALL, 20)==LW_OUTFIT_LOUNGE);
    CHECK(lw_v52_wardrobe_pick(1, false, ALL, 20)==LW_OUTFIT_KNITS);
    CHECK(lw_v52_wardrobe_pick(0, true, ALL, 20)==LW_OUTFIT_WINTER);
    CHECK(lw_v52_wardrobe_pick(0, false, KNITS, 20)==LW_OUTFIT_KNITS);
    CHECK(lw_v52_wardrobe_ai_begin(0, false, ALL, 21, &req));
    CHECK(!lw_v52_wardrobe_ai_accept(0, false, KNITS, 22, req.id, LW_OUTFIT_LOUNGE));
    CHECK(!lw_v52_wardrobe_ai_accept(0, false, ALL, 23, req.id, LW_OUTFIT_LOUNGE));
    CHECK(lw_v52_wardrobe_ai_begin(0, true, ALL, 24, &req));
    weather->sky=LW_ENV_SKY_RAIN;
    CHECK(!lw_v52_wardrobe_ai_accept(0, true, ALL, 25, req.id, LW_OUTFIT_WINTER));
    CHECK(lw_v52_wardrobe_ai_begin(0, true, ALL, UINT32_MAX-4u, &req));
    CHECK(!lw_v52_wardrobe_ai_accept(0, true, ALL, 2395, req.id, LW_OUTFIT_KNITS));
    CHECK(lw_v52_wardrobe_ai_begin(0, true, ALL, 2396, &req));
    CHECK(!lw_v52_wardrobe_ai_accept(0, true, ALL, 2397, req.id, (lw_outfit_t)123));
    CHECK(lw_v52_wardrobe_ai_begin(0, true, ALL, 2398, &req));
    lw_v52_wardrobe_ai_enable(0, false);
    CHECK(!lw_v52_wardrobe_ai_accept(0, true, ALL, 2399, req.id, LW_OUTFIT_KNITS));

    weather->sky=LW_ENV_SKY_CLEAR;
    lw_v52_wardrobe_observe_temperature(true, 12.5f);
    CHECK(lw_v52_wardrobe_pick(0, false, ALL, 2400)==LW_OUTFIT_LOUNGE);
    lw_v52_wardrobe_observe_temperature(false, 12.5f);
    CHECK(lw_v52_wardrobe_pick(0, false, ALL, 2401)==LW_OUTFIT_BASE);
    puts("wardrobe: weather, safe fallback and per-resident adapter validated");
    return 0;
}
