/**
 * @file convert.js
 * @brief Convert: one Source file into the parts of one Spectrumz file (ADR 0002).
 *
 * Libraries first (ADR 0005): the Web Audio API decodes and resamples, and
 * web-audio-beat-detector (MIT) finds tempo and first beat, which tempo.js checks for bars
 * of 3, 5 or 7 beats and for slow songs and bass notes between the beats. This file only glues them and lays
 * the Beat marks on a grid.
 */

import { SAMPLE_RATE } from './spz.js';
import { correctTempo, pickBeat } from './tempo.js';
import { estimateMeter } from './meter.js';

/** Pinned so a library update never changes a Beat map silently. */
const DETECTOR_URL = 'https://cdn.jsdelivr.net/npm/web-audio-beat-detector@8.2.39/+esm';

/**
 * Decodes any format Chrome reads and resamples to 22,050 Hz mono.
 * @param {ArrayBuffer} data Source file bytes
 * @returns {Promise<Float32Array>} mono samples in [-1, 1]
 */
export async function decodeMono(data) {
  // decodeAudioData resamples to its context's rate with Chrome's own resampler
  const ctx = new OfflineAudioContext(1, 1, SAMPLE_RATE), buf = await ctx.decodeAudioData(data), ch = buf.numberOfChannels, mono = new Float32Array(buf.length);
  // Downmix: the plain average of all channels
  for (let c = 0; c < ch; c++) { const d = buf.getChannelData(c); for (let i = 0; i < d.length; i++) mono[i] += d[i] / ch; }
  return mono;
}

/**
 * Float samples to signed 16-bit, clipped.
 * @param {Float32Array} mono samples in [-1, 1]
 * @returns {Int16Array}
 */
