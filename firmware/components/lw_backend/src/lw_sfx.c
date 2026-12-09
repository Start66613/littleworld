/* One-shot and ambient sound effects read from the card. SPDX-License-Identifier: MIT */
#include "lw_sfx.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"
#if CONFIG_LW_BOOT_MODE_V5
#include "lw_hw.h"
#else
#include "esp_codec_dev.h"
#include "bsp/esp-bsp.h"
#endif
#endif

enum { NAME_BYTES = 24, QUEUE_SIZE = 4, CHUNK_BYTES = 512, ROOT_BYTES = 192 };
static bool s_enabled = true;

static bool valid_name(const char *name)
{
    if (!name) return false;
    for (unsigned i = 0; i < NAME_BYTES; ++i) {
        char ch = name[i];
        if (!ch) return i > 0;
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-')) return false;
    }
    return false;
}

#ifdef ESP_PLATFORM
typedef enum { ACTION, DETAIL, LOOP } sound_kind_t;
typedef struct {
    char name[NAME_BYTES], root[ROOT_BYTES];
    unsigned generation, ambient_revision;
    sound_kind_t kind;
} sound_request_t;

static struct {
    char root[ROOT_BYTES], queue[QUEUE_SIZE][NAME_BYTES], loop[NAME_BYTES], detail[NAME_BYTES];
    unsigned taken, queued, generation, ambient_revision;
    bool available;
} s;
static SemaphoreHandle_t s_wake;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t s_task;
#if !CONFIG_LW_BOOT_MODE_V5
static esp_codec_dev_handle_t s_dev;
static unsigned s_rate;
#endif

static bool parse_wav(const uint8_t *data, unsigned len, const uint8_t **pcm,
                      unsigned *bytes, unsigned *rate)
{
    if (len < 44u || memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0) return false;
    bool format = false;
    for (unsigned pos = 12u; pos + 8u <= len;) {
        const uint8_t *id = data + pos;
        const unsigned size = (unsigned)data[pos + 4] | ((unsigned)data[pos + 5] << 8) |
                              ((unsigned)data[pos + 6] << 16) | ((unsigned)data[pos + 7] << 24);
        const unsigned body = pos + 8u;
        if (size > len - body) return false;
        if (memcmp(id, "fmt ", 4) == 0 && size >= 16u) {
            const unsigned sample_rate = (unsigned)data[body + 4] | ((unsigned)data[body + 5] << 8) |
                                         ((unsigned)data[body + 6] << 16) | ((unsigned)data[body + 7] << 24);
            format = data[body] == 1 && data[body + 1] == 0 &&
                     data[body + 2] == 1 && data[body + 3] == 0 &&
                     data[body + 14] == 16u && data[body + 15] == 0 &&
                     sample_rate >= 8000u && sample_rate <= 48000u;
            *rate = sample_rate;
        } else if (memcmp(id, "data", 4) == 0 && format && size > 0 && (size & 1u) == 0) {
            *pcm = data + body;
            *bytes = size;
            return true;
        }
        pos = body + size + (size & 1u);
    }
    return false;
}

static FILE *open_clip(const sound_request_t *request, const char *folder)
{
    char path[ROOT_BYTES + NAME_BYTES + 16];
    const size_t length = strlen(request->root);
    const char *separator = length && request->root[length - 1] == '/' ? "" : "/";
    const int written = snprintf(path, sizeof(path), "%s%s%s/%s.wav", request->root,
                                 separator, folder, request->name);
    if (written < 0 || written >= (int)sizeof(path))
        return NULL;
    return fopen(path, "rb");
}

/* Only the audio worker opens the card. Ambient clips are packaged in weather/
 * and old cards may still carry them in sfx/. Interactive clips are sfx only. */
