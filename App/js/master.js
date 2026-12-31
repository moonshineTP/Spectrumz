/**
 * @file master.js
 * @brief The song as the kit's 0.5 W speaker can play it: the bass it cannot sound taken out, then
 * the level raised under a limiter. Only the copy sent to the real Board comes through here.
 */

/** Below this the small speaker rattles rather than sounds. */
export const CUTOFF_HZ = 300;
/** The limiter's ceiling, -1 dBFS. */
export const CEILING = 10 ** (-1 / 20);
const DRIVE = 10 ** (12 / 20); // how far over the ceiling the reference level is pushed
const MAX_MAKEUP = 10 ** (30 / 20); // so that a nearly silent song does not become loud noise
const LOOKAHEAD_S = 0.005;
const RELEASE_S = 0.05;

/**
 * One second-order highpass (R. Bristow-Johnson's cookbook).
 * @param {Float32Array} x samples
 * @param {number} fs sample rate, Hz
 * @param {number} cutoff Hz
 * @param {number} q of this section
 * @returns {Float32Array} a filtered copy
 */
function biquad(x, fs, cutoff, q) {
  const w = (2 * Math.PI * cutoff) / fs, cos = Math.cos(w), alpha = Math.sin(w) / (2 * q), a0 = 1 + alpha;
  const b0 = (1 + cos) / 2 / a0, b1 = -(1 + cos) / a0, a1 = (-2 * cos) / a0, a2 = (1 - alpha) / a0;
  const y = new Float32Array(x.length);
  for (let i = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0; i < x.length; i++) {
    const v = b0 * (x[i] + x2) + b1 * x1 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = x[i]; y2 = y1; y1 = y[i] = v;
  }
  return y;
}

/**
 * Fourth-order Butterworth highpass: 24 dB less for every octave below the cutoff.
 * @param {Float32Array} x samples
 * @param {number} fs sample rate, Hz
 * @returns {Float32Array} a filtered copy
 */
export function highpass(x, fs, cutoff = CUTOFF_HZ) {
  // The two sections' Q: 1 / (2 cos(pi/8)) and 1 / (2 cos(3 pi/8))
  return biquad(biquad(x, fs, cutoff, 0.5412), fs, cutoff, 1.3066);
}

/**
 * The smallest value within `half` samples on either side of each one.
 * @param {Float32Array} g values
 * @param {number} half samples
 * @returns {Float32Array}
 */
function slidingMin(g, half) {
  const n = g.length, out = new Float32Array(n), queue = new Int32Array(n); // indices, values rising
  for (let i = 0, head = 0, tail = 0, next = 0; i < n; i++) {
    for (; next < n && next <= i + half; next++) {
      while (tail > head && g[queue[tail - 1]] >= g[next]) tail--;
      queue[tail++] = next;
    }
    while (queue[head] < i - half) head++;
    out[i] = g[queue[head]];
  }
  return out;
}

/**
 * Holds every peak under the ceiling: the gain starts to fall before the peak and recovers slowly.
 * @param {Float32Array} x samples, changed in place
 * @param {number} fs sample rate, Hz
 * @returns {Float32Array} x
 */
function limit(x, fs) {
  const n = x.length, half = Math.round(LOOKAHEAD_S * fs), release = Math.exp(-1 / (RELEASE_S * fs));
  const need = new Float32Array(n);
  for (let i = 0; i < n; i++) need[i] = Math.min(1, CEILING / Math.abs(x[i]));
  // Each average below is of minima whose windows all hold sample i, so it never exceeds need[i]
  const low = slidingMin(need, half);
  let sum = 0, count = 0, gain = 1;
  for (let i = 0; i < Math.min(half, n); i++) { sum += low[i]; count++; }
  for (let i = 0; i < n; i++) {
    if (i + half < n) { sum += low[i + half]; count++; }
    if (i > half) { sum -= low[i - half - 1]; count--; }
    const target = sum / count;
    gain = target < gain ? target : release * gain + (1 - release) * target;
    x[i] *= gain;
  }
  return x;
}

/**
 * The level of the song that DRIVE is measured from; 0 for silence. The limiter holds the ceiling
 * whatever this returns, so it decides only how loud the song comes out.
 * @param {Float32Array} y the song after the highpass
 * @returns {number} full scale = 1
 */
function reference(y) {
  // The level that 99.9 % of the samples stay under, so a few stray peaks cannot move it
  let top = 0;
  for (let i = 0; i < y.length; i++) top = Math.max(top, Math.abs(y[i]));
  if (top === 0) return 0;
  const bins = new Uint32Array(1024);
  for (let i = 0; i < y.length; i++) bins[Math.min(1023, Math.floor((Math.abs(y[i]) / top) * 1024))]++;
  let k = 1023;
  for (let over = y.length / 1000; k > 0 && over >= bins[k]; k--) over -= bins[k];
  return (top * (k + 1)) / 1024;
}

/**
 * Mixes a song for the real Board. The length stays, so Beat marks and Play position still fit.
 * @param {Int16Array} pcm mono samples
 * @param {number} fs sample rate, Hz
 * @returns {Int16Array} a new array
 */
export function master(pcm, fs) {
  const x = new Float32Array(pcm.length);
  for (let i = 0; i < pcm.length; i++) x[i] = pcm[i] / 32768;
  const y = highpass(x, fs);
  const level = reference(y);
  const makeup = level > 0 ? Math.min(MAX_MAKEUP, (CEILING * DRIVE) / level) : 0;
  for (let i = 0; i < y.length; i++) y[i] *= makeup;
  limit(y, fs);
  const out = new Int16Array(y.length);
  for (let i = 0; i < y.length; i++) out[i] = Math.round(y[i] * 32767);
  return out;
}
