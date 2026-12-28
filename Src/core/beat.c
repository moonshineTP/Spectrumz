#include "beat.h"

/**
 * @brief Finds the largest i with marks[i] <= n, trying the hint and the beat after it
 *        before a binary search. Caller guarantees marks[0] <= n < marks[count - 1].
 */
static uint32_t find_beat(const beat_map_t *m, uint32_t n, uint32_t hint)
{
    /* Fast path: playback moves forward at most one beat between two looks. */
    if (hint + 1 < m->count && m->marks[hint] <= n) {
        if (n < m->marks[hint + 1])
            return hint;
        if (hint + 2 < m->count && n < m->marks[hint + 2])
            return hint + 1;
    }
    /* Seek: binary search with invariant marks[lo] <= n < marks[hi]. */
    uint32_t lo = 0, hi = m->count - 1;
    while (hi - lo > 1) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (m->marks[mid] <= n)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

/** @brief Locates Play position n in the Beat map and fills beat, Flip and bar position. */
bool beat_locate(const beat_map_t *m, uint32_t n, uint32_t *cursor, beat_pos_t *out)
{
    /* No beat spans n before the first Beat mark or from the last one on. */
    if (m->count < 2 || n < m->marks[0] || n >= m->marks[m->count - 1])
        return false;

    /* Find the beat and remember it for the next look. */
    uint32_t i = find_beat(m, n, *cursor);
    *cursor = i;

    /* Flip rule in integers: k = ceil(f * span / fs), j = floor(into * k / span). */
    uint64_t span = m->marks[i + 1] - m->marks[i]; /* > 0 because marks[i] <= n < marks[i+1] */
    uint64_t into = n - m->marks[i];
    uint32_t k = (uint32_t)((BEAT_FLIP_FLOOR_HZ * span + m->sample_rate - 1) / m->sample_rate);
    out->beat = i;
    out->flips = k;
    out->flip = (uint32_t)(into * k / span);
    out->phase_q16 = (uint16_t)((into << 16) / span);

    /* Bar position counts from the first Downbeat; pickups wrap to the bar's end. */
    out->count = (int32_t)i - (int32_t)m->first_downbeat;
    if (m->meter == 0) {
        out->bar_beat = 0; /* Meter unknown: no bar to place the beat in */
    } else {
        int32_t b = out->count % m->meter;
        out->bar_beat = (uint8_t)(b < 0 ? b + m->meter : b);
    }
    return true;
}
