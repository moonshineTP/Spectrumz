/**
 * @file check.js
 * @brief Beat tracking score: F-measure of Beat marks against a reference within ±70 ms.
 *
 * Success criterion N1 asks for F >= 0.80 within ±70 ms on the App's Beat map; ADR 0002
 * puts that grading on the App's analysis. A song without known beats gets no such score.
 * It is analysed again after changes whose effect on the beats is known (retakes), and two
 * answers that disagree enough prove that at least one of them fails N1.
 */

export const TOLERANCE_S = 0.07; // ±70 ms window for beat-tracking F-measure (N1)
export const F_TARGET = 0.8;     // pass mark

/**
 * Least F-measure, within twice the window, between two answers that both pass N1. An answer
 * with F against the unknown truth R hits at least F / 2 * (E + R) of its beats, for E beats of
 * its own, so E >= F / (2 - F) * R. Two answers then share at least h1 + h2 - R true beats, each
 * a pair within twice the window. The worst case is F - (1 - F) * (2 - F) / F = 0.5.
 */
export const AGREE_MIN = F_TARGET - ((1 - F_TARGET) * (2 - F_TARGET)) / F_TARGET;

export const TEMPO_TOL = 0.01;   // a tempo 1 % off walks the grid off the beat within a minute

/** What a retake keeps, in shares of the song's length, and how much faster it plays. */
const RETAKES = [{ from: 0, to: 2 / 3, speed: 0.94 }, { from: 1 / 3, to: 1, speed: 1.06 }, { from: 1 / 6, to: 5 / 6, speed: 1 }];

/**
 * The retakes of a song: changes that must move its beats by a known amount, whatever the music is.
 * @param {number} tempo the song's tempo, BPM
 * @param {number[]} range lowest and highest tempo the detector can answer; a speed that would
 *        leave it turns the other way, because out there a wrong answer proves nothing
 * @returns {{from: number, to: number, speed: number}[]}
 */
export const retakesOf = (tempo, [low, high]) => RETAKES.map((c) => (tempo * c.speed < low || tempo * c.speed > high ? { ...c, speed: 1 / c.speed } : c));

/**
 * Reads a reference beat file: one number per line (or space separated), seconds or
 * sample indices. Integers above 10,000 are taken as sample indices.
 * @param {string} text file contents
 * @param {number} fs sample rate of the song
 * @returns {{times: number[], unit: 'giây' | 'mẫu'}} beat times in seconds, ascending
 */
export function parseBeats(text, fs) {
  // Take the first number on each line; annotation files often add a second column
  const nums = text.split(/\r?\n/).map((l) => parseFloat(l.trim().split(/[\s,;]+/)[0])).filter(Number.isFinite);
  // Large integers can only be sample indices
  const samples = nums.length > 0 && nums.every(Number.isInteger) && Math.max(...nums) > 10000, times = nums.map((v) => (samples ? v / fs : v)).sort((a, b) => a - b);
  return { times, unit: samples ? 'mẫu' : 'giây' };
}

/**
 * F-measure with one-to-one matching inside the tolerance window.
 * @param {number[]} est estimated beat times, ascending, seconds
 * @param {number[]} ref reference beat times, ascending, seconds
 * @param {number} [tol] half window, seconds
 * @returns {{f: number, precision: number, recall: number, hits: number, worst: number}} worst is
 *          the largest distance between a hit and its reference beat, seconds
 */
export function fMeasure(est, ref, tol = TOLERANCE_S) {
  // Empty on either side scores zero
  if (!est.length || !ref.length) return { f: 0, precision: 0, recall: 0, hits: 0, worst: 0 };
  // Two pointers: on a line with one window width, greedy pairing is a maximum matching
  let i = 0, j = 0, hits = 0, worst = 0;
  while (i < est.length && j < ref.length) {
    const d = est[i] - ref[j];
    if (Math.abs(d) <= tol) { hits++; worst = Math.max(worst, Math.abs(d)); i++; j++; }
    else if (d < 0) i++;
    else j++;
  }
  const precision = hits / est.length, recall = hits / ref.length, f = hits ? (2 * precision * recall) / (precision + recall) : 0;
  return { f, precision, recall, hits, worst };
}

/**
 * One retake of a song.
 * @param {Float32Array} mono the song
 * @param {{from: number, to: number, speed: number}} change one of retakesOf
 * @returns {Float32Array} the kept part, resampled between neighbouring samples
 */
export function retake(mono, { from, to, speed }) {
  const start = Math.round(from * mono.length), out = new Float32Array(Math.floor((Math.round(to * mono.length) - start) / speed));
  for (let i = 0; i < out.length; i++) {
    const at = start + i * speed, k = Math.floor(at);
    out[i] = mono[k] + ((mono[k + 1] ?? 0) - mono[k]) * (at - k);
  }
  return out;
}

/**
 * Compares the answer for a retake with the answer for the song itself.
 * @param {{tempo: number, meter: number, times: number[]}} own BPM, beats per bar, beats in seconds
 * @param {{tempo: number, meter: number, times: number[]}} again the same three for the retake, in
 *        its own time; no times when it found no beat
 * @param {{from: number, to: number, speed: number}} change the retake
 * @param {number} length song length, seconds
 * @returns {{times: number[], tempo: number, meter: number, f: number, proof: boolean, same: boolean}}
 *          the retake's answer in song time; f, the F-measure of the two over the part both cover;
 *          proof, one of the two surely fails N1; same, beats, tempo and Meter all came back
 */
export function compare(own, again, { from, to, speed }, length) {
  const times = again.times.map((t) => from * length + t * speed), tempo = again.tempo / speed, { meter } = again;
  // A beat near a cut may fall on either side of it, so 70 ms at each end stay out
  const inside = (t) => t > from * length + TOLERANCE_S && t < to * length - TOLERANCE_S;
  // ±70 ms in the retake is ±70 ms * speed in the song
  const { f } = fMeasure(times.filter(inside), own.times.filter(inside), TOLERANCE_S * (1 + speed)), proof = f < AGREE_MIN;
  // Above 107 BPM the double window spans half a beat, so beats alone would let a wrong tempo pass
  return { times, tempo, meter, f, proof, same: !proof && Math.abs(tempo / own.tempo - 1) <= TEMPO_TOL && meter === own.meter };
}

/** Truth of the level 1 samples: in a repo checkout, else on GitHub (Pages ships App/ only). */
export const TRUTH_DIRS = ['../Samples/L1-metronome/truth/', 'https://raw.githubusercontent.com/moonshineTP/Spectrumz/main/Samples/L1-metronome/truth/'];

/**
 * Where the reference of a song may be found, from its file name.
 * @param {string} name file name of the song
 * @returns {string[]} URLs to try in order; empty unless the name is a level 1 sample's
 */
export function truthUrls(name) {
  const m = /^(metro-\d-\d-\d+bpm)\.\w+$/.exec(name);
  return m ? TRUTH_DIRS.map((dir) => `${dir}${m[1]}.beats`) : [];
}
