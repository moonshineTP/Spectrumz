/**
 * @file tempo.js
 * @brief Corrects the library's tempo in bars of 3, 5 or 7 beats, then picks tempo and first beat.
 *
 * The library may time bars instead of beats, then double that rate into 90 to 180 BPM.
 * Doubling misses the beat when a bar has M = 3, 5 or 7: the true tempo is then
 * tempo * M / 2^k. We try those few values against the bass onsets.
 *
 * The library hears under 240 Hz only and answers 90 to 180 BPM only. pickBeat() listens to the
 * bass and to everything over 2,000 Hz, above most of a voice, lists the tempi and first beats
 * that fit either, and ranks them by 28 measurements of how the song folds and repeats.
 */

import { fMeasure, F_TARGET } from './check.js';

/** Tempi the App can answer, BPM. */
export const TEMPO_RANGE = [55, 185];
/** Tempo range of the library, BPM. */
const TEMPO_MIN = 90, TEMPO_MAX = 180;

const ODD_BARS = [3, 5, 7], FIT_TOL_S = 0.035, PHASE_STEPS = 50, HOP_S = 0.01, GAP_FRAMES = 8, RISE_MIN = 0.1;
const BASS_HZ = 200, TREBLE_HZ = 2000;
const TREBLE_WEIGHT = 1.5, STRIKE_S = 0.03, BEAT_STEPS = 48;
const GUESSES = [1, 1 / 2, 3 / 4]; // the library is right, reads a slow song twice as fast, or a waltz at 4/3
const LAGS = [1 / 4, 1 / 3, 1 / 2, 1, 2, 3, 4]; // beats
/**
 * One weight per measurement of beatChoices(), in its order; learnt off line, see
 * Docs/acceptance.md. The rows: how the song folds, how
 * its bass repeats, how its treble repeats, and what the library says.
 */
const WEIGHTS = [
  ...[9.787, 2.172, 7.908, 1.113, -0.194, 1.693, 2.418, 0.031, -2.073, -3.111, 3.405],
  ...[-0.205, 0.302, -8.312, -3.091, -2.688, 4.16, 12.107],
  ...[0.716, 1.462, 3.365, -8.184, -0.006, 4.623, -1.114],
  ...[2.515, 1.5, 2.668],
];

/**
 * How much louder one side of the spectrum gets, frame by frame.
 * @param {Float32Array} mono samples
 * @param {number} fs sample rate
 * @param {number} hz where the band starts or ends
 * @param {1 | -1} side 1 keeps what lies under hz, -1 what lies over it
 * @returns {{rise: Float64Array, hop: number}} rise in amplitude per frame of hop samples
 */
function strikes(mono, fs, hz, side) {
  // Second-order filter, energy per frame
  const w = (2 * Math.PI * hz) / fs, al = Math.sin(w) / Math.SQRT2, c = Math.cos(w), a0 = 1 + al;
  const b1 = (side - c) / a0, b0 = (side * b1) / 2, a1 = (-2 * c) / a0, a2 = (1 - al) / a0;
  const hop = Math.round(HOP_S * fs), n = Math.floor(mono.length / hop), energy = new Float64Array(n);
  let x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (let i = 0; i < n * hop; i++) {
    const x = mono[i], y = b0 * x + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = x; y2 = y1; y1 = y; energy[Math.floor(i / hop)] += y * y;
  }
  // Loudness over two frames, and how much it rose
  const level = energy.map((e, i) => Math.sqrt(e + (energy[i + 1] ?? 0)));
  return { rise: level.map((v, i) => Math.max(0, v - (level[i - 2] ?? 0))), hop };
}

/**
 * Times at which a bass note (below 200 Hz) starts.
 * @param {Float32Array} mono samples
 * @param {number} fs sample rate
 * @returns {number[]} seconds, ascending
 */
