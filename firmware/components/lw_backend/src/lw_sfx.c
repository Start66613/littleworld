/* One-shot and ambient sound effects read from the card. SPDX-License-Identifier: MIT */
#include "lw_sfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_codec_dev.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "bsp/esp-bsp.h"
#endif

#define SFX_NAME 24
#define SFX_QUEUE 4
#define SFX_CHUNK 1024u
#define SFX_ROOT 192

static char s_root[SFX_ROOT];
static char s_queue[SFX_QUEUE][SFX_NAME];
static volatile unsigned s_queued, s_taken;
static char s_loop[SFX_NAME];
static volatile bool s_available;

#ifdef ESP_PLATFORM
static const char *TAG = "lw_sfx";
static SemaphoreHandle_t s_wake;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t s_task;
static esp_codec_dev_handle_t s_dev;
static unsigned s_rate;

static bool parse_wav(const uint8_t *data, unsigned len, const uint8_t **pcm,
                      unsigned *bytes, unsigned *rate, unsigned *channels)
{
    if (len < 44u || memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0) {
        return false;
    }
    unsigned pos = 12u;
    unsigned ch = 1u, bits = 16u, sample_rate = 22050u, found = 0u;
    while (pos + 8u <= len) {
        const uint8_t *id = data + pos;
        unsigned size = (unsigned)data[pos + 4] | ((unsigned)data[pos + 5] << 8) |
                        ((unsigned)data[pos + 6] << 16) | ((unsigned)data[pos + 7] << 24);
        const unsigned body = pos + 8u;
        if (body + size > len) {
            size = len - body;
        }
        if (memcmp(id, "fmt ", 4) == 0 && size >= 16u) {
            ch = (unsigned)data[body + 2] | ((unsigned)data[body + 3] << 8);
            sample_rate = (unsigned)data[body + 4] | ((unsigned)data[body + 5] << 8) |
                          ((unsigned)data[body + 6] << 16) | ((unsigned)data[body + 7] << 24);
            bits = (unsigned)data[body + 14] | ((unsigned)data[body + 15] << 8);
        } else if (memcmp(id, "data", 4) == 0) {
            *pcm = data + body;
            *bytes = size;
            found = 1u;
            break;
        }
        pos = body + size + (size & 1u);
    }
    if (!found || bits != 16u) {
        return false;
    }
    *rate = sample_rate;
    *channels = ch;
    return true;
}

/* Files are at most a couple of hundred kilobytes, so the whole clip is read
 * once into PSRAM: the card is the slowest thing on the board and the audio
 * task should never wait on it in the middle of a word. */
