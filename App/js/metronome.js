/**
 * @file metronome.js
 * @brief The built-in songs: one click track per Meter, so UC1 runs with no Source file.
 *
 * The Beat map is exact by construction: each tempo gives a whole number of samples per beat,
 * so no detector and no network are involved. The Downbeat clicks highest and loudest; the
 * first beat of every other group, the Dance's strong beats (docs/scenes.md), comes next.
 */

import { SAMPLE_RATE } from './spz.js';
import { beatGrid } from './convert.js';

const MEASURES = 16;
const CLICK_S = 0.04;   // length of one click
const DECAY_S = 0.008;  // time constant of its fade

// Pitch and amplitude (1 = full scale) of the three kinds of beat
const DOWN = { hz: 1500, peak: 0.7 };
const HEAD = { hz: 1250, peak: 0.55 };
const BEAT = { hz: 1000, peak: 0.4 };

/** The built-in songs, one per Meter; the groups of a bar add up to its Meter. */
export const BUILT_IN = Object.freeze([
  { meter: 2, groups: [2], tempo: 100, name: 'Nhịp 2/4 · Vô Tư' },
  { meter: 3, groups: [3], tempo: 90, name: 'Nhịp 3/4 · Du Dương' },
  { meter: 4, groups: [2, 2], tempo: 120, name: 'Nhịp 4/4 · Hào Hứng' },
  { meter: 5, groups: [3, 2], tempo: 108, name: 'Nhịp 5/4 · 3 + 2' },
  { meter: 6, groups: [3, 3], tempo: 150, name: 'Nhịp 6/8 · 3 + 3' },
  { meter: 7, groups: [2, 2, 3], tempo: 168, name: 'Nhịp 7/8 · 2 + 2 + 3' },
].map(Object.freeze));

/**
 * Writes one click, a fading sine, into the PCM.
 * @param {Int16Array} pcm song being built
 * @param {number} at first sample of the click
 * @param {{hz: number, peak: number}} kind pitch and amplitude
 */
function click(pcm, at, { hz, peak }) {
  const n = Math.min(Math.round(CLICK_S * SAMPLE_RATE), pcm.length - at);
  for (let i = 0; i < n; i++) {
    const t = i / SAMPLE_RATE;
    pcm[at + i] = Math.round(32767 * peak * Math.exp(-t / DECAY_S) * Math.sin(2 * Math.PI * hz * t));
  }
}

/**
 * Builds one built-in song in the App's Song shape, ready to show, Play or save.
 * @param {{meter: number, groups: number[], tempo: number, name: string}} spec one of BUILT_IN
 * @returns {object} Song: {name, sampleRate, pcm, marks, tempo, auto, meter, firstDownbeat, choice}
 */
export function metronomeSong({ meter, groups, tempo, name }) {
  const beats = MEASURES * meter;
  const total = beats * Math.round((60 / tempo) * SAMPLE_RATE);
  // The same grid rule as a detected song: one mark per beat and a closing one at the end
  const marks = beatGrid(tempo, 0, total);
  const pcm = new Int16Array(total);
  // Where each group starts inside the bar; beat 0 starts the first
  const heads = new Set(groups.map((_, g) => groups.slice(0, g).reduce((a, b) => a + b, 0)));
  for (let i = 0; i < beats; i++) {
    const at = i % meter;
    click(pcm, marks[i], at === 0 ? DOWN : heads.has(at) ? HEAD : BEAT);
  }
  // The Meter is known, so it stands as the estimate and "Tự động" keeps it
  const auto = { meter, firstDownbeat: 0 };
  return { name, sampleRate: SAMPLE_RATE, pcm, marks, tempo, auto, meter, firstDownbeat: 0, choice: 'auto' };
}
