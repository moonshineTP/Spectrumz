/**
 * @file beat.h
 * @brief Beat map lookup and the Flip rule (CONTEXT.md "Animation rate", ADR 0002).
 *
 * Beat phase  phi(n) = (n - b_i) / (b_{i+1} - b_i)
 * Flips/beat  k = ceil(60 f / B) = ceil(f * (b_{i+1} - b_i) / fs)
 * Flip index  j = floor(phi * k)
 * All integer, so the Board and the PC agree bit for bit.
 */
#ifndef CORE_BEAT_H
#define CORE_BEAT_H

#include <stdbool.h>
#include <stdint.h>

#define BEAT_FLIP_FLOOR_HZ 6u /* f: lowest Flip rate */

typedef struct {
    const uint32_t *marks;   /* Beat marks: PCM sample index of each beat start, ascending */
    uint32_t count;
    uint32_t sample_rate;    /* fs in Hz */
    uint8_t meter;           /* M: beats per bar, 2, 3 or 4; 0 = unknown (Tier 1 START has none) */
    uint32_t first_downbeat; /* index into marks of the first Downbeat; 0 when unknown */
} beat_map_t;

typedef struct {
    uint32_t beat;      /* i with b_i <= n < b_{i+1} */
    int32_t count;      /* i - first_downbeat: beats since the first Downbeat, negative on pickups */
    uint32_t flip;      /* j, 0 <= j < k */
    uint32_t flips;     /* k */
    uint8_t bar_beat;   /* place in the bar, 0 = Downbeat; always 0 when Meter is unknown */
    uint16_t phase_q16; /* phi in Q0.16 */
} beat_pos_t;

/**
 * @brief Locates Play position n in the Beat map.
 * @param cursor keeps the last beat index, so forward playback costs O(1) and a seek
 *        falls back to binary search.
 * @return false before the first Beat mark and from the last Beat mark on, where no
 *         beat spans n.
 */
bool beat_locate(const beat_map_t *map, uint32_t n, uint32_t *cursor, beat_pos_t *out);

#endif
