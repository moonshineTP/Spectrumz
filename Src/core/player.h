/**
 * @file player.h
 * @brief Hand-off index and the audio pull path.
 *
 * The audio context (SDL callback on the PC, DAC DMA half/full ISR on the Board)
 * calls player_fill; the show loop reads player_position. Position has one writer
 * at a time, so a relaxed/release atomic pair is enough on both targets.
 *
 * player_position is the hand-off index: samples given to the audio output, which
 * runs ahead of the Speaker chain by the output queue. A port subtracts its output
 * latency (SDL buffer on the PC, DMA half-buffer depth on the Board) to get Play
 * position as CONTEXT.md defines it. For now the PCM is one flat array; on the Board
 * link_pcm_read (core/link.h) replaces it.
 */
#ifndef CORE_PLAYER_H
#define CORE_PLAYER_H

#include <stdatomic.h>
#include <stdint.h>

typedef struct {
    const int16_t *pcm; /* 16-bit mono PCM */
    uint32_t length;    /* samples */
    _Atomic uint32_t position; /* hand-off index: next sample to give the audio output */
} player_t;

/** @brief Binds the player to a PCM array and rewinds the hand-off index to 0. */
void player_init(player_t *p, const int16_t *pcm, uint32_t length);

/** @brief Audio context: copies up to n samples to dst and pads the rest with silence. */
void player_fill(player_t *p, int16_t *dst, uint32_t n);

/** @brief Returns the hand-off index; subtract output latency to get Play position. */
uint32_t player_position(player_t *p);

/**
 * @brief Moves the hand-off index. Call only while the audio context is locked or
 *        paused: player_fill does a load-then-store, so a concurrent seek would be lost.
 */
void player_seek(player_t *p, uint32_t position);

#endif
