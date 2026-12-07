/* Little World V5.1 - the hand-testing door (see lw_v51_console.c).
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>

/* Starts a serial REPL with the "w" weather command. Only compiled when
 * CONFIG_LW_V51_DEBUG_CONSOLE is set; returns false if the UART is busy. */
bool lw_v51_console_start(void);
