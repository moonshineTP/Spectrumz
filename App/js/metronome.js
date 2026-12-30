/**
 * @file metronome.js
 * @brief The built-in songs: one click track per Meter, so UC1 runs with no Source file.
 *
 * The Beat map is exact by construction: each tempo gives a whole number of samples per beat,
 * so Play needs no detector and no network. The Downbeat clicks highest and loudest; the
 * first beat of every other group, the Dance's strong beats (docs/scenes.md), comes next.
 * A kick under each click carries the same three loudnesses in the bass, where the beat
 * detector and the Meter estimate listen, so Kiểm bám nhịp can score them against the truth.
 */

import { SAMPLE_RATE } from './spz.js';
import { beatGrid } from './convert.js';

const MEASURES = 16;
const CLICK_S = 0.04;   // length of one click
const DECAY_S = 0.008;  // time constant of its fade

const KICK_S = 0.12;          // length of one kick: over by 357 ms, the shortest beat (168 BPM)
const KICK_RISE_S = 0.012;    // a slow rise, so right after the mark the click alone sets the loudness
const KICK_DECAY_S = 0.035;   // time constant of its fade
const KICK_END_S = 0.015;     // a last fade to exact silence, with no step
const KICK_FROM_HZ = 150, KICK_TO_HZ = 60; // its pitch falls between these, under the library's 240 Hz

// Pitch and amplitude (1 = full scale) of the three kinds of beat, click and kick
const DOWN = { hz: 1500, peak: 0.7, kick: 0.3 };
const HEAD = { hz: 1250, peak: 0.55, kick: 0.2 };
const BEAT = { hz: 1000, peak: 0.4, kick: 0.12 };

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
 * Adds one sound into the PCM, clipped to 16 bits.
 * @param {Int16Array} pcm song being built
 * @param {number} at first sample
 * @param {number} seconds length
 * @param {(t: number) => number} wave value at t seconds, 1 = full scale
 */
function mix(pcm, at, seconds, wave) {
  const n = Math.min(Math.round(seconds * SAMPLE_RATE), pcm.length - at);
  for (let i = 0; i < n; i++) pcm[at + i] = Math.max(-32768, Math.min(32767, pcm[at + i] + Math.round(32767 * wave(i / SAMPLE_RATE))));
}

/**
 * The click: a fading sine at the beat kind's pitch.
 * @param {{hz: number, peak: number}} kind pitch and amplitude
 * @returns {(t: number) => number} its wave
 */
const click = ({ hz, peak }) => (t) => peak * Math.exp(-t / DECAY_S) * Math.sin(2 * Math.PI * hz * t);

/**
 * The kick: a sine falling from 150 to 60 Hz, rising for 12 ms and fading to silence at 120 ms.
 * @param {{kick: number}} kind amplitude
 * @returns {(t: number) => number} its wave
 */
function kick({ kick: peak }) {
  // Exponential fall of pitch: the phase is the integral of f0 (f1 / f0)^(t / T)
  const k = Math.log(KICK_TO_HZ / KICK_FROM_HZ) / KICK_S;
  return (t) => {
    const phase = ((2 * Math.PI * KICK_FROM_HZ) / k) * (Math.exp(k * t) - 1);
    // Rise, fade, then a cosine to zero over the last 15 ms
    const rise = Math.min(1, t / KICK_RISE_S), fade = Math.exp(-Math.max(0, t - KICK_RISE_S) / KICK_DECAY_S);
    const end = t < KICK_S - KICK_END_S ? 1 : 0.5 + 0.5 * Math.cos((Math.PI * (t - (KICK_S - KICK_END_S))) / KICK_END_S);
    return peak * rise * fade * end * Math.sin(phase);
  };
}

/**
 * Builds one built-in song in the App's Song shape, ready to show, Play or save.
 * @param {{meter: number, groups: number[], tempo: number, name: string}} spec one of BUILT_IN
 * @returns {object} Song: {name, sampleRate, pcm, marks, tempo, meter, firstDownbeat}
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
    const at = i % meter, kind = at === 0 ? DOWN : heads.has(at) ? HEAD : BEAT;
    mix(pcm, marks[i], KICK_S, kick(kind));
    mix(pcm, marks[i], CLICK_S, click(kind));
  }
  // The Beat map and the Meter are known exactly: Play needs no estimate
  return { name, sampleRate: SAMPLE_RATE, pcm, marks, tempo, meter, firstDownbeat: 0 };
}
