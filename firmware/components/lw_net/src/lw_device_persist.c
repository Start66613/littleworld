/* SPDX-License-Identifier: MIT */
#include "lw_device_persist.h"

#include <string.h>
#include "lw_device_tf.h"
#include "lw_wifi_store.h"

#if defined(ESP_PLATFORM) && !defined(LW_PERSIST_TEST)
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t s_task;
#define LOCK() portENTER_CRITICAL(&s_lock)
#define UNLOCK() portEXIT_CRITICAL(&s_lock)
#elif defined(LW_PERSIST_TEST)
#include <pthread.h>
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() ((void)pthread_mutex_lock(&s_lock))
#define UNLOCK() ((void)pthread_mutex_unlock(&s_lock))
#else
#define LOCK() ((void)0)
#define UNLOCK() ((void)0)
#endif

typedef enum { JOIN_SAVE, JOIN_LOAD, FORGET, BACKUP_ENABLE, BACKUP_DISABLE, BACKUP_RETRY, CLOCK_SAVE } job_kind_t;
typedef struct {
    char ssid[LW_WIFI_SSID_MAX];
    char password[LW_WIFI_PASS_MAX];
} credentials_t;
typedef struct {
    job_kind_t kind;
    union {
        credentials_t wifi;
        uint8_t clock[LW_PERSIST_CLOCK_BYTES];
    } data;
} job_t;

enum { JOB_LIMIT = 6 };
static job_t s_jobs[JOB_LIMIT];
static unsigned s_tail, s_count;
static unsigned s_wifi_pending, s_nvs_pending, s_policy_pending, s_forget_pending, s_clock_pending;
static bool s_wifi_rejected, s_clock_rejected;
static bool s_started, s_restore_pending, s_restore_ready, s_restore_found;
static credentials_t s_restore;
static lw_persist_status_t s_status;

static void wipe(void *mem, size_t size)
{
    volatile uint8_t *p = mem;
    while (size--) *p++ = 0;
}

static bool is_policy(job_kind_t kind)
{
    return kind == BACKUP_ENABLE || kind == BACKUP_DISABLE || kind == BACKUP_RETRY;
}

static bool card_mounted(void)
{
#if defined(ESP_PLATFORM)
    return lw_device_tf_mounted();
#else
    return false;
#endif
}

static bool save_clock(const uint8_t bytes[LW_PERSIST_CLOCK_BYTES])
{
#if defined(ESP_PLATFORM)
    return lw_device_tf_save(LW_PERSIST_CLOCK_STEM, bytes, LW_PERSIST_CLOCK_BYTES);
#else
    (void)bytes;
    return false;
#endif
}

static bool run_one(void)
{
    job_t job;
    LOCK();
    if (s_count == 0) {
        UNLOCK();
        return false;
    }
    job = s_jobs[s_tail];
    wipe(&s_jobs[s_tail], sizeof(job));
    s_tail = (s_tail + 1) % JOB_LIMIT;
    --s_count;
    UNLOCK();

    bool ok;
    credentials_t restore = {0};
    /* No storage or logging calls while holding the cross-core spinlock. */
    switch (job.kind) {
    case JOIN_SAVE:   ok = lw_wifi_store_save(job.data.wifi.ssid, job.data.wifi.password); break;
    case JOIN_LOAD:   ok = lw_wifi_store_load(restore.ssid, sizeof(restore.ssid),
                                             restore.password, sizeof(restore.password)); break;
    case FORGET:      ok = lw_wifi_store_erase(); break;
    case BACKUP_ENABLE: case BACKUP_DISABLE:
        ok = lw_wifi_store_tf_set_enabled(job.kind == BACKUP_ENABLE); break;
    case BACKUP_RETRY: ok = lw_wifi_store_tf_retry(); break;
    case CLOCK_SAVE:
        ok = save_clock(job.data.clock); break;
    default: ok = false; break;
    }
    wipe(&job.data, sizeof(job.data));
    const lw_wifi_store_status_t wifi = lw_wifi_store_status();
    const bool mounted = card_mounted();

    LOCK();
    if (job.kind == CLOCK_SAVE) {
        --s_clock_pending;
        s_status.clock_tf = ok ? LW_PERSIST_OK : mounted ? LW_PERSIST_FAILED : LW_PERSIST_NO_CARD;
    } else {
        --s_wifi_pending;
        s_status.wifi_nvs = wifi.nvs;
        s_status.wifi_tf = wifi.tf;
        s_status.wifi_backup_enabled = wifi.bound;
        if (!is_policy(job.kind)) --s_nvs_pending;
        if (is_policy(job.kind)) {
            --s_policy_pending;
            s_status.wifi_policy = ok ? LW_PERSIST_OK : LW_PERSIST_FAILED;
        }
        if (job.kind == FORGET) {
            --s_forget_pending;
            s_status.wifi_forget = ok ? LW_PERSIST_OK : LW_PERSIST_FAILED;
        }
        if (job.kind == JOIN_SAVE) s_status.wifi_forget = LW_PERSIST_EMPTY;
        if (job.kind == JOIN_LOAD) {
            s_restore_found = ok;
            if (ok) s_restore = restore;
            s_restore_ready = true;
        }
    }
    UNLOCK();
    wipe(&restore, sizeof(restore));
    return true;
}

#if defined(ESP_PLATFORM) && !defined(LW_PERSIST_TEST)
static void persist_worker(void *unused)
{
    (void)unused;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        while (run_one()) {}
    }
}
#endif

