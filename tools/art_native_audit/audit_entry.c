/* Unchanged application startup, only headless life experiments permitted.
 * SPDX-License-Identifier: MIT */
#define main lw_art_game_entry
#include "main_v5_host.c"
#undef main

int main(int argc, char **argv)
{
    if (!lw_art_prepare(argc, argv)) {
        fputs("Usage: LittleWorldArtAudit --life-check|--life-run ABS_CARD ABS_FRESH_OUT "
              "[SECONDS SPEED SEED WMO HOUR FPS]\n"
              "Only canonical absolute paths; use a fresh output outside the source card.\n", stderr);
        return 2;
    }
    return lw_art_game_entry(argc, argv);
}