export function bassOnsets(mono, fs) {
  const { rise, hop } = strikes(mono, fs, BASS_HZ, 1), n = rise.length;
  let top = 0; for (const r of rise) top = Math.max(top, r);
  // Keep local maxima only
  const out = [];
  for (let i = 0; i < n; i++) {
    if (rise[i] === 0 || rise[i] < RISE_MIN * top) continue;
    let peak = true;
    for (let j = Math.max(0, i - GAP_FRAMES); peak && j <= Math.min(n - 1, i + GAP_FRAMES); j++) if (rise[j] > rise[i] || (rise[j] === rise[i] && j < i)) peak = false;
    if (peak) out.push((i * hop) / fs);
  }
  return out;
}

/**
 * Best F-measure of a beat grid at this tempo against the onsets.
 * @param {number[]} onsets seconds, ascending
 * @param {number} tempo beats per minute
 * @param {number} length song length, seconds
 * @returns {{f: number, offset: number}} score, and first beat in seconds
 */
function fitGrid(onsets, tempo, length) {
  const period = 60 / tempo;
  let best = { f: 0, offset: 0 };
  for (let s = 0; s < PHASE_STEPS; s++) {
    const offset = (s / PHASE_STEPS) * period, grid = [];
    for (let i = 0; offset + i * period < length; i++) grid.push(offset + i * period);
    const { f } = fMeasure(grid, onsets, FIT_TOL_S);
    if (f > best.f) best = { f, offset };
  }
  // Centre the grid on the onsets it hit
  const errs = onsets.map((t) => t - best.offset - Math.round((t - best.offset) / period) * period).filter((e) => Math.abs(e) <= FIT_TOL_S).sort((a, b) => a - b);
  const offset = best.offset + (errs.length ? errs[errs.length >> 1] : 0);
  return { f: best.f, offset: ((offset % period) + period) % period };
}

/**
 * Keeps the library's tempo unless another one scores F >= 0.80 and beats it.
 * @param {{bpm: number, tempo: number, offset: number}} guess the library's answer
 * @param {Float32Array} mono samples
 * @param {number} fs sample rate
 * @returns {{bpm: number, tempo: number, offset: number}} guess itself, or a corrected one
 */
export function correctTempo(guess, mono, fs) {
  const onsets = bassOnsets(mono, fs), length = mono.length / fs;
  let best = guess, bestF = Math.max(F_TARGET, fitGrid(onsets, guess.tempo, length).f);
  for (const m of ODD_BARS) {
    // Halve tempo * M until it leaves the range
    for (let tempo = guess.tempo * m; tempo >= TEMPO_MIN; tempo /= 2) {
      if (tempo > TEMPO_MAX) continue;
      const { f, offset } = fitGrid(onsets, tempo, length);
      if (f > bestF) { bestF = f; best = { bpm: Math.round(tempo), tempo, offset }; }
    }
  }
  return best;
}

/**
 * Magnitudes of a curve's Fourier transform, read at any frequency.
 * @param {Float64Array} curve one value per frame
 * @param {number} dt seconds per frame
 * @returns {(hz: number) => number} 1 for a curve that beats perfectly at hz
 */
function spectrum(curve, dt) {
  // Zero padding to 2^17 frames or more puts neighbouring bins under 0.05 BPM apart
  let n = 1 << 17; while (n < curve.length) n *= 2;
  const re = new Float64Array(n), im = new Float64Array(n), total = curve.reduce((a, v) => a + v, 0), sum = total || 1, mean = total / curve.length;
  // Bit-reversed order, then the butterflies of a radix-2 FFT
  for (let i = 0, j = 0; i < n; i++) {
    if (i < curve.length) re[j] = curve[i] - mean;
    let bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
  }
  for (let size = 2; size <= n; size *= 2) {
    const half = size / 2, cs = new Float64Array(half), sn = new Float64Array(half);
    for (let k = 0; k < half; k++) { cs[k] = Math.cos((2 * Math.PI * k) / size); sn[k] = -Math.sin((2 * Math.PI * k) / size); }
    for (let at = 0; at < n; at += size) for (let k = 0; k < half; k++) {
      const a = at + k, b = a + half, x = re[b] * cs[k] - im[b] * sn[k], y = re[b] * sn[k] + im[b] * cs[k];
      re[b] = re[a] - x; im[b] = im[a] - y; re[a] += x; im[a] += y;
    }
  }
  return (hz) => { const at = hz * dt * n, k = Math.floor(at), f = at - k; return (Math.hypot(re[k], im[k]) * (1 - f) + Math.hypot(re[k + 1], im[k + 1]) * f) / sum; };
}

