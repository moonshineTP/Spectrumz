/**
 * @file tempo.js
 * @brief Corrects the library's tempo in bars of 3, 5 or 7 beats.
 *
 * The library may time bars instead of beats, then double that rate into 90 to 180 BPM.
 * Doubling misses the beat when a bar has M = 3, 5 or 7: the true tempo is then
 * tempo * M / 2^k. We try those few values against the bass onsets.
 */

import { fMeasure, F_TARGET } from './check.js';

/** Tempo range of the library, BPM. */
export const TEMPO_MIN = 90, TEMPO_MAX = 180;

const ODD_BARS = [3, 5, 7];  // beats per bar that doubling misses
const FIT_TOL_S = 0.035;     // half of N1's window: fewer lucky hits
const PHASE_STEPS = 50;      // phases tried per beat
const HOP_S = 0.01;          // one frame
const GAP_FRAMES = 8;        // one onset per ±80 ms
const RISE_MIN = 0.1;        // ignore rises under 10 % of the largest

/**
 * Times at which a bass note (below 200 Hz) starts.
 * @param {Float32Array} mono samples
 * @param {number} fs sample rate
 * @returns {number[]} seconds, ascending
 */
export function bassOnsets(mono, fs) {
  // 200 Hz low-pass, energy per frame
  const w = (2 * Math.PI * 200) / fs, al = Math.sin(w) / Math.SQRT2, c = Math.cos(w), a0 = 1 + al;
  const b0 = (1 - c) / 2 / a0, b1 = (1 - c) / a0, a1 = (-2 * c) / a0, a2 = (1 - al) / a0;
  const hop = Math.round(HOP_S * fs), n = Math.floor(mono.length / hop);
  const energy = new Float64Array(n);
  let x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  for (let i = 0; i < n * hop; i++) {
    const x = mono[i], y = b0 * x + b1 * x1 + b0 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = x; y2 = y1; y1 = y;
    energy[Math.floor(i / hop)] += y * y;
  }
  // Loudness over two frames, and how much it rose
  const level = energy.map((e, i) => Math.sqrt(e + (energy[i + 1] ?? 0)));
  const rise = level.map((v, i) => Math.max(0, v - (level[i - 2] ?? 0)));
  let top = 0;
  for (const r of rise) top = Math.max(top, r);
  // Keep local maxima only
  const out = [];
  for (let i = 0; i < n; i++) {
    if (rise[i] === 0 || rise[i] < RISE_MIN * top) continue;
    let peak = true;
    for (let j = Math.max(0, i - GAP_FRAMES); peak && j <= Math.min(n - 1, i + GAP_FRAMES); j++) {
      if (rise[j] > rise[i] || (rise[j] === rise[i] && j < i)) peak = false;
    }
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
export function fitGrid(onsets, tempo, length) {
  const period = 60 / tempo;
  let best = { f: 0, offset: 0 };
  for (let s = 0; s < PHASE_STEPS; s++) {
    const offset = (s / PHASE_STEPS) * period;
    const grid = [];
    for (let i = 0; offset + i * period < length; i++) grid.push(offset + i * period);
    const { f } = fMeasure(grid, onsets, FIT_TOL_S);
    if (f > best.f) best = { f, offset };
  }
  // Centre the grid on the onsets it hit
  const errs = onsets.map((t) => t - best.offset - Math.round((t - best.offset) / period) * period)
    .filter((e) => Math.abs(e) <= FIT_TOL_S).sort((a, b) => a - b);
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
