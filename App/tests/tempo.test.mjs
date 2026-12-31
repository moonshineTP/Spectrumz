/**
 * @file tempo.test.mjs
 * @brief Unit tests of tempo.js. Each guess is what the library answered in Chrome.
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { bassOnsets, correctTempo, pickBeat } from '../js/tempo.js';
import { beatGrid, detectTempo } from '../js/convert.js';
import { fMeasure, parseBeats } from '../js/check.js';
import { BUILT_IN, metronomeSong } from '../js/metronome.js';

const FS = 22050;
const L1 = new URL('../../Samples/L1-metronome/', import.meta.url);

/**
 * Reads a level 1 sample at 22,050 Hz, with its true beats.
 * @param {string} stem file name without extension
 * @returns {{mono: Float32Array, ref: number[]}} 22,050 Hz samples, and the true beats in seconds
 */
function sample(stem) {
  const b = readFileSync(new URL(`wav/${stem}.wav`, L1));
  // Skip the 44-byte header, average sample pairs
  const mono = new Float32Array((b.length - 44) >> 2);
  for (let i = 0; i < mono.length; i++) mono[i] = (b.readInt16LE(44 + 4 * i) + b.readInt16LE(46 + 4 * i)) / 65536;
  return { mono, ref: parseBeats(readFileSync(new URL(`truth/${stem}.beats`, L1), 'utf8'), FS).times };
}

/**
 * Drum song: one 80 Hz hit per beat, louder on the Downbeat.
 * @param {number} bpm tempo
 * @param {number} meter beats per bar
 * @param {number} seconds length
 * @returns {Float32Array} 22,050 Hz samples
 */
function drum(bpm, meter, seconds) {
  const out = new Float32Array(seconds * FS);
  for (let k = 0; 0.5 + (k * 60) / bpm < seconds - 0.25; k++) {
    const at = Math.round((0.5 + (k * 60) / bpm) * FS), amp = k % meter ? 0.3 : 0.7;
    for (let i = 0; i < 0.2 * FS && at + i < out.length; i++) out[at + i] += amp * Math.exp(-i / (0.05 * FS)) * Math.sin((2 * Math.PI * 80 * i) / FS);
  }
  return out;
}

// WRONG: [sample, true BPM, guessed tempo, offset]; RIGHT: [sample, tempo, offset]
const WRONG = [['metro-3-8-150bpm', 150, 100, 0.503], ['metro-5-4-108bpm', 108, 172.8, 0.156], ['metro-7-8-168bpm', 168, 96, 0.503]];
const RIGHT = [['metro-2-4-112bpm', 112, 0.503], ['metro-3-4-96bpm', 96, 0.503], ['metro-4-4-120bpm', 120, 0.004], ['metro-2-2-92bpm', 92, 0.503], ['metro-6-8-104bpm', 104, 0.503]];

// Node has no Web Audio, and the stand-in library never reads the buffer
globalThis.AudioBuffer = class { copyToChannel() {} };

for (const [stem, bpm, tempo, offset] of WRONG) {
  test(`${stem}: ${tempo} BPM is corrected to ${bpm}, F passes N1`, async () => {
    const { mono, ref } = sample(stem);
    const r = correctTempo({ bpm: Math.round(tempo), tempo, offset }, mono, FS);
    assert.ok(Math.abs(r.tempo - bpm) < 0.01, `tempo ${r.tempo}`);
    const marks = Array.from(beatGrid(r.tempo, r.offset, mono.length).subarray(0, -1), (m) => m / FS);
    assert.ok(fMeasure(marks, ref).f > 0.98);
    // Also within ±10 ms
    assert.ok(fMeasure(marks, ref, 0.01).f > 0.98);
    // detectTempo hands the library answer to the same correction
    const d = await detectTempo(mono, async () => ({ bpm: Math.round(tempo), tempo, offset }));
    assert.ok(Math.abs(d.tempo - bpm) < 0.01, `detectTempo ${d.tempo}`);
  });
}

for (const [stem, tempo, offset] of RIGHT) {
  test(`${stem}: a right tempo is left alone, and the first beat is found from anywhere`, () => {
    const guess = { bpm: tempo, tempo, offset }, { mono, ref } = sample(stem);
    assert.equal(correctTempo(guess, mono, FS), guess);
    // 6/8 has ticks between its beats, in the treble
    const r = pickBeat({ ...guess, offset: 0.1 }, mono, FS);
    assert.ok(Math.abs(r.tempo / tempo - 1) < 0.001, `tempo ${r.tempo}`);
    assert.ok(fMeasure(Array.from(beatGrid(r.tempo, r.offset, mono.length).subarray(0, -1), (m) => m / FS), ref, 0.02).f > 0.98, `first beat at ${r.offset}`);
  });
}

