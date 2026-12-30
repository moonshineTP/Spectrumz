/**
 * @file board_port.c
 * @brief The Board on the kit (see board_port.h).
 */
#include "board_port.h"

#include "audio_out.h"
#include "link_uart.h"
#include "main.h"

/* The Playout buffer is the whole CCM: 64 KB that only the CPU can reach, and only the CPU needs. */
#define RING ((int16_t *)CCMDATARAM_BASE)
_Static_assert(BOARD_CAP * sizeof(int16_t) == 64u * 1024u, "the Playout buffer fills the CCM");
_Static_assert(BOARD_FRAME_BYTES <= LINK_UART_TX_BYTES, "the port has room for every report");

static board_t board;

/** @brief Starts the Link and the sound (see board_port.h). */
void board_port_start(void)
{
    board_init(&board, RING);
    link_uart_start(&board.link);
    audio_out_start(&board);
}

/** @brief A whole frame came in; the parser that holds it is board.link itself. */
void link_uart_on_frame(void)
{
    board_on_frame(&board, HAL_GetTick());
}

/** @brief Reports to the App (see board_port.h). The only place that sends, so two frames never mix. */
void board_port_report(void)
{
    audio_out_check();
    uint8_t *out = link_uart_tx_buffer();
    const uint32_t played = audio_out_played(&board);
    /* The Link and the sound change the same state in their interrupts, where no mutex can wait:
     * a few microseconds without them. */
    __disable_irq();
    const size_t n = board_poll(&board, HAL_GetTick(), played, out);
    __enable_irq();
    if (n > 0)
        link_uart_send(n);
}

/** @brief The Board's state (see board_port.h). */
const board_t *board_port_state(void)
{
    return &board;
}

/** @brief Play position (see board_port.h). */
uint32_t board_port_played(void)
{
    return audio_out_played(&board);
}

/** @brief USER was pressed (see board_port.h). */
bool board_port_press(void)
{
    __disable_irq();
    const bool done = board_pause(&board);
    __enable_irq();
    return done;
}