static uint8_t *read_clip(const sound_request_t *request, unsigned *len)
{
    const char *name = request->name;
    const bool weather = strcmp(name, "birds") == 0 || strcmp(name, "wind") == 0 ||
                         strcmp(name, "rain") == 0 || strcmp(name, "thunder") == 0;
    FILE *file = weather ? open_clip(request, "weather") : NULL;
    if (file == NULL) file = open_clip(request, "sfx");
    if (file == NULL) return NULL;
    const long size = fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    uint8_t *data = NULL;
    if (size > 0 && size <= 4 * 1024 * 1024 && fseek(file, 0, SEEK_SET) == 0) {
        data = heap_caps_malloc((size_t)size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (data == NULL) data = malloc((size_t)size);
    }
    const size_t got = data != NULL ? fread(data, 1, (size_t)size, file) : 0;
    fclose(file);
    if (data == NULL || got != (size_t)size) {
        free(data);
        return NULL;
    }
    *len = (unsigned)size;
    return data;
}

#if !CONFIG_LW_BOOT_MODE_V5
static bool ensure_codec(unsigned rate)
{
    if (s_dev != NULL && s_rate == rate) return true;
    if (s_dev != NULL) {
        esp_codec_dev_close(s_dev);
        s_dev = NULL;
    }
    s_dev = bsp_audio_codec_speaker_init();
    if (s_dev == NULL) return false;
    esp_codec_dev_sample_info_t info = {.sample_rate = rate, .channel = 1, .bits_per_sample = 16};
    if (esp_codec_dev_open(s_dev, &info) != ESP_OK) {
        s_dev = NULL;
        return false;
    }
    s_rate = rate;
    portENTER_CRITICAL(&s_mux);
    s.available = true;
    portEXIT_CRITICAL(&s_mux);
    return true;
}
#endif

static bool current(const void *context)
{
    const sound_request_t *request = context;
    portENTER_CRITICAL(&s_mux);
    const bool ok = s_enabled && request->generation == s.generation &&
        (request->kind == ACTION || (request->ambient_revision == s.ambient_revision &&
         s.queued == s.taken && (request->kind != LOOP || s.detail[0] == '\0')));
    portEXIT_CRITICAL(&s_mux);
    return ok;
}

/* A loop or an optional detail yields between small PCM chunks when a user
 * cue arrives; switching weather or returning home also invalidates it. */
static bool stream(const sound_request_t *request, const uint8_t *pcm, unsigned bytes, unsigned rate)
{
    if (!current(request)) return true;
#if CONFIG_LW_BOOT_MODE_V5
    /* Use the device's one low-DMA, mono PCM16 speaker worker. Only this
     * file-reader task waits for the mailbox, not LVGL or user code. */
    if (rate != 22050u) return false;
#else
    if (!ensure_codec(rate)) return false;
#endif
    do {
        for (unsigned sent = 0; sent < bytes;) {
            if (!current(request)) return true;
            unsigned n = bytes - sent;
            if (n > CHUNK_BYTES) n = CHUNK_BYTES;
#if CONFIG_LW_BOOT_MODE_V5
            if (!lw_hw_room_effect_write(pcm + sent, n, current, request)) return false;
            portENTER_CRITICAL(&s_mux);
            s.available = true;
            portEXIT_CRITICAL(&s_mux);
#else
            if (esp_codec_dev_write(s_dev, (void *)(pcm + sent), (int)n) != ESP_OK) return false;
#endif
            sent += n;
        }
    } while (request->kind == LOOP);
    return true;
}

static bool next_request(sound_request_t *request)
{
    portENTER_CRITICAL(&s_mux);
    const char *name = NULL;
    if (s_enabled && s.root[0]) {
        if (s.queued != s.taken) {
            name = s.queue[s.taken++ % QUEUE_SIZE];
            request->kind = ACTION;
        } else if (s.detail[0]) {
            memcpy(request->name, s.detail, sizeof(request->name));
            s.detail[0] = '\0';
            name = request->name;
            request->kind = DETAIL;
        } else if (s.loop[0]) {
            name = s.loop;
            request->kind = LOOP;
        }
    }
    if (name) {
        if (name != request->name) memcpy(request->name, name, sizeof(request->name));
        memcpy(request->root, s.root, sizeof(request->root));
        request->generation = s.generation;
        request->ambient_revision = s.ambient_revision;
    }
    portEXIT_CRITICAL(&s_mux);
    return name != NULL;
}

static void sfx_task(void *arg)
{
    (void)arg;
    for (;;) {
        xSemaphoreTake(s_wake, portMAX_DELAY);
        sound_request_t request;
        while (next_request(&request)) {
            unsigned len = 0, bytes = 0, rate = 0;
            const uint8_t *pcm = NULL;
            uint8_t *data = read_clip(&request, &len);
            const bool ok = data && parse_wav(data, len, &pcm, &bytes, &rate) &&
                            stream(&request, pcm, bytes, rate);
            free(data);
            /* Bad or absent ambient: stay quiet until the next actual request,
             * rather than looping card reads. One-shots can still proceed. */
            if (!ok && request.kind == LOOP) break;
        }
    }
}

static void wake_worker(void)
{
    if (s_wake) xSemaphoreGive(s_wake);
}
#endif /* ESP_PLATFORM */

void lw_sfx_init(const char *root)
{
#ifdef ESP_PLATFORM
    if (!root || strlen(root) >= ROOT_BYTES) root = "";
    portENTER_CRITICAL(&s_mux);
    const bool changed = strcmp(root, s.root) != 0;
    if (changed) {
        strcpy(s.root, root);
        s.taken = s.queued;
        s.detail[0] = s.loop[0] = '\0';
        ++s.generation;
    }
    portEXIT_CRITICAL(&s_mux);
    if (!*root) return;
    if (!s_wake) s_wake = xSemaphoreCreateBinary();
    /* Do not consume internal display/Wi-Fi RAM for the worker's stack. */
    if (s_wake && !s_task &&
        xTaskCreateWithCaps(sfx_task, "lw_sfx", 4096, NULL, 3, &s_task,
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) s_task = NULL;
    if (changed) wake_worker();
#else
    (void)root;
#endif
}

bool lw_sfx_play(const char *name)
{
    if (!valid_name(name)) return false;
#ifdef ESP_PLATFORM
    portENTER_CRITICAL(&s_mux);
    const bool accept = s_enabled && s_task && s.root[0] && s.queued - s.taken < QUEUE_SIZE;
    if (accept) strcpy(s.queue[s.queued++ % QUEUE_SIZE], name);
    portEXIT_CRITICAL(&s_mux);
    if (accept) wake_worker();
    return accept;
#else
    return s_enabled;
#endif
}

bool lw_sfx_play_detail(const char *name)
{
    if (!valid_name(name)) return false;
#ifdef ESP_PLATFORM
    portENTER_CRITICAL(&s_mux);
    const bool accept = s_enabled && s_task && s.root[0] && s.queued == s.taken && !s.detail[0];
    if (accept) strcpy(s.detail, name);
    portEXIT_CRITICAL(&s_mux);
    if (accept) wake_worker();
    return accept;
#else
    return s_enabled;
#endif
}

bool lw_sfx_loop(const char *name)
{
    if (!name || !*name) {
        lw_sfx_stop_loop();
        return true;
    }
    if (!valid_name(name)) return false;
#ifdef ESP_PLATFORM
    portENTER_CRITICAL(&s_mux);
    const bool changed = strcmp(name, s.loop) != 0;
    if (changed) {
        strcpy(s.loop, name);
        s.detail[0] = '\0';
        ++s.ambient_revision;
    }
    portEXIT_CRITICAL(&s_mux);
    if (changed) wake_worker();
#endif
    return true;
}

void lw_sfx_stop_loop(void)
{
#ifdef ESP_PLATFORM
    portENTER_CRITICAL(&s_mux);
    const bool changed = s.loop[0] || s.detail[0];
    s.loop[0] = s.detail[0] = '\0';
    ++s.ambient_revision;
    portEXIT_CRITICAL(&s_mux);
    if (changed) wake_worker();
#endif
}

void lw_sfx_set_enabled(bool enabled)
{
#ifdef ESP_PLATFORM
    portENTER_CRITICAL(&s_mux);
    const bool changed = s_enabled != enabled;
    s_enabled = enabled;
    if (changed) {
        s.taken = s.queued;
        s.detail[0] = '\0';
        ++s.generation;
    }
    portEXIT_CRITICAL(&s_mux);
    if (changed) wake_worker();
#else
    s_enabled = enabled;
#endif
}

bool lw_sfx_available(void)
{
#ifdef ESP_PLATFORM
    portENTER_CRITICAL(&s_mux);
    const bool available = s.available;
    portEXIT_CRITICAL(&s_mux);
    return available;
#else
    return false;
#endif
}