static uint8_t *read_clip(const char *name, unsigned *len)
{
    char path[SFX_ROOT + SFX_NAME + 8];
    if (s_root[0] == '\0' || name == NULL || name[0] == '\0') {
        return NULL;
    }
    if (snprintf(path, sizeof(path), "%s/sfx/%s.wav", s_root, name) >= (int)sizeof(path)) {
        return NULL;
    }
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    long size = ftell(file);
    if (size <= 0 || size > 4 * 1024 * 1024) {
        fclose(file);
        return NULL;
    }
    rewind(file);
    uint8_t *data = heap_caps_malloc((size_t)size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (data == NULL) {
        data = malloc((size_t)size);
    }
    if (data == NULL) {
        fclose(file);
        return NULL;
    }
    const size_t got = fread(data, 1, (size_t)size, file);
    fclose(file);
    if (got != (size_t)size) {
        free(data);
        return NULL;
    }
    *len = (unsigned)size;
    return data;
}

static bool ensure_codec(unsigned rate)
{
    if (s_dev != NULL && s_rate == rate) {
        return true;
    }
    if (s_dev != NULL) {
        esp_codec_dev_close(s_dev);
        s_dev = NULL;
    }
    if (s_dev == NULL) {
        /* The codec needs internal RAM for its I2S DMA and the board is tight
         * after the UI is built; failing here is quiet, not fatal. */
        s_dev = bsp_audio_codec_speaker_init();
        if (s_dev == NULL) {
            return false;
        }
    }
    esp_codec_dev_sample_info_t info = {
        .sample_rate = rate,
        .channel = 1,
        .bits_per_sample = 16,
    };
    if (esp_codec_dev_open(s_dev, &info) != ESP_OK) {
        s_dev = NULL;
        return false;
    }
    s_rate = rate;
    s_available = true;
    return true;
}

static bool stream(const uint8_t *pcm, unsigned bytes, unsigned rate, bool looping)
{
    if (!ensure_codec(rate)) {
        return false;
    }
    do {
        unsigned sent = 0;
        while (sent < bytes) {
            unsigned n = bytes - sent;
            if (n > SFX_CHUNK) {
                n = SFX_CHUNK;
            }
            if (esp_codec_dev_write(s_dev, (void *)(pcm + sent), (int)n) != ESP_OK) {
                return false;
            }
            sent += n;
            /* A queued one-shot wins over the rest of a loop. */
            if (looping && s_queued != s_taken) {
                return true;
            }
        }
    } while (looping && s_loop[0] != '\0');
    return true;
}

static void sfx_task(void *arg)
{
    (void)arg;
    for (;;) {
        if (xSemaphoreTake(s_wake, pdMS_TO_TICKS(250)) != pdPASS) {
            continue;
        }
        for (;;) {
            char name[SFX_NAME];
            bool have = false;
            portENTER_CRITICAL(&s_mux);
            if (s_taken != s_queued) {
                strncpy(name, s_queue[s_taken % SFX_QUEUE], SFX_NAME - 1);
                name[SFX_NAME - 1] = '\0';
                ++s_taken;
                have = true;
            }
            portEXIT_CRITICAL(&s_mux);
            if (!have) {
                break;
            }
            unsigned len = 0;
            uint8_t *data = read_clip(name, &len);
            if (data == NULL) {
                continue;
            }
            const uint8_t *pcm = NULL;
            unsigned bytes = 0, rate = 22050u, channels = 1u;
            if (parse_wav(data, len, &pcm, &bytes, &rate, &channels) && channels == 1u) {
                (void)stream(pcm, bytes, rate, false);
            }
            free(data);
        }
        /* The ambience runs last so a click is never queued behind a loop. */
        if (s_loop[0] != '\0') {
            char name[SFX_NAME];
            strncpy(name, s_loop, SFX_NAME - 1);
            name[SFX_NAME - 1] = '\0';
            unsigned len = 0;
            uint8_t *data = read_clip(name, &len);
            if (data != NULL) {
                const uint8_t *pcm = NULL;
                unsigned bytes = 0, rate = 22050u, channels = 1u;
                if (parse_wav(data, len, &pcm, &bytes, &rate, &channels) && channels == 1u) {
                    (void)stream(pcm, bytes, rate, true);
                }
                free(data);
            }
        }
    }
}
#endif /* ESP_PLATFORM */

void lw_sfx_init(const char *root)
{
    if (root == NULL) {
        s_root[0] = '\0';
        return;
    }
    strncpy(s_root, root, sizeof(s_root) - 1);
    s_root[sizeof(s_root) - 1] = '\0';
#ifdef ESP_PLATFORM
    if (s_task != NULL) {
        return;
    }
    s_wake = xSemaphoreCreateBinary();
    if (s_wake == NULL) {
        return;
    }
    /* PSRAM stack: the audio path must not take the few kilobytes of internal
     * RAM the display and the wireless stack are still fighting over. */
    if (xTaskCreateWithCaps(sfx_task, "lw_sfx", 4096, NULL, 3, &s_task,
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        s_task = NULL;
    }
#endif
}

bool lw_sfx_play(const char *name)
{
    if (name == NULL || name[0] == '\0' || s_queued - s_taken >= SFX_QUEUE) {
        return false;
    }
#ifdef ESP_PLATFORM
    if (s_task == NULL) {
        return false;
    }
#endif
    strncpy(s_queue[s_queued % SFX_QUEUE], name, SFX_NAME - 1);
    s_queue[s_queued % SFX_QUEUE][SFX_NAME - 1] = '\0';
    ++s_queued;
#ifdef ESP_PLATFORM
    if (s_wake != NULL) {
        xSemaphoreGive(s_wake);
    }
#endif
    return true;
}

bool lw_sfx_loop(const char *name)
{
    if (name == NULL || name[0] == '\0') {
        lw_sfx_stop_loop();
        return true;
    }
    if (strncmp(s_loop, name, SFX_NAME) == 0) {
        return true;
    }
    strncpy(s_loop, name, SFX_NAME - 1);
    s_loop[SFX_NAME - 1] = '\0';
#ifdef ESP_PLATFORM
    if (s_wake != NULL) {
        xSemaphoreGive(s_wake);
    }
#endif
    return true;
}

void lw_sfx_stop_loop(void)
{
    s_loop[0] = '\0';
}

bool lw_sfx_available(void)
{
    return s_available;
}
