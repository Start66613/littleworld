/* BSP-backed hardware adapters. ESP-IDF only. SPDX-License-Identifier: MIT */
#include "lw_hw.h"

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#include "bsp/esp-bsp.h"
#include "driver/i2s_std.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "es8311_codec.h"
#include "esp_log.h"
#include "esp_heap_caps.h"

#if CONFIG_LW_BOOT_MODE_V5
#include <math.h>
#include <stdatomic.h>
#include <string.h>
#include "lw_bgm.h"
#include "lw_audio_delivery.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#endif

static const char *TAG = "lw_hw";

static bool s_brightness;
static bool s_audio;
static unsigned s_brightness_last = 72;
static esp_codec_dev_handle_t s_speaker;

/* ---------------------------------------------------- backlight variants --
 *
 * The panel flicker report has to be narrowed down on the board, and the only
 * honest way is to compare builds that differ in exactly one mechanism. These
 * macros are driven by tools/build_v3_2_matrix.ps1 (sdkconfig.extra.diag-*):
 *
 *   CONFIG_LW_BACKLIGHT_FIXED   (diag-b) the duty cycle is written once at boot and
 *                        never again; the brightness slider becomes a stored
 *                        preference that cannot reach the LEDC channel. If the
 *                        flicker disappears, the runtime duty writes are the
 *                        cause, not the panel or the DSI stream.
 *   CONFIG_LW_BACKLIGHT_MINIMAL (diag-c) additionally pins the level low, so the
 *                        LCD's own boost/charge-pump load is at its smallest.
 *
 * Both variants still report the brightness capability as unavailable: the UI
 * must not offer a slider that the firmware will ignore.
 */
#if CONFIG_LW_BACKLIGHT_FIXED || CONFIG_LW_BACKLIGHT_MINIMAL
#define LW_BACKLIGHT_RUNTIME 0
#else
#define LW_BACKLIGHT_RUNTIME 1
#endif

#if CONFIG_LW_BACKLIGHT_MINIMAL
#define LW_BACKLIGHT_BOOT_LEVEL 30
#else
#define LW_BACKLIGHT_BOOT_LEVEL 100
#endif

/* Largest internal DMA block the BSP path may start on. bsp_audio_init() builds
 * a duplex channel with six descriptors of 256 frames each, about 6 KB, and
 * wraps every failure in ESP_ERROR_CHECK - below this the board reboots instead
 * of just muting. lw_speaker_small() needs a fraction of that, so it runs first
 * and this floor only decides whether the BSP fallback is worth trying. */
#define LW_AUDIO_MIN_DMA_BLOCK (8u * 1024u)

/* V5 shares the speaker with TF reads and the LVGL compositor. Four 192-frame
 * stereo buffers provide about 35 ms of buffering for 3072 B of DMA payload.
 * Leave the older pre-V5 mono output profile unchanged. */
#if CONFIG_LW_BOOT_MODE_V5
#define LW_AUDIO_DESC 4
#define LW_AUDIO_FRAMES 192
#define LW_AUDIO_SLOT_MODE I2S_SLOT_MODE_STEREO
#else
#define LW_AUDIO_DESC 3
#define LW_AUDIO_FRAMES 96
#define LW_AUDIO_SLOT_MODE I2S_SLOT_MODE_MONO
#endif

/* Speaker, transmit only.
 *
 * The same codec and the same pins as bsp_audio_codec_speaker_init(), minus the
 * microphone half of the duplex channel. The board only ever plays, and the
 * captured mic channel was costing an I2S channel's worth of internal DMA
 * memory that the ESP32-C6 link now wants: with hosted running, the duplex
 * allocation failed and bsp_audio_init()'s ESP_ERROR_CHECK turned "no speaker"
 * into a boot loop. Shrinking the depth and dropping the unused direction puts
 * the speaker back inside what is left. */
