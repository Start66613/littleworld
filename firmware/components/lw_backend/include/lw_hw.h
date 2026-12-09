/* Board capabilities that the OS backend may report to the UI.
 * Every flag is set only after the corresponding BSP call actually succeeded.
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool brightness;   /* backlight can be dimmed through the BSP */
    bool audio;        /* ES8311 speaker path opened and accepts volume */
    bool wifi;         /* C6 link is not integrated in this round */
    bool time_source;  /* wall clock is valid (RTC or SNTP) */
} lw_hw_caps_t;

/* Probes brightness, optional audio, and reports fixed-unsupported radios.
 * Never powers a codec that was not detected by the BSP. */
lw_hw_caps_t lw_hw_begin(bool enable_audio);

bool lw_hw_brightness_set(unsigned percent); /* clamped to 10..100 */
unsigned lw_hw_brightness_last(void);
bool lw_hw_volume_set(unsigned percent, bool muted);
void lw_hw_play_reminder(void); /* request a short asynchronous chime */
bool lw_hw_room_music(bool play);
/* SFX worker only. Copy at most 512 bytes of 22.05 kHz mono PCM16 into the
 * existing speaker task, wait for one acknowledgment, and then reuse the
 * source. The predicate can invalidate queued effects before output. */
bool lw_hw_room_effect_write(const void *pcm, size_t bytes,
                             bool (*current)(const void *), const void *request);
void lw_hw_touch_feedback(void);
void lw_hw_screen_blank(bool blank);
bool lw_hw_time_get(struct tm *out);

/* Reason strings for reports and logs; never NULL. */
const char *lw_hw_wifi_reason(void);
const char *lw_hw_time_reason(void);

#ifdef __cplusplus
}
#endif
