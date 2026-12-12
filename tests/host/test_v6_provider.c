/* Native socket round-trip through the V6 relay. SPDX-License-Identifier: MIT */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#ifdef _WIN32
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "lw_v6_provider.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "failed at %d: %s\n", __LINE__, #expr); return 1; } } while (0)

static uint32_t monotonic_ms(void)
{
#ifdef _WIN32
    return (uint32_t)GetTickCount64();
#else
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return 0;
    return (uint32_t)((uint64_t)t.tv_sec * 1000u + (unsigned)t.tv_nsec / 1000000u);
#endif
}

static void yield_cpu(void)
{
#ifdef _WIN32
    Sleep(2);
#else
    const struct timespec t = {0, 2000000};
    (void)nanosleep(&t, NULL);
#endif
}

static bool launch(const lw_v6_provider_request_t *request)
{
    const uint32_t begin = monotonic_ms();
    do {
        if (lw_v6_provider_submit(request)) return true;
        yield_cpu();
    } while (monotonic_ms() - begin < 200u);
    return false;
}

static bool fetch_uint(const char *text, uint32_t *out)
{
    char *end;
    errno = 0;
    const unsigned long value = strtoul(text, &end, 10);
    if (!*text || *end || errno || value > (unsigned long)UINT32_MAX) return false;
    *out = (uint32_t)value;
    return true;
}