static esp_codec_dev_handle_t lw_speaker_small(void)
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(CONFIG_BSP_I2S_NUM, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;
    chan_cfg.dma_desc_num = LW_AUDIO_DESC;
    chan_cfg.dma_frame_num = LW_AUDIO_FRAMES;

    i2s_chan_handle_t tx = NULL;
    esp_err_t err = i2s_new_channel(&chan_cfg, &tx, NULL);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "speaker small: i2s_new_channel failed (%s)", esp_err_to_name(err));
        return NULL;
    }

    const i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(22050),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, LW_AUDIO_SLOT_MODE),
        .gpio_cfg = {
            .mclk = BSP_I2S_MCLK,
            .bclk = BSP_I2S_SCLK,
            .ws = BSP_I2S_LCLK,
            .dout = BSP_I2S_DOUT,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = { .mclk_inv = false, .bclk_inv = false, .ws_inv = false },
        },
    };
    err = i2s_channel_init_std_mode(tx, &std_cfg);
    if (err == ESP_OK) {
        err = i2s_channel_enable(tx);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "speaker small: channel setup failed (%s)", esp_err_to_name(err));
        i2s_del_channel(tx);
        return NULL;
    }

    audio_codec_i2s_cfg_t i2s_cfg = {
        .port = CONFIG_BSP_I2S_NUM,
        .rx_handle = NULL,
        .tx_handle = tx,
    };
    const audio_codec_data_if_t *data_if = audio_codec_new_i2s_data(&i2s_cfg);
    if (data_if == NULL) {
        i2s_del_channel(tx);
        return NULL;
    }

    if (bsp_i2c_init() != ESP_OK) {
        return NULL;
    }
    audio_codec_i2c_cfg_t i2c_cfg = {
        .port = BSP_I2C_NUM,
        .addr = ES8311_CODEC_DEFAULT_ADDR,
        .bus_handle = bsp_i2c_get_handle(),
    };
    const audio_codec_ctrl_if_t *ctrl_if = audio_codec_new_i2c_ctrl(&i2c_cfg);
    if (ctrl_if == NULL) {
        return NULL;
    }
    const audio_codec_gpio_if_t *gpio_if = audio_codec_new_gpio();
    if (gpio_if == NULL) {
        return NULL;
    }

    const esp_codec_dev_hw_gain_t gain = { .pa_voltage = 5.0, .codec_dac_voltage = 3.3 };
    const es8311_codec_cfg_t es8311_cfg = {
        .ctrl_if = ctrl_if,
        .gpio_if = gpio_if,
        .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
        .pa_pin = BSP_POWER_AMP_IO,
        .pa_reverted = false,
        .master_mode = false,
        .use_mclk = true,
        .digital_mic = false,
        .invert_mclk = false,
        .invert_sclk = false,
        .hw_gain = gain,
    };
    const audio_codec_if_t *dev = es8311_codec_new(&es8311_cfg);
    if (dev == NULL) {
        return NULL;
    }
    const esp_codec_dev_cfg_t dev_cfg = {
        .dev_type = ESP_CODEC_DEV_TYPE_OUT,
        .codec_if = dev,
        .data_if = data_if,
    };
    return esp_codec_dev_new(&dev_cfg);
}

lw_hw_caps_t lw_hw_begin(bool enable_audio)
{
    lw_hw_caps_t caps = {0};

    /* The BSP already owns the LEDC channel that drives the panel backlight and
     * bsp_display_backlight_on() left it at full scale. The level is not lowered
     * at boot: a user who never touches the slider keeps the brightest panel. A
     * failed write inside lw_hw_brightness_set() restores the last good level, so
     * a bad request can never leave the screen dark. */
#if LW_BACKLIGHT_RUNTIME
    s_brightness = true;
    s_brightness_last = 100;
    caps.brightness = true;
    ESP_LOGI(TAG, "brightness: %s", "PWM backlight control available");
#else
    if (bsp_display_brightness_set(LW_BACKLIGHT_BOOT_LEVEL) != ESP_OK) {
        ESP_LOGW(TAG, "brightness: boot-level write failed");
    }
    s_brightness = false;
    s_brightness_last = LW_BACKLIGHT_BOOT_LEVEL;
    caps.brightness = false;
    ESP_LOGI(TAG, "brightness: fixed at %d%% (diagnostic build, runtime writes disabled)",
             LW_BACKLIGHT_BOOT_LEVEL);
#endif

    if (enable_audio) {
        /* Small transmit-only channel first: it needs a few hundred bytes of
         * internal DMA memory instead of the BSP's ~6 KB duplex pair, so it
         * survives next to the ESP32-C6 link. Only if that fails and the pool
         * is roomy do we fall back to the BSP, which aborts the board rather
         * than returning NULL when memory runs out. */
        s_speaker = lw_speaker_small();
        if (s_speaker == NULL) {
            const size_t dma_block = heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
            if (dma_block >= LW_AUDIO_MIN_DMA_BLOCK) {
                s_speaker = bsp_audio_codec_speaker_init();
            } else {
                ESP_LOGW(TAG, "speaker skipped: largest internal DMA block is %u B (needs %u)",
                         (unsigned)dma_block, (unsigned)LW_AUDIO_MIN_DMA_BLOCK);
            }
        }
        if (s_speaker != NULL && esp_codec_dev_set_out_vol(s_speaker, 40) == ESP_OK) {
            s_audio = true;
            ESP_LOGI(TAG, "ES8311 speaker configured");
        } else {
            s_speaker = NULL;
            ESP_LOGW(TAG, "ES8311 speaker path unavailable; volume UI stays a preference only");
        }
    }
    caps.audio = s_audio;

    /* ESP32-P4 has no radio of its own: Wi-Fi arrives through the ESP32-C6 via
     * esp_hosted. The hosted stack is only compiled into the experimental
     * configuration, and even there it must be proven on the board, so the
     * backend never claims a radio: lw_boot.c takes the Wi-Fi and SNTP
     * capability from the connectivity service, which only reports READY after
     * esp_wifi_init() actually succeeded. */
    caps.wifi = false;
    caps.time_source = false;
    return caps;
}

