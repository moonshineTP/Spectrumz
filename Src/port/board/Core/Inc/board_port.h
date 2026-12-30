/**
 * @file board_port.h
 * @brief Joins the core's board.h to the kit: USART1 brings the frames, the DAC takes the sound,
 *        the report task sends the reports.
 *
 * The three contexts of board.h are here: the audio DMA interrupt on level 11, the Link's on 12,
 * and below every interrupt the tasks of freertos.c, report above input above screen.
 */
#ifndef BOARD_PORT_H
#define BOARD_PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "board.h"

/** @brief Starts the Link and the sound; call once, after the MX_..._Init() functions. */
void board_port_start(void);

/** @brief Call once a millisecond, from the report task: liveness, HELLO_ACK, STATUS and LOG. */
void board_port_tick_1ms(void);

/** @brief The Board's state, to read only. */
const board_t *board_port_state(void);

/** @brief Play position now, in samples. */
uint32_t board_port_played(void);

/** @brief One press of USER: pauses the song or plays on; false when there is none. */
bool board_port_press(void);

#endif
