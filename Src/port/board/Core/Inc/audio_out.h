/**
 * @file audio_out.h
 * @brief Sound out: DAC channel 2 on PA5 (P2-21), fed by a circular DMA that TIM7 paces.
 *
 * As in the course (ch.5 p6-11 and p26-28): the DMA goes round a buffer of two halves, and the
 * half and full callbacks refill the half it has just left. CubeMX sets up DAC, TIM7 and DMA1
 * Stream 6; the samples come from the core's board_render().
 */
#ifndef AUDIO_OUT_H
#define AUDIO_OUT_H

#include <stdint.h>

#include "board.h"

#define AUDIO_HALF 256u /* samples in one half: 11.6 ms to refill it */

/** What the sound does, for a debugger's Live Expressions. */
typedef struct {
    uint32_t halves;       /* halves refilled: 86 more every second */
    uint32_t worst_cycles; /* slowest refill, CPU cycles; 2,090,000 is the limit */
    uint32_t errors;       /* DMA errors or DAC underruns, each followed by a restart */
} audio_out_stats_t;

extern volatile audio_out_stats_t audio_out_stats;

/** Volume, 256 = full scale. Change it in Live Expressions to match the amplifier. */
extern volatile uint32_t audio_out_volume;

/** @brief Starts the DAC at 0 V, lifts it to half its range in 1.4 s, and plays b from then on. */
void audio_out_start(board_t *b);

/** @brief Play position of b now, to the sample. Not from an interrupt above the DMA's. */
uint32_t audio_out_played(const board_t *b);

/** @brief Restarts the DMA if the DAC ever ran dry; call it now and then. */
void audio_out_check(void);

#endif
