/* Peanuts Native for Linux - the bottom screen's stats page, for a game with no Eden Duo companion (pnl_stats.c).
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once
#include <stdint.h>

int pnl_stats_init(void);                             /* loads the font; 0: no stats page */
int pnl_stats_render(uint8_t *rgba, int w, int h);    /* the page at the bottom window's size; 1 when drawn */
void pnl_stats_finger(float x, float y, int down);    /* a finger (panel pixels; down 1, up 0): wakes a dimmed page, a tap on the graph switches it */
