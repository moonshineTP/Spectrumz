/**
 * @file link_uart.h
 * @brief The Link's serial port: USART1 through ST's HAL, wired to the ST-LINK virtual COM port.
 *
 * CubeMX sets the port up in usart.c: 921,600 baud 8N1, DMA both ways (docs/protocol.md). This
 * file moves the bytes: received ones go to the core's frame parser (link.h), and whole frames
 * leave by DMA. What a message means is not decided here: override link_uart_on_frame().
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
    uint32_t restarts;   /* receptions the HAL stopped on a DMA error, and we started again */
    uint32_t tx_frames;  /* frames handed to the DMA */
    uint32_t line_errors; /* times the line was seen noisy, badly framed or overrun */
} link_uart_stats_t;

extern volatile link_uart_stats_t link_uart_stats;

/**
 * @brief  Starts receiving; call once, after MX_USART1_UART_Init().
 * @param  parser  gets every byte; link_init() has been called on it
 */
void link_uart_start(link_t *parser);

/** @brief Counts the line errors; call from USART1_IRQHandler(), before the HAL clears their flags. */
void link_uart_check_line(void);

/** @brief Room for one frame of LINK_OVERHEAD + LINK_UART_LOG_BYTES, or NULL while the last one leaves. */
uint8_t *link_uart_tx_buffer(void);

/** @brief Sends the n bytes written to link_uart_tx_buffer(), by DMA; never waits. */
bool link_uart_send(size_t n);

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
