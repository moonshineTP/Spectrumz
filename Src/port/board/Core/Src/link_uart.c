/**
 * @file link_uart.c
 * @brief USART1 with circular DMA reception and DMA transmission (see link_uart.h).
 */
#include "link_uart.h"

#include <string.h>

#include "usart.h"

volatile link_uart_stats_t link_uart_stats;

static link_t *parser;
static uint8_t rx[LINK_UART_RX_BYTES]; /* the DMA writes round and round in here */
static uint32_t rx_seen;               /* index of the first byte not parsed yet */
static uint8_t tx[LINK_OVERHEAD + LINK_UART_LOG_BYTES];

/** @brief Points the DMA at the start of rx; every half, full buffer and idle line calls back. */
static void receive(void)
{
    rx_seen = 0;
    HAL_UARTEx_ReceiveToIdle_DMA(&huart1, rx, sizeof rx);
    /* On any line error, even noise on a byte it read right, the HAL would stop the DMA and drop what
     * had not been parsed. The DMA goes on instead, and the CRC finds the frame that was hit. */
    __HAL_UART_DISABLE_IT(&huart1, UART_IT_ERR);
}

/** @brief Starts receiving (see link_uart.h). */
void link_uart_start(link_t *link)
{
    parser = link;
    receive();
}

/** @brief Weak default: ignores the frame (see link_uart.h). */
__weak void link_uart_on_frame(const link_t *link)
{
    UNUSED(link);
}

/** @brief Feeds the bytes that arrived since the last call to the frame parser. */
static void take(void)
{
    const uint32_t end = (sizeof rx - __HAL_DMA_GET_COUNTER(huart1.hdmarx)) % sizeof rx;
    while (rx_seen != end) {
        link_uart_stats.rx_bytes += 1;
        if (link_feed(parser, rx[rx_seen])) {
            link_uart_stats.rx_frames += 1;
            link_uart_stats.last_type = parser->type;
            link_uart_on_frame(parser);
        }
        rx_seen = (rx_seen + 1) % sizeof rx;
    }
    link_uart_stats.crc_errors = parser->crc_errors;
}

/** @brief Half the buffer, all of it, or an idle line: there are bytes to parse. */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *huart, uint16_t size)
{
    /* The position comes from the DMA itself, not from size: an idle line can be served before the
     * half-buffer event that preceded it, and the older size would then send us round the buffer. */
    UNUSED(size);
    if (huart == &huart1)
        take();
}

/** @brief The DMA stopped on an error of its own: parse what it brought, then start again. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart != &huart1)
        return;
    link_uart_stats.restarts += 1;
    take();
    receive();
}

/** @brief The flags stay up until the HAL reads the data register (see link_uart.h). */
void link_uart_check_line(void)
{
    if (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_NE) || __HAL_UART_GET_FLAG(&huart1, UART_FLAG_FE)
        || __HAL_UART_GET_FLAG(&huart1, UART_FLAG_ORE))
        link_uart_stats.line_errors += 1;
}

/** @brief tx belongs to the DMA until the last byte has left (see link_uart.h). */
uint8_t *link_uart_tx_buffer(void)
{
    return huart1.gState == HAL_UART_STATE_READY ? tx : NULL;
}

/** @brief Hands tx to the DMA (see link_uart.h). */
bool link_uart_send(size_t n)
{
    if (HAL_UART_Transmit_DMA(&huart1, tx, (uint16_t)n) != HAL_OK)
        return false;
    link_uart_stats.tx_frames += 1;
    return true;
}

/** @brief Sends one LOG frame (see link_uart.h). */
bool link_uart_log(const char *text)
{
    uint8_t *out = link_uart_tx_buffer();
    if (out == NULL)
        return false;
    const size_t len = strnlen(text, LINK_UART_LOG_BYTES);
    return link_uart_send(link_encode(out, LINK_LOG, (const uint8_t *)text, (uint16_t)len));
}
