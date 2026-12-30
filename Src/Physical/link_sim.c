/**
 * @file link_sim.c
 * @brief The Board's own Link logic as a PC library, so link.py can be tried without a kit.
 *
 * It wraps core/board.c, the code the kit runs, in five plain functions for Python's ctypes.
 */
#include "board.h"

static board_t board;
static int16_t ring[BOARD_CAP];

/** @brief Starts a fresh Board. */
__declspec(dllexport) void sim_init(void)
{
    board_init(&board, ring);
}

/** @brief The UART's receive callback: n bytes arrived at tick now_ms. */
__declspec(dllexport) void sim_receive(const uint8_t *bytes, uint32_t n, uint32_t now_ms)
{
    for (uint32_t i = 0; i < n; ++i)
        if (link_feed(&board.link, bytes[i]))
            board_on_frame(&board, now_ms);
}

/** @brief The DAC's callback: n samples go out; returns the loudest of them. */
__declspec(dllexport) int32_t sim_render(uint32_t n)
{
    int16_t out[256];
    int32_t loudest = 0;
    board_render(&board, out, n);
    for (uint32_t i = 0; i < n; ++i) {
        const int32_t level = out[i] < 0 ? -out[i] : out[i];
        loudest = level > loudest ? level : loudest;
    }
    return loudest;
}

/** @brief The main loop, once a millisecond: writes the next frame to out and returns its size. */
__declspec(dllexport) uint32_t sim_poll(uint32_t now_ms, uint32_t into, uint8_t *out)
{
    return (uint32_t)board_poll(&board, now_ms, board_played(&board, into), out);
}

/** @brief Room sim_poll() needs in out. */
__declspec(dllexport) uint32_t sim_frame_bytes(void)
{
    return BOARD_FRAME_BYTES;
}
