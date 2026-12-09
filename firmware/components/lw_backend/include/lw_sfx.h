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
 * carries for the music bed. Missing files or an unavailable codec stay
 * silent; a return value of true only means the request was accepted. */

void lw_sfx_init(const char *root);

/* Fire one clip once. Returns false when muted, unavailable or the queue is
 * full; never waits for the previous clip or card read. */
bool lw_sfx_play(const char *name);
/* At most one optional detail is pending. UI one-shots always win. */
bool lw_sfx_play_detail(const char *name);
/* Mute immediately and discard queued sounds; keep the selected loop so an
 * unmute can resume it. Hardware volume remains owned by the system audio path. */
void lw_sfx_set_enabled(bool enabled);

/* Replace the looping ambience (wind, rain). Passing the clip that is already
 * looping is a no-op, so callers can ask every tick. */
bool lw_sfx_loop(const char *name);
void lw_sfx_stop_loop(void);

/* True after a successful codec open or write; a later output failure clears it. */
bool lw_sfx_available(void);

#endif /* LW_SFX_H */
