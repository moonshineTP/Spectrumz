/**
 * @file tempo.js
 * @brief Corrects the library's tempo in bars of 3, 5 or 7 beats, and its first beat in any bar.
 *
 * The library may time bars instead of beats, then double that rate into 90 to 180 BPM.
 * Doubling misses the beat when a bar has M = 3, 5 or 7: the true tempo is then
 * tempo * M / 2^k. We try those few values against the bass onsets.
 *
 * The library hears under 240 Hz only, so a bass line that plays between the beats pulls its
 * first beat there. The snare and the rest of the drums still mark the beat above that range.
 */

import { fMeasure, F_TARGET } from './check.js';

/** Tempo range of the library, BPM. */
export const TEMPO_RANGE = [90, 180];
const [TEMPO_MIN, TEMPO_MAX] = TEMPO_RANGE;

const ODD_BARS = [3, 5, 7], FIT_TOL_S = 0.035, PHASE_STEPS = 50, HOP_S = 0.01, GAP_FRAMES = 8, RISE_MIN = 0.1;
const BASS_HZ = 200, TREBLE_HZ = 500;
// Chosen on planted drums under half of the test voices (App/tests/bench.html), then left alone
const TREBLE_WEIGHT = 1.5, STRIKE_S = 0.03, BEAT_STEPS = 48;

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
 * Moves the first beat to where bass and treble strike hardest together, over the whole song.
 * @param {{bpm: number, tempo: number, offset: number}} beat a right tempo, and any first beat
 * @param {Float32Array} mono samples
 * @param {number} fs sample rate
 * @returns {{bpm: number, tempo: number, offset: number}} the same tempo, first beat in seconds
 */
export function findPhase(beat, mono, fs) {
  const period = 60 / beat.tempo, reach = STRIKE_S / period;
  // Fold the song over one beat: the strength of the strikes near each phase, 1 at the strongest
  const fold = ({ rise, hop }) => {
    const sum = new Float64Array(BEAT_STEPS);
    rise.forEach((r, i) => {
      const phase = ((i + 0.5) * hop) / fs / period - beat.offset / period;
      for (let k = Math.ceil((phase - reach) * BEAT_STEPS); k <= (phase + reach) * BEAT_STEPS; k++) {
        sum[((k % BEAT_STEPS) + BEAT_STEPS) % BEAT_STEPS] += r * (1 - Math.abs(phase - k / BEAT_STEPS) / reach);
      }
    });
    const top = Math.max(...sum) || 1;
    return sum.map((v) => v / top);
  };
  const bass = fold(strikes(mono, fs, BASS_HZ, 1)), treble = fold(strikes(mono, fs, TREBLE_HZ, -1));
  const score = bass.map((v, k) => v + TREBLE_WEIGHT * treble[k]), offset = beat.offset + (score.indexOf(Math.max(...score)) / BEAT_STEPS) * period;
  const first = offset - Math.floor(offset / period) * period;
  // A song that starts on a beat may come out a few ms early, before its own start: that beat is 0
  return { ...beat, offset: period - first < 1.5 * HOP_S ? 0 : first };
}