/**
 * Tempi worth a closer look: peaks of the harmonic sum, the library's answer, and simple ratios.
 * @param {((hz: number) => number)[]} spectra bass, treble, and both together
 * @param {number} guess the library's tempo, BPM
 * @returns {{tempo: number, peak: number}[]} peak is the harmonic sum there, 1 at its highest
 */
function tempi([bass, treble, both], guess) {
  const [low, high] = TEMPO_RANGE, sum = (bpm) => [1, 0.8, 0.3, 0.5].reduce((s, a, i) => s + a * (bass((bpm / 60) * (i + 1)) + TREBLE_WEIGHT * treble((bpm / 60) * (i + 1))), 0);
  const steps = Array.from({ length: (high - low) * 10 }, (_, i) => sum(low + i / 10)), top = Math.max(...steps);
  const peaks = steps.map((v, i) => [v, low + i / 10]).filter(([v], i) => i > 2 && i < steps.length - 3 && v >= Math.max(...steps.slice(i - 3, i + 4))).sort((a, b) => b[0] - a[0]).slice(0, 8).map((p) => p[1]);
  const first = [...peaks, guess, guess / 2], all = [...first, ...first.slice(0, 3).flatMap((t) => [2, 1 / 2, 3 / 2, 2 / 3, 4 / 3, 3 / 4].map((r) => t * r))], out = [], kept = [];
  for (const t of all) {
    if (t < low || t >= high || kept.some((u) => Math.abs(t / u - 1) <= 0.012)) continue;
    kept.push(t);
    // Sharpen to 0.05 %: each band may point to its own tempo, and the library keeps its own
    const near = Math.abs(t / guess - 1) <= 0.012 ? [guess] : [];
    for (const band of [both, bass, treble]) {
      let best = 0, at = t;
      for (let k = -16; k <= 16; k++) { const u = t * (1 + k * 0.0005), v = band(u / 60) + 0.8 * band(u / 30); if (v > best) { best = v; at = u; } }
      if (near.every((u) => Math.abs(at / u - 1) > 0.0015)) near.push(at);
    }
    out.push(...near.map((tempo) => ({ tempo, peak: sum(t) / top })));
  }
  return out;
}

/**
 * Mean strike at each phase of two beats.
 * @param {Float64Array} curve strikes per frame
 * @param {number} dt seconds per frame
 * @param {number} period seconds per beat
 * @returns {Float64Array} 2 * BEAT_STEPS values with a mean of 1
 */
function foldTwo(curve, dt, period) {
  const n = 2 * BEAT_STEPS, out = new Float64Array(n), reach = (STRIKE_S / period) * BEAT_STEPS;
  for (let i = 0; i < curve.length; i++) {
    const at = (((i + 0.5) * dt) / period) * BEAT_STEPS;
    for (let k = Math.ceil(at - reach); k <= at + reach; k++) out[k < 0 ? k + n : k % n] += curve[i] * (1 - Math.abs(at - k) / reach);
  }
  const mean = out.reduce((a, v) => a + v, 0) / n || 1;
  return out.map((v) => v / mean);
}

/**
 * How alike a curve is to itself some seconds later, 1 for a perfect repeat.
 * @param {Float64Array} curve strikes per frame, with a mean of 1
 * @param {number} frames how much later, in frames, whole or not
 * @returns {number} normalized autocorrelation
 */
function repeats(curve, frames) {
  const k = Math.floor(frames), f = frames - k, n = curve.length - k - 1;
  let sum = 0, power = 0;
  for (let i = 0; i < n; i++) { const a = curve[i] - 1, b = curve[i + k] * (1 - f) + curve[i + k + 1] * f - 1; sum += a * b; power += a * a; }
  return power ? sum / power : 0;
}