bool lw_hw_brightness_set(unsigned percent)
{
    if (!s_brightness) {
        return false;
    }
    unsigned value = percent < 10 ? 10 : (percent > 100 ? 100 : percent);
    if (bsp_display_brightness_set((int)value) != ESP_OK) {
        /* Restore the last known good level so a failed write cannot leave the
         * panel dark. The service layer keeps its previous value as well. */
        (void)bsp_display_brightness_set((int)s_brightness_last);
        ESP_LOGW(TAG, "brightness write failed; restored %u%%", s_brightness_last);
        return false;
    }
    s_brightness_last = value;
    return true;
}

unsigned lw_hw_brightness_last(void)
{
    return s_brightness_last;
}

bool lw_hw_volume_set(unsigned percent, bool muted)
{
    if (s_speaker == NULL) {
        return false;
    }
    unsigned value = percent > 100 ? 100 : percent;
    return esp_codec_dev_set_out_vol(s_speaker, muted ? 0 : (int)value) == ESP_OK;
}

#if CONFIG_LW_BOOT_MODE_V5
enum { AUDIO_CHANGE = 1, AUDIO_TAP = 2, AUDIO_ALERT = 4, AUDIO_EFFECT = 8, AUDIO_RATE = 22050 };
static _Atomic(TaskHandle_t) s_room_audio;
static atomic_flag s_room_audio_starting = ATOMIC_FLAG_INIT;
static atomic_bool s_room_music;
static const uint8_t *s_music_pcm;
static unsigned s_music_bytes;
static portMUX_TYPE s_effect_mux = portMUX_INITIALIZER_UNLOCKED;
typedef struct {
    int16_t pcm[256];
    size_t bytes;
    bool (*current)(lw_hw_effect_ticket_t);
    lw_hw_effect_ticket_t ticket;
    uint64_t sequence;
} effect_chunk_t;
static effect_chunk_t s_effect;
static uint64_t s_effect_sequence;
static lw_audio_delivery_t s_effect_delivery;
static StaticSemaphore_t s_effect_ack_storage;
static SemaphoreHandle_t s_effect_ack;

static bool effect_waiting(void)
{
    portENTER_CRITICAL(&s_effect_mux);
    const bool waiting = lw_audio_pending(s_effect_delivery, s_effect.sequence);
    portEXIT_CRITICAL(&s_effect_mux);
    return waiting;
}

static bool take_effect(effect_chunk_t *out)
{
    portENTER_CRITICAL(&s_effect_mux);
    const bool waiting = lw_audio_pending(s_effect_delivery, s_effect.sequence);
    if (waiting) *out = s_effect;
    portEXIT_CRITICAL(&s_effect_mux);
    return waiting;
}

static bool effect_current(uint64_t sequence)
{
    portENTER_CRITICAL(&s_effect_mux);
    const bool current = lw_audio_pending(s_effect_delivery, sequence);
    portEXIT_CRITICAL(&s_effect_mux);
    return current;
}