test('hard songs: only a regular bass pulse changes the tempo, and a snare keeps the first beat off the bass line', () => {
  {
    // A 3 min 3/4 song read at 4/3 of its tempo is corrected too
    const r = correctTempo({ bpm: 128, tempo: 128, offset: 0.03 }, drum(96, 3, 180), FS);
    assert.ok(Math.abs(r.tempo - 96) < 0.01, `tempo ${r.tempo}`);
  }
  {
    // The range ends, 90 and 180 BPM, are still tried
    // [true BPM, the library's kind of wrong answer, beats per bar]
    for (const [bpm, tempo, meter] of [[90, 144, 5], [180, 120, 3]]) {
      const r = correctTempo({ bpm: tempo, tempo, offset: 0.1 }, drum(bpm, meter, 45), FS);
      assert.ok(Math.abs(r.tempo - bpm) < 0.01, `true ${bpm}: tempo ${r.tempo}`);
    }
  }
  {
    // Loud ticks between the beats do not count: only the bass does
    const song = drum(96, 3, 45);
    // A 1,500 Hz tick halfway between each two beats
    for (let k = 0; 0.5 + ((k + 0.5) * 60) / 96 < 44; k++) {
      const at = Math.round((0.5 + ((k + 0.5) * 60) / 96) * FS);
      for (let i = 0; i < 0.05 * FS; i++) song[at + i] += 0.6 * Math.exp(-i / (0.01 * FS)) * Math.sin((2 * Math.PI * 1500 * i) / FS);
    }
    const r = correctTempo({ bpm: 128, tempo: 128, offset: 0.03 }, song, FS);
    assert.ok(Math.abs(r.tempo - 96) < 0.01, `tempo ${r.tempo}`);
  }
  {
    // No clear bass pulse: the guess stays
    const guess = { bpm: 100, tempo: 100, offset: 0.2 };
    // Silence, then hits at irregular times
    assert.equal(correctTempo(guess, new Float32Array(FS * 10), FS), guess);
    const messy = new Float32Array(FS * 40);
    for (let k = 0, at = 3000; at < messy.length - 4000; k++, at += 6000 + ((k * 7919) % 9000)) {
      for (let i = 0; i < 4000; i++) messy[at + i] += 0.6 * Math.exp(-i / 1100) * Math.sin((2 * Math.PI * 80 * i) / FS);
    }
    assert.ok(bassOnsets(messy, FS).length > 30);
    assert.equal(correctTempo(guess, messy, FS), guess);
  }
  {
    // A bass line between the beats moves neither tempo nor first beat while a snare marks the beat
    for (const bpm of [96, 120, 144]) {
      const beat = 60 / bpm, first = 0.2, out = new Float32Array(30 * FS);
      /** One sound at a beat number: a decaying sine, or noise that repeats on every run. */
      const add = (at, peak, fade, hz) => { const i0 = Math.round((first + at * beat) * FS); for (let i = 0; i < 4 * fade * FS && i0 + i < out.length; i++) out[i0 + i] += peak * Math.exp(-i / (fade * FS)) * (hz ? Math.sin((2 * Math.PI * hz * i) / FS) : ((i * 7919) % 211) / 105 - 1); };
      for (let k = 0; first + k * beat < 29; k++) { add(k, 0.4, 0.05, 70); add(k + 0.5, 0.6, 0.05, 70); if (k % 2) add(k, 0.3, 0.03, 0); }
      // The library follows the louder bass, half a beat late
      const r = pickBeat({ bpm, tempo: bpm, offset: first + beat / 2 }, out, FS);
      assert.ok(Math.abs(r.tempo / bpm - 1) < 0.001, `${bpm} BPM read at ${r.tempo}`);
      assert.ok(Math.abs(r.offset - first) < 0.012, `first beat at ${r.offset}`);
    }
  }
  {
    // Slow songs and waltzes, which the library reads at 2 and 4/3 times their tempo
    // [true BPM, the library's answer, beats per bar, bass as [beat, loudness], snare beats]
    for (const [bpm, tempo, meter, bass, snare] of [[72, 144, 4, [[0, 1], [2, 0.8]], [1, 3]], [93, 124, 3, [[0, 1]], [1, 2]]]) {
      const out = new Float32Array(40 * FS), beat = 60 / bpm, first = 0.2;
      const add = (at, peak, fade, hz) => { const i0 = Math.round((first + at * beat) * FS); for (let i = 0; i < 4 * fade * FS && i0 + i < out.length; i++) out[i0 + i] += peak * Math.exp(-i / (fade * FS)) * (hz ? Math.sin((2 * Math.PI * hz * i) / FS) : ((i * 7919) % 211) / 105 - 1); };
      for (let bar = 0; first + bar * meter * beat < 39; bar++) {
        for (const [at, loud] of bass) add(bar * meter + at, 0.5 * loud, 0.05, 70);
        for (const at of snare) add(bar * meter + at, 0.3, 0.03, 0);
        for (let k = 0; k < 2 * meter; k++) add(bar * meter + k / 2, 0.05, 0.01, 0);
      }
      const r = pickBeat({ bpm: tempo, tempo, offset: 0.37 }, out, FS);
      assert.ok(Math.abs(r.tempo / bpm - 1) < 0.002, `${bpm} BPM read at ${r.tempo}`);
      assert.ok(Math.abs(r.offset - first) < 0.02, `first beat at ${r.offset}`);
    }
  }
  {
    // A song that starts on a beat keeps that beat, wherever the library put the first one
    for (const spec of BUILT_IN) {
      const { pcm, marks } = metronomeSong(spec), mono = Float32Array.from(pcm, (v) => v / 32768), r = pickBeat({ bpm: spec.tempo, tempo: spec.tempo, offset: 0.1 }, mono, FS), found = beatGrid(r.tempo, r.offset, mono.length);
      assert.equal(found.length, marks.length, spec.name);
      assert.ok(found.every((m, i) => Math.abs(m - marks[i]) < 0.015 * FS), spec.name);
    }
    // Silence changes nothing
    const guess = { bpm: 120, tempo: 120, offset: 0.3 };
    assert.equal(pickBeat(guess, new Float32Array(FS * 10), FS), guess);
    // Bass alone, with nothing in the treble band, still gets its tempo
    const low = new Float32Array(30 * FS);
    for (let i = 0; i < low.length; i++) { const t = i / FS, k = t % 0.5; low[i] = 0.5 * Math.min(1, k * 50) * Math.exp(-k / 0.05) * Math.sin(2 * Math.PI * 60 * k); }
    assert.ok(Math.abs(pickBeat(guess, low, FS).tempo / 120 - 1) < 0.002);
  }
});
