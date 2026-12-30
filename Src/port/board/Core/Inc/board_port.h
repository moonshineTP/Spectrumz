/**
 * @file board_port.h
 * @brief Joins the core's board.h to the kit: USART1 brings the frames, the DAC takes the sound,
 *        the millisecond tick sends the reports.
 *
 * Interrupt levels, set in CubeMX, follow the three contexts of board.h: audio DMA 11, Link 12,
 * tick 14; the main loop is below them all.
 */
#ifndef BOARD_PORT_H
#define BOARD_PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "board.h"

/** @brief Starts the Link and the sound; call once, after the MX_..._Init() functions. */
void board_port_start(void);

/** @brief Call once a millisecond, from SysTick: liveness, HELLO_ACK, STATUS and LOG. */
void board_port_tick_1ms(void);

/** @brief The Board's state, to read only. */
const board_t *board_port_state(void);

/** @brief Play position now, in samples. */
uint32_t board_port_played(void);

/** @brief One press of USER: pauses the song or plays on; false when there is none. */
bool board_port_press(void);

#endif