static void finish_effect(uint64_t sequence, bool ok)
{
    portENTER_CRITICAL(&s_effect_mux);
    const bool waiting = lw_audio_acknowledge(&s_effect_delivery, sequence, ok);
    portEXIT_CRITICAL(&s_effect_mux);
    /* The semaphore is a wake hint only. A late signal cannot finish a
     * different chunk: the producer rechecks the sequence and done flag. */
    if (waiting) (void)xSemaphoreGive(s_effect_ack);
}

static void take_music(unsigned *offset, int16_t *pcm, unsigned bytes)
{
    while (bytes) {
        unsigned part = s_music_bytes - *offset;
        if (part > bytes) part = bytes;
        memcpy(pcm, s_music_pcm + *offset, part);
        pcm += part / sizeof(*pcm);
        bytes -= part;
        *offset += part;
        if (*offset == s_music_bytes) *offset = 0;
    }
}

/* All game sources stay mono. Always send complete Philips I2S frames with
 * the same sample in each slot, so the codec can read either slot without
 * relying on esp_codec_dev's implicit mono-to-slot negotiation. */
static bool room_speaker_write(const int16_t *mono, size_t samples)
{
    static int16_t stereo[2 * 256]; /* Owned only by the speaker worker. */
    if (samples == 0 || samples > sizeof(stereo) / (2 * sizeof(stereo[0]))) return false;
    for (size_t i = 0; i < samples; ++i) {
        const int16_t sample = (int16_t)((int32_t)mono[i] * 3 / 4);
        stereo[2 * i] = sample;
        stereo[2 * i + 1] = sample;
    }
    return esp_codec_dev_write(s_speaker, stereo,
                               (int)(samples * 2 * sizeof(stereo[0]))) == ESP_CODEC_DEV_OK;
}

static bool write_chime(bool reminder)
{
    enum { chunk = 126 };
    int16_t pcm[chunk];
    const unsigned samples = reminder ? 2205 : 1050;
    const float notes[] = {reminder ? 660.0f : 760.0f, 880.0f};
    const float level = reminder ? 2500.0f : 1300.0f;
    for (unsigned note = 0; note < (reminder ? 2u : 1u); ++note) {
        const float step = 6.2831853f * notes[note] / AUDIO_RATE;
        for (unsigned start = 0; start < samples; start += chunk) {
            const unsigned count = samples - start < chunk ? samples - start : chunk;
            for (unsigned i = 0; i < count; ++i) {
                unsigned t = start + i;
                float attack = t < 180 ? (float)t / 180.0f : 1.0f;
                float release = (float)(samples - t) / samples;
                pcm[i] = (int16_t)(level * attack * release * sinf(step * (float)t));
            }
            if (!room_speaker_write(pcm, count)) {
                return false;
            }
        }
    }
    return true;
}

/* Only this task opens, streams and closes the boot-probed codec. When
 * idle it gives I2S back and sleeps until an alert, tap or music request. */
