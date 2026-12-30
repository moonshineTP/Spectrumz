/**
 * @file link_uart.h
 * @brief The Link's serial port: USART1 through ST's HAL, wired to the ST-LINK virtual COM port.
 *
 * CubeMX sets the port up in usart.c: 921,600 baud 8N1, DMA both ways (docs/protocol.md). This
 * file moves the bytes: received ones go to the core's frame parser (link.h), and text leaves as
 * LOG frames. What a message means is not decided here: override link_uart_on_frame().
 */
#ifndef LINK_UART_H
#define LINK_UART_H

#include <stdbool.h>
#include <stdint.h>

#include "link.h"

#define LINK_UART_RX_BYTES 2048u /* 22 ms of a full-speed stream; read out at least every half */
#define LINK_UART_LOG_BYTES 96u  /* longest text of one LOG frame */

/** What passed through the port, for a debugger's Live Expressions. */
typedef struct {
    uint32_t rx_bytes;   /* bytes received */
    uint32_t rx_frames;  /* whole frames with a good CRC */
    uint32_t last_type;  /* message type of the last one, enum link_msg */
    uint32_t crc_errors; /* frames dropped by the parser */
    uint32_t restarts;   /* receptions the HAL stopped on a line error, and we started again */
    uint32_t tx_frames;  /* LOG frames handed to the DMA */
} link_uart_stats_t;

extern volatile link_uart_stats_t link_uart_stats;

/** @brief Starts receiving; call once, after MX_USART1_UART_Init(). */
void link_uart_start(void);

/**
 * @brief  Sends text to the App as one LOG frame, by DMA; never waits.
 * @param  text  ASCII; cut after LINK_UART_LOG_BYTES
 * @return false when the frame before it is still on its way: this one is dropped
 */
bool link_uart_log(const char *text);

/**
 * @brief  Called in interrupt context for every whole frame. Weak and empty, like the HAL's own
 *         callbacks: the Link firmware (UC3) defines its own and answers from there.
 * @param  link  holds the frame in type, len and payload until the function returns
 */
void link_uart_on_frame(const link_t *link);

#endif
