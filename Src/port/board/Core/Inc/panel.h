/**
 * @file panel.h
 * @brief The kit's LCD as one call: show this frame.
 *
 * Behind it, ST's BSP starts the SDRAM, the ILI9341 and the LTDC. A frame of Palette indices
 * becomes RGB565 in one of two SDRAM buffers, and the LTDC changes buffers between two scans, so
 * nobody ever sees half a frame.
 */
#ifndef PANEL_H
#define PANEL_H

#include <stdint.h>

/** The two buffers fill the SDRAM up to here. From here on it is free, once panel_init() has run. */
#define PANEL_SDRAM_END 0xD004B000u

/** @brief Starts the display. Uses SPI5, so call it before the gyroscope starts. */
void panel_init(void);

/**
 * @brief Shows a frame and sleeps until the panel has taken it; the frame may then be reused.
 *        Only from a task.
 * @param frame SHOW_W x SHOW_H Palette indices, row by row
 * @return milliseconds spent waiting for the panel, as opposed to working; at most 50
 */
uint32_t panel_show(const uint8_t *frame);

#endif