static void room_audio_task(void *arg)
{
    (void)arg;
    esp_codec_dev_sample_info_t format = {
        .sample_rate = AUDIO_RATE, .channel = 2, .bits_per_sample = 16,
        .channel_mask = ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0) | ESP_CODEC_DEV_MAKE_CHANNEL_MASK(1),
    };
    int16_t pcm[256];
    bool opened = false;
    unsigned logged_sources = 0;
    unsigned offset = 0;
    TickType_t failure_at = 0;
    bool cooling_down = false;
    for (;;) {
        uint32_t commands = 0;
        /* Briefly wait for the next copied chunk after an effect. The reader
         * has lower priority, so closing immediately would reopen I2S on
         * every chunk when the music bed is off. */
        const TickType_t retry = pdMS_TO_TICKS(500) ? pdMS_TO_TICKS(500) : 1;
        const TickType_t elapsed = xTaskGetTickCount() - failure_at;
        if (cooling_down && elapsed >= retry) cooling_down = false;
        const bool wants_music = atomic_load(&s_room_music);
        const bool buffered = (wants_music && !cooling_down) || effect_waiting();
        const TickType_t wait = buffered ? 0 : opened ? pdMS_TO_TICKS(150) :
                                wants_music && cooling_down ? retry - elapsed : portMAX_DELAY;
        (void)xTaskNotifyWait(0, UINT32_MAX, &commands, wait);
        const bool playing = atomic_load(&s_room_music) && !cooling_down;
        const bool chime = (commands & (AUDIO_ALERT | AUDIO_TAP)) != 0;
        effect_chunk_t effect;
        const bool got_effect = take_effect(&effect);
        if (!playing && !chime && !got_effect) {
            if (opened) (void)esp_codec_dev_close(s_speaker);
            opened = false;
            offset = 0;
            continue;
        }
        if (!opened) {
            const int err = esp_codec_dev_open(s_speaker, &format);
            if (err != ESP_CODEC_DEV_OK) {
                /* esp_codec_dev_open sets its open flag before codec setup.
                 * Clear the partial state so the next retry actually opens. */
                (void)esp_codec_dev_close(s_speaker);
                if (got_effect) finish_effect(effect.sequence, false);
                if (!cooling_down) ESP_LOGW(TAG, "room speaker open failed (%d)", err);
                failure_at = xTaskGetTickCount();
                cooling_down = true;
                continue;
            }
            opened = true;
        }
        bool ok = true;
        bool wrote = false;
        if (chime) {
            wrote = true;
            ok = write_chime((commands & AUDIO_ALERT) != 0);
        } else if (got_effect) {
            if (effect_current(effect.sequence) && effect.current(effect.ticket)) {
                const unsigned bytes = (unsigned)effect.bytes;
                if (playing) {
                    take_music(&offset, pcm, bytes);
                    for (unsigned i = 0; i < bytes / sizeof(pcm[0]); ++i) {
                        /* Convex mix: simultaneous loud cues cannot clip. */
                        pcm[i] = (int16_t)(((int32_t)pcm[i] * 3 + (int32_t)effect.pcm[i] * 2) / 5);
                    }
                } else {
                    memcpy(pcm, effect.pcm, bytes);
                }
                wrote = true;
                ok = room_speaker_write(pcm, bytes / sizeof(pcm[0]));
            }
            finish_effect(effect.sequence, ok);
        } else if (playing) {
            unsigned count = s_music_bytes - offset;
            if (count > sizeof(pcm)) count = sizeof(pcm);
            take_music(&offset, pcm, count);
            wrote = true;
            ok = room_speaker_write(pcm, count / sizeof(pcm[0]));
        }
        if (!ok) {
            if (chime && got_effect) finish_effect(effect.sequence, false);
            (void)esp_codec_dev_close(s_speaker);
            opened = false;
            offset = 0;
            if (!cooling_down) ESP_LOGW(TAG, "room speaker write failed");
            failure_at = xTaskGetTickCount();
            cooling_down = true;
        } else {
            cooling_down = false;
            const unsigned source = chime ? AUDIO_TAP : got_effect ? AUDIO_EFFECT : AUDIO_CHANGE;
            if (wrote && !(logged_sources & source)) {
                logged_sources |= source;
                ESP_LOGI(TAG, "room speaker accepted PCM (%s, stereo 22050 Hz)",
                         chime ? "chime" : got_effect ? "effect" : "music");
            }
        }
    }
}