bool lw_device_persist_start(void)
{
    if (s_started) return true;
    const lw_wifi_store_status_t wifi = lw_wifi_store_status();
    s_status.wifi_nvs = wifi.nvs;
    s_status.wifi_tf = wifi.tf;
    s_status.wifi_backup_enabled = wifi.bound;
    s_status.clock_tf = card_mounted() ? LW_PERSIST_EMPTY : LW_PERSIST_NO_CARD;
#if defined(ESP_PLATFORM) && !defined(LW_PERSIST_TEST)
    /* Flash NVS may write while external cache is off. Keep this stack in
     * internal memory rather than a PSRAM stack, even when TF is the target. */
    s_started = xTaskCreate(persist_worker, "lw_persist", 4096, NULL, 3, &s_task) == pdPASS;
#else
    s_started = true;
#endif
    return s_started;
}

static bool enqueue(const job_t *job)
{
    if (!s_started) return false;
    LOCK();
    /* Clock edits are last-wins only within a consecutive run of clock
     * snapshots; they never jump over an ordered Wi-Fi command. */
    if (job->kind == CLOCK_SAVE && s_count) {
        const unsigned last = (s_tail + s_count - 1) % JOB_LIMIT;
        if (s_jobs[last].kind == CLOCK_SAVE) {
            s_jobs[last] = *job;
            s_clock_rejected = false;
            UNLOCK();
            return true;
        }
    }
    const unsigned limit = job->kind == FORGET ? JOB_LIMIT : JOB_LIMIT - 1;
    if (s_count >= limit || (job->kind == JOIN_LOAD && s_restore_pending)) {
        UNLOCK();
        return false;
    }
    s_jobs[(s_tail + s_count++) % JOB_LIMIT] = *job;
    if (job->kind == CLOCK_SAVE) {
        ++s_clock_pending;
        s_clock_rejected = false;
    } else {
        ++s_wifi_pending;
        if (job->kind == JOIN_LOAD) s_restore_pending = true;
        if (job->kind == FORGET) ++s_forget_pending;
        if (job->kind == JOIN_SAVE || job->kind == FORGET) s_wifi_rejected = false;
        if (is_policy(job->kind)) ++s_policy_pending;
        else ++s_nvs_pending;
    }
    UNLOCK();
#if defined(ESP_PLATFORM) && !defined(LW_PERSIST_TEST)
    xTaskNotifyGive(s_task);
#elif !defined(LW_PERSIST_TEST)
    /* Simulators have only an in-memory Wi-Fi store. */
    (void)run_one();
#endif
    return true;
}

lw_persist_status_t lw_device_persist_status(void)
{
    LOCK();
    lw_persist_status_t result = s_status;
    if (s_nvs_pending) result.wifi_nvs = LW_PERSIST_PENDING;
    if (s_policy_pending || (s_wifi_pending && result.wifi_backup_enabled))
        result.wifi_tf = LW_PERSIST_PENDING;
    if (s_wifi_rejected) {
        result.wifi_nvs = LW_PERSIST_FAILED;
        result.wifi_tf = result.wifi_backup_enabled ? LW_PERSIST_FAILED : LW_PERSIST_OFF;
    }
    if (s_policy_pending) result.wifi_policy = LW_PERSIST_PENDING;
    if (s_forget_pending) result.wifi_forget = LW_PERSIST_PENDING;
    if (s_clock_pending) result.clock_tf = LW_PERSIST_PENDING;
    if (s_clock_rejected) result.clock_tf = LW_PERSIST_FAILED;
    UNLOCK();
    return result;
}

bool lw_device_persist_save_wifi(const char *ssid, const char *password)
{
    job_t job = {.kind = JOIN_SAVE};
    if (!ssid || !*ssid || strlen(ssid) >= sizeof(job.data.wifi.ssid) ||
        (password && strlen(password) >= sizeof(job.data.wifi.password))) return false;
    strcpy(job.data.wifi.ssid, ssid);
    if (password) strcpy(job.data.wifi.password, password);
    const bool queued = enqueue(&job);
    wipe(&job.data, sizeof(job.data));
    if (!queued) {
        LOCK();
        s_wifi_rejected = true;
        UNLOCK();
    }
    return queued;
}

bool lw_device_persist_forget_wifi(void) { return enqueue(&(job_t){.kind = FORGET}); }
bool lw_device_persist_set_wifi_backup(bool enabled)
{
    return enqueue(&(job_t){.kind = enabled ? BACKUP_ENABLE : BACKUP_DISABLE});
}
bool lw_device_persist_retry_wifi_backup(void) { return enqueue(&(job_t){.kind = BACKUP_RETRY}); }
bool lw_device_persist_load_wifi(void) { return enqueue(&(job_t){.kind = JOIN_LOAD}); }

bool lw_device_persist_save_clock(const uint8_t bytes[LW_PERSIST_CLOCK_BYTES])
{
    job_t job = {.kind = CLOCK_SAVE};
    if (!bytes) return false;
    memcpy(job.data.clock, bytes, sizeof(job.data.clock));
    if (enqueue(&job)) return true;
    LOCK();
    s_clock_rejected = true;
    UNLOCK();
    return false;
}

bool lw_device_persist_take_wifi(char ssid[LW_WIFI_SSID_MAX],
                                 char password[LW_WIFI_PASS_MAX], bool *found)
{
    if (!ssid || !password || !found) return false;
    LOCK();
    if (!s_restore_ready) {
        UNLOCK();
        return false;
    }
    *found = s_restore_found;
    if (*found) {
        memcpy(ssid, s_restore.ssid, sizeof(s_restore.ssid));
        memcpy(password, s_restore.password, sizeof(s_restore.password));
    }
    wipe(&s_restore, sizeof(s_restore));
    s_restore_pending = s_restore_ready = s_restore_found = false;
    UNLOCK();
    return true;
}

#ifdef LW_PERSIST_TEST
bool lw_device_persist_test_step(void) { return run_one(); }
#endif
