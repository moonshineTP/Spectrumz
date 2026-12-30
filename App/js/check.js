/**
 * @file check.js
 * @brief Beat tracking score: F-measure of Beat marks against a reference within ±70 ms.
 *
 * Success criterion N1 asks for F >= 0.80 within ±70 ms on the App's Beat map; ADR 0002
 * puts that grading on the App's analysis.
 */

export const TOLERANCE_S = 0.07; // ±70 ms window for beat-tracking F-measure (N1)
export const F_TARGET = 0.8;     // pass mark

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
  const samples = nums.length > 0 && nums.every(Number.isInteger) && Math.max(...nums) > 10000;
  const times = nums.map((v) => (samples ? v / fs : v)).sort((a, b) => a - b);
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
  const precision = hits / est.length, recall = hits / ref.length;
  const f = hits ? (2 * precision * recall) / (precision + recall) : 0;
  return { f, precision, recall, hits, worst };
}

/**
 * Says why a file cannot serve as the reference of a Beat map.
 * @param {string} text file contents
 * @param {Uint32Array} marks the song's Beat marks, sample indices, closing mark included
 * @param {number} fs sample rate
 * @returns {string | null} the reason to show, or null when the file can be scored
 */
export function refuseReference(text, marks, fs) {
  const { times, unit } = parseBeats(text, fs);
  // A lone number is not a beat file
  if (times.length < 2) return 'Không đọc được mốc phách nào trong file này. Mỗi dòng cần một con số.';
  // The App's own export holds these marks to the sample, so scoring it proves nothing
  const own = unit === 'mẫu' && times.length >= marks.length - 1
    && times.every((t, i) => Math.abs(t * fs - marks[i]) <= 1);
  return own ? 'Đây là Beat map do chính App xuất ra, không dùng làm đáp án được. Cần mốc phách do người đánh dấu.' : null;
}

/** Truth of the level 1 samples: in a repo checkout, else on GitHub (Pages ships App/ only). */
export const TRUTH_DIRS = [
  '../Samples/L1-metronome/truth/',
  'https://raw.githubusercontent.com/moonshineTP/Spectrumz/main/Samples/L1-metronome/truth/',
];

/**
 * Where the reference of a song may be found, from its file name.
 * @param {string} name file name of the song
 * @returns {string[]} URLs to try in order; empty unless the name is a level 1 sample's
 */
export function truthUrls(name) {
  const m = /^(metro-\d-\d-\d+bpm)\.\w+$/.exec(name);
  return m ? TRUTH_DIRS.map((dir) => `${dir}${m[1]}.beats`) : [];
}