static TaskHandle_t wake_audio(void)
{
    if (!s_audio) return NULL;
    TaskHandle_t worker = atomic_load(&s_room_audio);
    if (worker != NULL) return worker;
    if (atomic_flag_test_and_set(&s_room_audio_starting)) return NULL;
    worker = atomic_load(&s_room_audio);
    if (worker == NULL) {
        if (s_effect_ack == NULL) s_effect_ack = xSemaphoreCreateBinaryStatic(&s_effect_ack_storage);
        BaseType_t created = pdFAIL;
        if (s_effect_ack) {
            /* The codec/I2S worker performs no flash writes. Keep its stack
             * out of the internal heap shared with the panel and hosted Wi-Fi. */
#if CONFIG_SPIRAM
            created = xTaskCreateWithCaps(room_audio_task, "lw_room_audio", 4096, NULL, 4, &worker,
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
            if (created != pdPASS)
                created = xTaskCreate(room_audio_task, "lw_room_audio", 4096, NULL, 4, &worker);
        }
        if (created == pdPASS) {
            atomic_store(&s_room_audio, worker);
            ESP_LOGI(TAG, "room audio worker started");
        } else {
            static bool warned;
            worker = NULL;
            if (!warned) {
                warned = true;
                ESP_LOGW(TAG, "room audio worker allocation failed (largest internal block %u B)",
                         (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
            }
        }
    }
    atomic_flag_clear(&s_room_audio_starting);
    return worker;
}

bool lw_hw_room_music(bool play)
{
    if (!play && atomic_load(&s_room_audio) == NULL) return true;
    if (play && s_music_pcm == NULL) {
        unsigned rate;
        const uint8_t *pcm;
        unsigned bytes;
        if (!lw_bgm_track(&pcm, &bytes, &rate) || rate != AUDIO_RATE || bytes < 2 || bytes % 2) return false;
        s_music_pcm = pcm;
        s_music_bytes = bytes;
    }
    TaskHandle_t worker = wake_audio();
    if (!worker) return false;
    atomic_store(&s_room_music, play);
    return xTaskNotify(worker, AUDIO_CHANGE, eSetBits) == pdPASS;
}

bool lw_hw_room_effect_write(const void *pcm, size_t bytes,
                             bool (*current)(lw_hw_effect_ticket_t), lw_hw_effect_ticket_t ticket)
{
    if (!pcm || !current || bytes == 0 || bytes > sizeof(s_effect.pcm) || (bytes & 1u)) return false;
    TaskHandle_t worker = wake_audio();
    if (worker == NULL || xTaskGetCurrentTaskHandle() == worker) return false;
    uint64_t sequence = 0;
    portENTER_CRITICAL(&s_effect_mux);
    if (s_effect_delivery.sequence == 0) {
        if (++s_effect_sequence == 0) ++s_effect_sequence;
        sequence = s_effect_sequence;
        memcpy(s_effect.pcm, pcm, bytes);
        s_effect.bytes = bytes;
        s_effect.current = current;
        s_effect.ticket = ticket;
        s_effect.sequence = sequence;
        s_effect_delivery = (lw_audio_delivery_t){.sequence = sequence};
    }
    portEXIT_CRITICAL(&s_effect_mux);
    if (sequence == 0) return false;
    bool expired = xTaskNotify(worker, AUDIO_EFFECT, eSetBits) != pdPASS;
    TickType_t remaining = pdMS_TO_TICKS(400) ? pdMS_TO_TICKS(400) : 1;
    TimeOut_t timeout;
    vTaskSetTimeOutState(&timeout);
    for (;;) {
        portENTER_CRITICAL(&s_effect_mux);
        bool ok = false;
        const bool done = lw_audio_finish_wait(&s_effect_delivery, sequence, expired, &ok);
        portEXIT_CRITICAL(&s_effect_mux);
        if (done) return ok;
        if (xTaskCheckForTimeOut(&timeout, &remaining) == pdTRUE) expired = true;
        else (void)xSemaphoreTake(s_effect_ack, remaining);
    }
}

void lw_hw_play_reminder(void)
{
    TaskHandle_t worker = wake_audio();
    if (worker) (void)xTaskNotify(worker, AUDIO_ALERT, eSetBits);
}

void lw_hw_touch_feedback(void)
{
    TaskHandle_t worker = wake_audio();
    if (worker) (void)xTaskNotify(worker, AUDIO_TAP, eSetBits);
}

void lw_hw_screen_blank(bool blank)
{
    if (!s_brightness) return;
    if (blank) (void)bsp_display_backlight_off();
    else (void)lw_hw_brightness_set(lw_hw_brightness_last());
}
#endif

bool lw_hw_time_get(struct tm *out)
{
    /* No RTC battery and no SNTP session yet: the caller must fall back to the
     * clearly labelled demo clock instead of inventing a date. */
    (void)out;
    return false;
}

const char *lw_hw_wifi_reason(void)
{
#if CONFIG_LW_NET_WIFI_ENABLE
    return "ESP32-C6 hosted stack compiled in; radio state reported by the connectivity service";
#else
    return "ESP32-C6 link is not integrated in this build; Wi-Fi reported Unsupported";
#endif
}

const char *lw_hw_time_reason(void)
{
    return "no RTC and no SNTP session; demo clock shown";
}

#endif /* ESP_PLATFORM */