export function toS16(mono) {
  const out = new Int16Array(mono.length);
  // Scale, round, and clip what overshoots full scale
  for (let i = 0; i < mono.length; i++) { const v = Math.round(mono[i] * 32767); out[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
  return out;
}

/**
 * The way back from toS16. A plain loop: Float32Array.from with a callback took 3.7 s for a
 * ten-minute song, on the page's own thread; this takes under 0.1 s.
 * @param {Int16Array} pcm samples
 * @returns {Float32Array} the same samples, 1 = full scale
 */
export function toFloat(pcm) {
  const out = new Float32Array(pcm.length);
  for (let i = 0; i < pcm.length; i++) out[i] = pcm[i] / 32768;
  return out;
}

/**
 * Wraps mono samples in an AudioBuffer for Web Audio consumers.
 * @param {Float32Array} mono samples
 * @param {number} [rate] their sample rate
 * @returns {AudioBuffer}
 */
function asBuffer(mono, rate = SAMPLE_RATE) {
  const buf = new AudioBuffer({ length: mono.length, numberOfChannels: 1, sampleRate: rate });
  buf.copyToChannel(mono, 0); return buf;
}

/**
 * Tempo and first beat from web-audio-beat-detector's guess(), corrected by tempo.js.
 * @param {Float32Array} mono 22,050 Hz samples
 * @param {(buf: AudioBuffer) => Promise<object>} [guess] stands in for the library in tests
 * @returns {Promise<{bpm: number, tempo: number, offset: number}>} bpm rounded, tempo exact, offset in s
 */
export async function detectTempo(mono, guess) {
  // Loaded on first use, so the rest of the App works offline
  guess ??= (await import(DETECTOR_URL)).guess;
  // The library skips sampleRate/4 - 1 samples after each peak; at 22,050 Hz that is not an
  // integer, so every later read lands between samples and it finds a single peak. Analyse a
  // 44,100 Hz copy instead (each sample twice; its 240 Hz low-pass removes the images), scaled
  // to full scale because it ignores songs whose filtered peak stays under 0.25.
  let peak = 0; for (let i = 0; i < mono.length; i++) peak = Math.max(peak, Math.abs(mono[i]));
  if (peak === 0) throw new Error('bài toàn im lặng');
  const copy = new Float32Array(mono.length * 2); for (let i = 0; i < mono.length; i++) copy[2 * i] = copy[2 * i + 1] = mono[i] / peak;
  try {
    const r = await guess(asBuffer(copy, 2 * SAMPLE_RATE));
    // Fix the tempo if the library timed bars instead of beats, then listen to the whole spectrum
    return pickBeat(correctTempo({ bpm: r.bpm, tempo: r.tempo ?? r.bpm, offset: r.offset }, mono, SAMPLE_RATE), mono, SAMPLE_RATE);
  } catch (e) {
    // The library's own wording means it saw no regular peaks
    if (/detectable beats/.test(e.message)) throw new Error('không tìm thấy nhịp đều (bài cần trống hoặc bass rõ)');
    throw e;
  }
}

/**
 * Lays Beat marks on a constant-tempo grid, closed by one mark at or past the song's end.
 * @param {number} tempo beats per minute, unrounded
 * @param {number} offset first beat, seconds
 * @param {number} total song length in samples
 * @param {number} [fs] sample rate
 * @returns {Uint32Array} ascending sample indices; only the last one is >= total
 */
export function beatGrid(tempo, offset, total, fs = SAMPLE_RATE) {
  const period = (60 / tempo) * fs;
  // Start at the earliest beat on the grid, even before the detector's offset
  const first = offset * fs - Math.floor((offset * fs) / period) * period;
  const marks = [];
  // Round each mark from its own time, so rounding never adds up along the song
  for (let i = 0; ; i++) { const m = Math.round(first + i * period); marks.push(m); if (m >= total) break; }
  return Uint32Array.from(marks);
}

/**
 * Bass energy at each Beat mark: mean square below 200 Hz over 10 ms before to 60 ms after.
 * @param {Float32Array} mono samples
 * @param {Uint32Array} marks Beat marks
 * @returns {Promise<Float32Array>} one accent per mark
 */
export async function bassAccents(mono, marks) {
  // Low-pass the whole song once with a Web Audio biquad
  const ctx = new OfflineAudioContext(1, mono.length, SAMPLE_RATE);
  const src = new AudioBufferSourceNode(ctx, { buffer: asBuffer(mono) });
  const lp = new BiquadFilterNode(ctx, { type: 'lowpass', frequency: 200, Q: Math.SQRT1_2 });
  src.connect(lp).connect(ctx.destination);
  src.start();
  const bass = (await ctx.startRendering()).getChannelData(0);
  // Mean square in a short window around each mark
  const pre = Math.round(0.01 * SAMPLE_RATE), post = Math.round(0.06 * SAMPLE_RATE), out = new Float32Array(marks.length);
  marks.forEach((m, i) => {
    const a = Math.max(0, m - pre), b = Math.min(bass.length, m + post); let e = 0;
    for (let j = a; j < b; j++) e += bass[j] * bass[j];
    out[i] = b > a ? e / (b - a) : 0;
  });
  return out;
}

/**
 * The whole beat analysis of a song: tempo, Beat marks, Meter and first Downbeat.
 * @param {Float32Array} mono 22,050 Hz samples
 * @returns {Promise<{tempo: number, marks: Uint32Array, meter: number, firstDownbeat: number}>}
 */
export async function findBeats(mono) {
  const { tempo, offset } = await detectTempo(mono), marks = beatGrid(tempo, offset, mono.length);
  // The closing mark lies past the music, so it has no accent
  const accents = await bassAccents(mono, marks);
  return { tempo, marks, ...estimateMeter(accents.subarray(0, marks.length - 1)) };
}

/**
 * Tempo from the marks alone (median gap), for Spectrumz files loaded as they are.
 * @param {Uint32Array} marks Beat marks
 * @param {number} fs sample rate
 * @returns {number} beats per minute, or 0 with fewer than two marks
 */
export function tempoOfMarks(marks, fs) {
  if (marks.length < 2) return 0;
  // The median gap ignores a few odd beats
  const gaps = Array.from(marks.subarray(1), (m, i) => m - marks[i]).sort((a, b) => a - b);
  return (60 * fs) / gaps[gaps.length >> 1];
}