/**
 * Every tempo worth ranking, with its first beat and its measurements.
 * @param {{tempo: number}} guess the library's answer
 * @param {Float32Array} mono samples
 * @param {number} fs sample rate
 * @returns {{tempo: number, offset: number, x: number[]}[]} offset is the first beat, seconds
 */
export function beatChoices(guess, mono, fs) {
  // Strikes of each band, the loudest 2 % cut to one height so a few hits do not decide
  const bands = [[BASS_HZ, 1], [TREBLE_HZ, -1]].map(([hz, side]) => {
    const { rise } = strikes(mono, fs, hz, side), up = rise.filter((v) => v > 0).sort(), top = up[Math.floor(0.98 * (up.length - 1))] ?? 0;
    const cut = rise.map((v) => Math.min(v, top)), mean = cut.reduce((a, v) => a + v, 0) / cut.length || 1;
    return cut.map((v) => v / mean);
  });
  if (bands.every((c) => c.every((v) => v === 0))) return [];
  const dt = Math.round(HOP_S * fs) / fs, both = bands[0].map((v, i) => v + TREBLE_WEIGHT * bands[1][i]), log = (a, b) => Math.log((a + 0.15) / (b + 0.15));
  return tempi([...bands, both].map((c) => spectrum(c, dt)), guess.tempo).map(({ tempo, peak }) => {
    const period = 60 / tempo, folds = bands.map((c) => foldTwo(c, dt, period)), tops = folds.map((f) => Math.max(...f) || 1);
    // The first beat is where bass and treble strike hardest together
    const one = Array.from({ length: BEAT_STEPS }, (_, k) => [k, k + BEAT_STEPS].reduce((s, i) => s + folds[0][i] / tops[0] + (TREBLE_WEIGHT * folds[1][i]) / tops[1], 0)), k = one.indexOf(Math.max(...one)), first = (k / BEAT_STEPS) * period;
    // On the beat, halfway between beats, and how much one beat differs from the next
    const [bass, treble] = folds.map((f) => { const at = (d) => f[(k + d) % (2 * BEAT_STEPS)]; return { on: (at(0) + at(BEAT_STEPS)) / 2, half: (at(BEAT_STEPS / 2) + at((3 * BEAT_STEPS) / 2)) / 2, turn: log(at(0), at(BEAT_STEPS)) }; });
    const strike = (i) => folds[0][i] + TREBLE_WEIGHT * folds[1][i], pair = [strike(k), strike(k + BEAT_STEPS)], octave = Math.log2(tempo / 105);
    // How the song repeats after parts of a beat and after whole beats, in each band
    const alike = bands.flatMap((c) => LAGS.map((lag) => repeats(c, (lag * period) / dt)));
    // A song that starts on a beat may come out a few ms early, before its own start: that beat is 0
    return { tempo, offset: period - first < 1.5 * HOP_S ? 0 : first, x: [peak, log(bass.on, 1), log(treble.on, 1), log(bass.half, bass.on), log(treble.half, treble.on), Math.abs(bass.turn), Math.abs(treble.turn), -bass.turn * treble.turn, octave, octave * octave, log(Math.min(...pair), Math.max(...pair)), ...alike, ...GUESSES.map((r) => Number(Math.abs(tempo / (guess.tempo * r) - 1) < 0.006))] };
  });
}

/**
 * The tempo and first beat that rank highest.
 * @param {{bpm: number, tempo: number, offset: number}} guess the library's answer
 * @param {Float32Array} mono samples
 * @param {number} fs sample rate
 * @returns {{bpm: number, tempo: number, offset: number}} guess itself when nothing strikes
 */
export function pickBeat(guess, mono, fs) {
  const score = ({ x }) => x.reduce((s, v, i) => s + v * WEIGHTS[i], 0);
  const best = beatChoices(guess, mono, fs).reduce((a, b) => (a && score(a) >= score(b) ? a : b), null);
  return best ? { bpm: Math.round(best.tempo), tempo: best.tempo, offset: best.offset } : guess;
}
