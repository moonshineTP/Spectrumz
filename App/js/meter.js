/**
 * @file meter.js
 * @brief Meter and first Downbeat from per-beat accents.
 *
 * CONTEXT.md leaves open where the Meter comes from: the beat library gives tempo and
 * first beat only. The App lets the user pick M, and "Tự động" calls estimateMeter here.
 * Accents are bass energies (below 200 Hz) measured at each Beat mark by convert.js,
 * the same band the Dam Dam v1.7 meter learner leaned on.
 */

/** Meters the Board has a Dance for (CONTEXT.md "Dance"). */
export const METERS = [2, 3, 4];

/**
 * Mean accent at each place in a bar of m beats: out[p] = mean of accents[i], i % m == p.
 * @param {Float32Array} accents one value per Beat mark
 * @param {number} m beats per bar
 * @returns {number[]} m means
 */
export function foldMeans(accents, m) {
  // Sum and count per place in the bar, then divide
  const sum = new Array(m).fill(0), cnt = new Array(m).fill(0);
  for (let i = 0; i < accents.length; i++) { sum[i % m] += accents[i]; cnt[i % m]++; }
  return sum.map((s, p) => (cnt[p] ? s / cnt[p] : 0));
}

/**
 * Estimates the Meter and the first Downbeat from accents.
 * @param {Float32Array} accents bass energy at each Beat mark, one per beat, all >= 0
 * @returns {{meter: number, firstDownbeat: number}} meter 2, 3 or 4, or 0 when the song
 *          shows no clear bar; firstDownbeat in [0, meter) (0 when meter is 0)
 */
export function estimateMeter(accents) {
  // Too few beats to see a bar repeat: stay out, as the v1.7 learner did
  if (accents.length < 16) return { meter: 0, firstDownbeat: 0 };

  // TODO(human): score each M in METERS with foldMeans(accents, M), pick the M and the
  // place p whose mean stands out most, and return { meter: M, firstDownbeat: p }; return
  // meter 0 when no candidate stands out enough. Mind that a 4/4 accent also looks like 2/4.
  return { meter: 0, firstDownbeat: 0 };
}