int main(int argc, char **argv)
{
    CHECK(argc == 2 || argc == 6);
    const char *expected = argv[1];
    CHECK(!lw_v6_provider_enabled());
    const char *token = getenv("LW_V6_BRIDGE_TOKEN");
    CHECK(token);
    CHECK(!lw_v6_provider_start("http://8.8.8.8:8786/v1/life/decision", token));
    CHECK(!lw_v6_provider_start("http://192.168.1.1:8786/path", token));
    CHECK(!lw_v6_provider_start("https://127.0.0.1:8786/v1/life/decision", token));
    CHECK(!lw_v6_provider_start("http://127.000.0.1:8786/v1/life/decision", token));
    CHECK(!lw_v6_provider_start("http://127.0.0.1:8786/v1/life/decision", "short"));
    CHECK(lw_v6_provider_start_configured(getenv("LW_V6_TEST_RESOURCE_ROOT")));
    CHECK(lw_v6_provider_enabled());

    lw_v6_provider_request_t q[2] = {
        {
            .id = 17, .generation = 8, .day = 2093, .actor = 0, .room = 0, .weather = 0,
            .hour = 7, .energy = 26, .hunger = 79, .comfort = 52, .mood = 64,
            .affinity = 41, .plant = 90, .literary = 37, .count = 4, .memory_count = 1,
            .choices = {{LW_V6_ADVICE_IDLE, 0}, {LW_V6_ADVICE_REST, 0},
                        {LW_V6_ADVICE_MOVE, 1}, {LW_V6_ADVICE_MOVE, 2}},
            .memories = {{LW_V6_ADVICE_LOOK_WINDOW, 0, 1}},
        },
        {
            .id = 17, .generation = 10, .day = 2093, .actor = 1, .room = 0, .weather = 2,
            .hour = 7, .energy = 86, .hunger = 20, .comfort = 78, .mood = 73,
            .affinity = 86, .plant = 22, .literary = 93, .count = 4,
            .choices = {{LW_V6_ADVICE_IDLE, 0}, {LW_V6_ADVICE_READ, 3},
                        {LW_V6_ADVICE_READ, 5}, {LW_V6_ADVICE_TALK, 0}},
        },
    };
    if (argc == 6) {
        lw_v6_provider_evidence_t *e = &q[1].reading;
        CHECK(strlen(argv[2]) < sizeof(e->slug));
        memcpy(e->slug, argv[2], strlen(argv[2]) + 1);
        CHECK(fetch_uint(argv[3], &e->revision));
        CHECK(fetch_uint(argv[4], &e->page));
        CHECK(fetch_uint(argv[5], &e->page_crc32));
        e->event = 42;
    }
    lw_v6_provider_request_t bad = q[0];
    bad.actor = 2;
    CHECK(!lw_v6_provider_submit(&bad));
    bad = q[0];
    bad.choices[3] = bad.choices[2];
    CHECK(!lw_v6_provider_submit(&bad));
    bad = q[0];
    bad.reading.slug[0] = 'x';
    CHECK(!lw_v6_provider_submit(&bad));

    const uint32_t start = monotonic_ms();
    CHECK(launch(&q[0]));
    CHECK(launch(&q[1]));
    CHECK(!lw_v6_provider_submit(&q[0]));
    CHECK(!lw_v6_provider_submit(&q[1]));
    const uint32_t submission_ms = monotonic_ms() - start;
    CHECK(submission_ms < 500u);

    unsigned received = 0;
    size_t longest_ms = 0;
    while (received != 3u && monotonic_ms() - start < LW_V6_PROVIDER_LEASE_MS + 1000u) {
        lw_v6_provider_reply_t answer;
        if (!lw_v6_provider_poll(&answer)) {
            yield_cpu();
            continue;
        }
        CHECK(answer.actor < 2);
        const unsigned actor = answer.actor;
        CHECK(!(received & (1u << actor)));
        CHECK(answer.id == q[actor].id && answer.generation == q[actor].generation);
        CHECK(strcmp(lw_v6_provider_status_name(answer.status), expected) == 0);
        if (answer.status == LW_V6_PROVIDER_MODEL_LOCAL || answer.status == LW_V6_PROVIDER_MODEL_DEEPSEEK) {
            CHECK(lw_v6_provider_reply_matches(&answer, &q[actor]));
            CHECK(!lw_v6_provider_reply_matches(&answer, &q[actor ^ 1u]));
            lw_v6_provider_request_t stale = q[actor];
            stale.generation += 1;
            CHECK(!lw_v6_provider_reply_matches(&answer, &stale));
            stale = q[actor];
            stale.count = answer.slot;
            CHECK(!lw_v6_provider_reply_matches(&answer, &stale));
            CHECK(answer.usage_flags & LW_V6_PROVIDER_ATTEMPTED);
        } else {
            CHECK(!lw_v6_provider_reply_matches(&answer, &q[actor]));
            CHECK(answer.slot == LW_V6_PROVIDER_NO_SLOT);
        }
        CHECK(!answer.evidence || (answer.evidence == q[actor].reading.event && answer.quote[0] && answer.reflection[0]));
        printf("actor=%u source=%s slot=%u reason=%u lease_ms=%u evidence=%u prompt=%u output=%u cached=%u flags=%u\n",
               actor, expected, (unsigned)answer.slot, (unsigned)answer.reason, (unsigned)answer.elapsed_ms,
               (unsigned)answer.evidence, (unsigned)answer.prompt_tokens, (unsigned)answer.completion_tokens,
               (unsigned)answer.cached_tokens, (unsigned)answer.usage_flags);
        if (answer.evidence)
            printf("actor=%u grounded quote=%s tentative reflection=%s\n", actor, answer.quote, answer.reflection);
        lw_v6_provider_actor_stats_t stats;
        lw_v6_provider_stats(actor, &stats);
        CHECK(stats.submitted == 1u && stats.busy >= 1u && stats.status[answer.status] == 1u);
        CHECK(stats.prompt_tokens == answer.prompt_tokens && stats.completion_tokens == answer.completion_tokens);
        received |= 1u << actor;
        if (answer.elapsed_ms > longest_ms) longest_ms = answer.elapsed_ms;
    }
    CHECK(received == 3u);
    printf("two independent slots, submission_ms=%u longest_lease_ms=%zu\n", (unsigned)submission_ms, longest_ms);
    return 0;
}
