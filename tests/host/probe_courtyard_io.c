/* Linux native probe: opt-in link wrapper, no fault code in firmware.
 * Run via tools/run_courtyard_io_probe.py. SPDX-License-Identifier: MIT */
#include "v5_host_test.h"
#include "host_runtime.h"
#include "host_display.h"
#include "lw_v5.h"
#include "lw_v51_courtyard.h"
#include "lw_v51_gift.h"
#include "lw_v52_weather_art.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { ITERATIONS = 100, PLATE_BYTES = 1228816 };
static const char probe_file[] = "courtyard-night.lwr";
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gate = PTHREAD_COND_INITIALIZER;
static atomic_int armed; /* 0 idle, 1 waiting for a target, 2 read entered */
static bool release_read, simulate_removal;

size_t __real_fread(void *dst, size_t size, size_t count, FILE *file);
ssize_t __real_read(int fd, void *dst, size_t count);

static bool should_inject_read_failure(int descriptor, size_t bytes)
{
    if (atomic_load(&armed) == 1 && bytes > 100000u) {
        char fd[80], path[768];
        snprintf(fd, sizeof(fd), "/proc/self/fd/%d", descriptor);
        ssize_t n = readlink(fd, path, sizeof(path) - 1u);
        if (n > 0) {
            path[n] = 0;
            const char *name = strrchr(path, '/');
            if (name && strcmp(name + 1, probe_file) == 0) {
                int want = 1;
                if (atomic_compare_exchange_strong(&armed, &want, 2)) {
                    /* Watchdog makes the test fail instead of hanging on an
                     * unfixed synchronous join. Hold outside the cache lock. */
                    struct timespec until;
                    clock_gettime(CLOCK_REALTIME, &until);
                    until.tv_sec += 5;
                    pthread_mutex_lock(&mutex);
                    while (!release_read && pthread_cond_timedwait(&gate, &mutex, &until) == 0) {}
                    const bool fail = simulate_removal;
                    pthread_mutex_unlock(&mutex);
                    if (fail) return true;
                }
            }
        }
    }
    return false;
}

size_t __wrap_fread(void *dst, size_t size, size_t count, FILE *file)
{
    return should_inject_read_failure(fileno(file), size * count) ? 0 :
           __real_fread(dst, size, count, file);
}

ssize_t __wrap_read(int fd, void *dst, size_t count)
{
    return should_inject_read_failure(fd, count) ? 0 : __real_read(fd, dst, count);
}

static void pause_ms(void)
{
    nanosleep(&(struct timespec){.tv_nsec = 2000000L}, NULL);
}

static int by_latency(const void *a, const void *b)
{
    double left = *(const double *)a, right = *(const double *)b;
    return (left > right) - (left < right);
}

static unsigned threads(void)
{
    FILE *f = fopen("/proc/self/status", "r");
    unsigned n = 0;
    if (f) {
        char row[100];
        while (fgets(row, sizeof(row), f) && sscanf(row, "Threads: %u", &n) != 1) {}
        fclose(f);
    }
    return n;
}

static void unblock(void)
{
    pthread_mutex_lock(&mutex);
    release_read = true;
    pthread_cond_broadcast(&gate);
    pthread_mutex_unlock(&mutex);
}

