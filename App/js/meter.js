/**
 * @file meter.js
 * @brief Meter and first Downbeat from per-beat accents.
 *
 * CONTEXT.md leaves open where the Meter comes from: the beat library gives tempo and
 * first beat only. The App estimates M here, from bass energies (below 200 Hz) that
 * convert.js measures at each Beat mark; a saved Spectrumz file keeps the Meter it holds.
 */

/** Meters the Board has a Dance for (CONTEXT.md "Dance"). */
export const METERS = [2, 3, 4, 5, 6, 7];

const LONGER_BY = 0.03; // a longer bar wins only by this much more explained variance: 4/4 against 2/4
const SURE_MIN = 0.1;   // below this share of explained variance no bar stands out: Meter unknown
const BEATS_MIN = 16;   // fewer beats than this show no bar repeating

/**
 * Mean accent at each place in a bar of m beats: out[p] = mean of accents[i], i % m == p.
 * @param {ArrayLike<number>} accents one value per Beat mark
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
 * How well a bar of m beats explains the accents: the share of their variance that the m
 * place means explain, adjusted for the m - 1 extra means a longer bar gets to fit.
 * @param {ArrayLike<number>} accents one value per beat, more than m of them
 * @param {number} m beats per bar
 * @returns {number} adjusted R², 0 when every accent is the same
 */
export function barScore(accents, m) {
  const n = accents.length, means = foldMeans(accents, m);
  // Grand mean, then the spread around it and around each place's own mean
  let mean = 0;
  for (let i = 0; i < n; i++) mean += accents[i];
  mean /= n;
  let total = 0, left = 0;
  for (let i = 0; i < n; i++) {
    total += (accents[i] - mean) ** 2;
    left += (accents[i] - means[i % m]) ** 2;
  }
  // Equal accents have no spread to explain: no bar, and no 0 / 0. Rounding leaves equal
  // accents a spread near 1e-32, so "none" means none next to the accents' own size.
  if (total <= 1e-12 * n * mean * mean) return 0;
  return 1 - (left / total) * ((n - 1) / (n - m));
}

/**
 * Estimates the Meter and the first Downbeat from accents.
 * @param {ArrayLike<number>} accents bass energy at each Beat mark, one per beat, all >= 0
 * @returns {{meter: number, firstDownbeat: number}} meter 2 to 7, or 0 when the song shows no
 *          clear bar; firstDownbeat in [0, meter) (0 when meter is 0)
 */
export function estimateMeter(accents) {
  // Too few beats to see a bar repeat: return unknown meter
  if (accents.length < BEATS_MIN) return { meter: 0, firstDownbeat: 0 };
  // Square roots keep a few very loud beats from deciding alone
  const a = Float64Array.from(accents, (x) => Math.sqrt(Math.max(0, x)));
  // Start from the shortest bar; a longer one must explain clearly more, or 4/4 would lose to
  // 2/4 by a hair and a 2/4 song would win 4/4 on noise
  let meter = METERS[0], best = barScore(a, meter);
  for (const m of METERS.slice(1)) {
    const s = barScore(a, m);
    if (s >= best + LONGER_BY) { meter = m; best = s; }
  }
  if (!(best >= SURE_MIN)) return { meter: 0, firstDownbeat: 0 };
  // The Downbeat is the place in the bar with the loudest mean
  const means = foldMeans(a, meter);
  return { meter, firstDownbeat: means.indexOf(Math.max(...means)) };
}
