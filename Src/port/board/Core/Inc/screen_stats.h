/**
 * @file screen_stats.h
 * @brief Measures the screen on the real panel: Flips a second and Flips missed (N4), drawing
 *        times, and the delays of the button (F7) and the tilt (F8).
 *
 * It only watches: without its four calls screen.c shows the same pictures. The numbers lie in
 * screen_stats, to be read over SWD; build.py prints the address.
 */
#ifndef SCREEN_STATS_H
#define SCREEN_STATS_H

#include <stdbool.h>
#include <stdint.h>

#include "io.h"
#include "show.h"
#include "stage.h"

/** @brief Marks the numbers as valid; call once the screen is up. */
void stats_start(void);

/** @brief A press of USER was handled, took_ms after its first contact; acted: it paused the song or
 *         let it go on. */
void stats_press(bool acted, uint32_t took_ms);

/** @brief A turn of the screen task: what the stage asks for, what the kit's inputs say, and what
 *         the Dance is drawn with. */
void stats_turn(const stage_t *stage, const io_input_t *kit, const show_in_t *in);

/** @brief The frame of this turn is on the panel; work_ms went into drawing it, waiting left out. */
void stats_frame(uint32_t work_ms);

#endif
