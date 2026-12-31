/**
 * @file audio_out.c
 * @brief DAC, TIM7 and circular DMA (see audio_out.h).
 */
#include "audio_out.h"

#include "dac.h"
#include "tim.h"

#define DAC_MIDDLE 2048u /* half the range: silence */
#define RISE 15u         /* samples per code on the way up to it: 1.4 s, so the speaker does not pop */

volatile audio_out_stats_t audio_out_stats;
/* +-208 DAC codes, about 0.15 V, the most for an 8 ohm speaker: with the knob fully up, a full-scale
 * sine gives 0.35 W of the speaker's 0.5 W and takes some 100 mA, all the kit's 5V pin gives. Music
 * takes far less. A 4 ohm speaker allows 18. */
volatile uint32_t audio_out_volume = 26u;

static board_t *board;
static uint16_t dma[2u * AUDIO_HALF]; /* SRAM: the DMA cannot reach the CCM */

/** @brief Refills one half with the next block of the song, as 12-bit DAC codes. */
static void refill(uint16_t *half)
{
    static int16_t pcm[AUDIO_HALF];
    const uint32_t t0 = DWT->CYCCNT;
    board_render(board, pcm, AUDIO_HALF);
    /* Signed 16 bits around 0 become 12 bits around the level of silence. That level rises once,
     * from 0 V to the middle of the range; no song can sound so soon, START alone takes 3 s. */
    static uint32_t rise;
    const int32_t volume = (int32_t)audio_out_volume;
    for (uint32_t i = 0; i < AUDIO_HALF; ++i) {
        if (rise < DAC_MIDDLE * RISE)
            rise += 1;
        half[i] = (uint16_t)((int32_t)(rise / RISE) + (pcm[i] * volume >> 12));
    }
    const uint32_t cycles = DWT->CYCCNT - t0;
    if (cycles > audio_out_stats.worst_cycles)
        audio_out_stats.worst_cycles = cycles;
    audio_out_stats.halves += 1;
}

/** @brief The DMA has left the first half: refill it while the second one plays. */
void HAL_DACEx_ConvHalfCpltCallbackCh2(DAC_HandleTypeDef *h)
{
    UNUSED(h);
    refill(&dma[0]);
}

/** @brief The DMA has left the second half and begins again at the first. */
void HAL_DACEx_ConvCpltCallbackCh2(DAC_HandleTypeDef *h)
{
    UNUSED(h);
    refill(&dma[AUDIO_HALF]);
}

/** @brief Points the DMA at the buffer and lets TIM7 pace it. */
static void run(void)
{
    HAL_DAC_Start_DMA(&hdac, DAC_CHANNEL_2, (const uint32_t *)dma, 2u * AUDIO_HALF, DAC_ALIGN_12B_R);
    HAL_TIM_Base_Start(&htim7);
}

/** @brief Starts with silence (see audio_out.h). */
void audio_out_start(board_t *b)
{
    board = b;
    /* The cycle counter times the refills. */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    run(); /* dma is all zeros: 0 V, where the pin rests before the DAC is on */
}

/** @brief Play position to the sample (see audio_out.h). */
uint32_t audio_out_played(const board_t *b)
{
    uint32_t blocks, played;
    /* The counter runs down from the buffer's length. If a refill came in between, the block it
     * counts in is another one: look again. */
    do {
        blocks = b->blocks;
        const uint32_t at = 2u * AUDIO_HALF - __HAL_DMA_GET_COUNTER(hdac.DMA_Handle2);
        played = board_played(b, at % AUDIO_HALF);
    } while (blocks != b->blocks);
    return played;
}

/** @brief After an underrun the DAC asks for no more data, so the sound would stay off for good
 *         (see audio_out.h). */
void audio_out_check(void)
{
    if (!__HAL_DAC_GET_FLAG(&hdac, DAC_FLAG_DMAUDR2) && HAL_DAC_GetError(&hdac) == HAL_DAC_ERROR_NONE)
        return;
    audio_out_stats.errors += 1;
    HAL_TIM_Base_Stop(&htim7);
    HAL_DAC_Stop_DMA(&hdac, DAC_CHANNEL_2);
    __HAL_DAC_CLEAR_FLAG(&hdac, DAC_FLAG_DMAUDR2);
    hdac.ErrorCode = HAL_DAC_ERROR_NONE;
    run();
}
