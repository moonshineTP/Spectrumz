/**
 * @file beat.js
 * @brief Beat map lookup and the Flip rule, a line-for-line mirror of Src/core/beat.c.
 *
 *   Beat phase  phi(n) = (n - b_i) / (b_{i+1} - b_i)
 *   Flips/beat  k = ceil(f * (b_{i+1} - b_i) / fs), f = 6 Hz
 *   Flip index  j = floor(phi * k)
 *
 * Integer math only, so the App's preview draws the very frame the Board draws.
 * tests/parity.test.mjs checks it against vectors printed by the C code.
 */

export const FLIP_FLOOR_HZ = 6; // f: lowest Flip rate (CONTEXT.md "Animation rate")

/**
 * @typedef {object} BeatMap
 * @property {Uint32Array} marks Beat marks, ascending
 * @property {number} sampleRate fs in Hz
 * @property {number} meter M, or 0 when unknown
 * @property {number} firstDownbeat index into marks of the first Downbeat
 */

/**
 * @typedef {object} BeatPos
 * @property {number} beat i with b_i <= n < b_{i+1}
 * @property {number} count beats since the first Downbeat, negative on pickups
 * @property {number} flip j, 0 <= j < k
 * @property {number} flips k
 * @property {number} barBeat place in the bar, 0 = Downbeat; 0 when Meter is unknown
 * @property {number} phaseQ16 phi in Q0.16
 */

/**
 * Largest i with marks[i] <= n: hint first, then binary search (find_beat).
 * @param {Uint32Array} marks Beat marks; caller guarantees marks[0] <= n < marks[last]
 * @param {number} n Play position
 * @param {number} hint last beat index
 * @returns {number}
 */
function findBeat(marks, n, hint) {
  // Fast path: playback moves forward at most one beat between two looks
  if (hint + 1 < marks.length && marks[hint] <= n) {
    if (n < marks[hint + 1]) return hint;
    if (hint + 2 < marks.length && n < marks[hint + 2]) return hint + 1;
  }
  // Seek: binary search with invariant marks[lo] <= n < marks[hi]
  let lo = 0, hi = marks.length - 1;
  while (hi - lo > 1) {
    const mid = lo + ((hi - lo) >> 1);
    if (marks[mid] <= n) lo = mid; else hi = mid;
  }
  return lo;
}

/** Stateful locator: keeps the cursor between calls, as the Board keeps it. */
export class BeatLocator {
  /**
   * @param {BeatMap} map Beat map to search
   */
  constructor(map) {
    this.map = map;
    this.cursor = 0;
  }

  /**
   * Locates Play position n (beat_locate).
   * @param {number} n Play position in samples
   * @returns {BeatPos | null} null before the first Beat mark and from the last one on
   */
  locate(n) {
    const m = this.map, marks = m.marks;
    // No beat spans n outside the Beat map
    if (marks.length < 2 || n < marks[0] || n >= marks[marks.length - 1]) return null;
    // Find the beat and remember it for the next look
    const i = findBeat(marks, n, this.cursor);
    this.cursor = i;
    // Flip rule in integers: k = ceil(f * span / fs), j = floor(into * k / span)
    const span = marks[i + 1] - marks[i];
    const into = n - marks[i];
    const k = Math.floor((FLIP_FLOOR_HZ * span + m.sampleRate - 1) / m.sampleRate);
    const flip = Math.floor((into * k) / span);
    const phaseQ16 = Math.floor((into * 65536) / span);
    // Bar position counts from the first Downbeat; pickups wrap to the bar's end
    const count = i - m.firstDownbeat;
    let barBeat = 0;
    if (m.meter) { const b = count % m.meter; barBeat = b < 0 ? b + m.meter : b; }
    return { beat: i, count, flip, flips: k, barBeat, phaseQ16 };
  }
}