static bool probe(bool removal)
{
    lw_v5_show(LW_V5_COURTYARD);
    if (!v5_host_wait_for_courtyard()) return false;
    lw_file_cache_t *cache = lw_v52_weather_art_cache();
    if (!cache) return false;
    pthread_mutex_lock(&mutex);
    simulate_removal = removal;
    release_read = false;
    pthread_mutex_unlock(&mutex);
    atomic_store(&armed, 1);
    if (!lw_file_cache_prefetch(cache, probe_file, 0, PLATE_BYTES)) return false;
    for (unsigned i = 0; i < 500 && atomic_load(&armed) != 2; ++i) pause_ms();
    if (atomic_load(&armed) != 2) { atomic_store(&armed, 0); return false; }

    double latencies[ITERATIONS];
    const unsigned workers = threads();
    unsigned peak_threads = workers;
    bool ok = true;
    for (unsigned i = 0; i < ITERATIONS; ++i) {
        double start = host_wall_ms();
        lw_v5_show(LW_V5_HOME);
        latencies[i] = host_wall_ms() - start;
        ok &= lw_v5_page() == LW_V5_HOME && !lw_v51_courtyard_ready() &&
              lw_v52_weather_art_cache() == cache;
        if (latencies[i] >= 1000.0 || !ok) { unblock(); return false; }
        lw_v5_show(LW_V5_COURTYARD);
        unsigned n = threads();
        if (n > peak_threads) peak_threads = n;
    }
    lw_v5_show(LW_V5_HOME);
    ok &= lw_v52_weather_art_cache() == cache && lw_file_cache_stats(cache).loading == 1u;
    unblock();
    atomic_store(&armed, 0);

    /* No render can borrow a detached generation's bytes. A new request
     * after the stalled read retires must still complete normally. */
    for (unsigned i = 0; i < 500 && lw_file_cache_stats(cache).pending != 0; ++i) pause_ms();
    const uint8_t *stale = lw_file_cache_borrow_ready(cache, probe_file, 0, PLATE_BYTES);
    ok &= lw_file_cache_stats(cache).pending == 0 && stale == NULL;
    lw_file_cache_unborrow(cache, stale);
    lw_v5_show(LW_V5_COURTYARD);
    ok &= v5_host_wait_for_courtyard();
    const lw_v51_courtyard_assets_t stats = lw_v51_courtyard_asset_stats();
    qsort(latencies, ITERATIONS, sizeof(latencies[0]), by_latency);
    printf("%s, %u transitions, p50=%.3fms p95=%.3fms p99=%.3fms max=%.3fms, "
           "threads baseline/peak=%u/%u, bytes dry plate=%zu motion=%zu max clip=%zu\n",
           removal ? "injected short read" : "slow read", ITERATIONS, latencies[49], latencies[94],
           latencies[98], latencies[99], workers, peak_threads,
           stats.backdrop_bytes, stats.motion_bytes, stats.largest_motion_clip);
    return ok && peak_threads <= workers + 1u && stats.requested_plate_ready;
}

static bool measure_open(void)
{
    enum { SAMPLES = 30 };
    double first[SAMPLES], animated[SAMPLES], fresh_first = 0, fresh_animated = 0;
    for (unsigned i = 0; i < SAMPLES; ++i) {
        lw_v5_show(LW_V5_HOME);
        const double start = host_wall_ms();
        lw_v5_show(LW_V5_COURTYARD);
        first[i] = 0.0;
        for (unsigned wait = 0; wait < 500; ++wait) {
            v5_host_test_advance(25);
            if (first[i] == 0.0 && lw_v51_courtyard_backdrop_ready()) first[i] = host_wall_ms() - start;
            if (lw_v51_courtyard_ready()) break;
            pause_ms();
        }
        if (first[i] == 0.0 || !lw_v51_courtyard_ready()) return false;
        animated[i] = host_wall_ms() - start;
        if (i == 0) { fresh_first = first[i]; fresh_animated = animated[i]; }
    }
    qsort(first, SAMPLES, sizeof(first[0]), by_latency);
    qsort(animated, SAMPLES, sizeof(animated[0]), by_latency);
    printf("native open, first visit %.3f/%.3fms (plate/actors); "
           "%u visits p50/p95/p99 %.3f/%.3f/%.3fms (plate), %.3f/%.3f/%.3fms (actors)\n",
           fresh_first, fresh_animated, SAMPLES, first[14], first[28], first[29],
           animated[14], animated[28], animated[29]);
    return true;
}

int __wrap_v51_host_perf(const char *out, const lw_system_t *system)
{
    (void)out; (void)system;
    if (lw_v51_gift_active()) {
        v5_host_test_advance(550);
        lw_host_pointer_t *p = lw_host_pointer();
        p->x = 935; p->y = 51;
        p->pressed = true; v5_host_test_advance(48);
        p->pressed = false; v5_host_test_advance(96);
    }
    v5_host_test_clock((lw_date_t){2026, 11, 28}, 10, 27, true);
    v5_host_test_advance(1100);
    bool ok = measure_open() && probe(false) && probe(true);
    unblock();
    return ok ? 0 : 1;
}
