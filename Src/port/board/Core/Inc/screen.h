/**
 * @file screen.h
 * @brief What the kit shows and feels: the Scenes on the LCD, moved by the stage (stage.h) and by
 *        the kit's own button and tilt (io.h).
 */
#ifndef SCREEN_H
#define SCREEN_H

#include <stdint.h>

/** @brief Starts the display, the inputs and the stage; call once, after board_port_start(). */
void screen_init(void);

/** @brief USER was pressed (F7): the song stops or goes on. began_ms: tick of the first contact. */
void screen_press(uint32_t began_ms);

/** @brief One turn of the screen task: draws a frame if one is due. */
void screen_step(void);

#endif
