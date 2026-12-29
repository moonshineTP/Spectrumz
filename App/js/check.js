/**
 * @file check.js
 * @brief Beat tracking score: F-measure of Beat marks against a reference within ±70 ms.
 *
 * The Dam Dam v1.7 success table asks F >= 0.80 on the first three rungs of its test
 * ladder, and ADR 0002 moves that grading onto the App's analysis.
 */

export const TOLERANCE_S = 0.07; // ±70 ms window of the v1.7 criterion "Bám nhịp"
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
 * @returns {{f: number, precision: number, recall: number, hits: number}}
 */
export function fMeasure(est, ref, tol = TOLERANCE_S) {
  // Empty on either side scores zero
  if (!est.length || !ref.length) return { f: 0, precision: 0, recall: 0, hits: 0 };
  // Two pointers: on a line with one window width, greedy pairing is a maximum matching
  let i = 0, j = 0, hits = 0;
  while (i < est.length && j < ref.length) {
    const d = est[i] - ref[j];
    if (Math.abs(d) <= tol) { hits++; i++; j++; }
    else if (d < 0) i++;
    else j++;
  }
  const precision = hits / est.length, recall = hits / ref.length;
  const f = hits ? (2 * precision * recall) / (precision + recall) : 0;
  return { f, precision, recall, hits };
}
