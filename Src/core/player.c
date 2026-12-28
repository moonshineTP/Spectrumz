#include "player.h"

#include <string.h>

/** @brief Binds the player to a PCM array and rewinds the hand-off index to 0. */
void player_init(player_t *p, const int16_t *pcm, uint32_t length)
{
    p->pcm = pcm;
    p->length = length;
    atomic_init(&p->position, 0);
}

/** @brief Audio context: copies up to n samples, pads with silence, advances the index. */
void player_fill(player_t *p, int16_t *dst, uint32_t n)
{
    /* Take what is left of the PCM, at most n samples. */
    uint32_t pos = atomic_load_explicit(&p->position, memory_order_relaxed);
    uint32_t left = pos < p->length ? p->length - pos : 0;
    uint32_t take = n < left ? n : left;

    /* Copy, pad the tail with silence, then publish the new hand-off index. */
    memcpy(dst, p->pcm + pos, take * sizeof *dst);
    memset(dst + take, 0, (n - take) * sizeof *dst);
    atomic_store_explicit(&p->position, pos + take, memory_order_release);
}

/** @brief Returns the hand-off index as last published by the audio context. */
uint32_t player_position(player_t *p)
{
    return atomic_load_explicit(&p->position, memory_order_acquire);
}

/** @brief Moves the hand-off index, clamped to the PCM length; caller locks the audio context. */
void player_seek(player_t *p, uint32_t position)
{
    atomic_store_explicit(&p->position, position < p->length ? position : p->length,
                          memory_order_release);
}
