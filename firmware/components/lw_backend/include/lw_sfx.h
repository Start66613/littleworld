/* One-shot and ambient sound effects read from the card. SPDX-License-Identifier: MIT */
#ifndef LW_SFX_H
#define LW_SFX_H

#include <stdbool.h>

/* The yard and the room both want to be audible: leaves when the wind picks up,
 * rain under the eaves, a bark when the puppy is petted. Everything here is
 * fire-and-forget and never blocks the caller - LVGL owns the caller's thread,
 * and a card read there would show up as a dropped frame.
 *
 * Sounds are 22050 Hz mono 16-bit PCM WAVs, the same shape the card already
 * carries for the music bed. A missing file, an unavailable codec or a full
 * queue all return false and stay silent; nothing about the UI depends on it. */

void lw_sfx_init(const char *root);

/* Fire one clip once. Returns false when the queue is full or the codec is
 * gone; it never waits for the previous clip to finish. */
bool lw_sfx_play(const char *name);

/* Replace the looping ambience (wind, rain). Passing the clip that is already
 * looping is a no-op, so callers can ask every tick. */
bool lw_sfx_loop(const char *name);
void lw_sfx_stop_loop(void);

/* True when a codec opened at least once, which is what the console reports. */
bool lw_sfx_available(void);

#endif /* LW_SFX_H */
