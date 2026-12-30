/**
 * @file metronome.test.mjs
 * @brief The built-in songs: exact Beat maps, accented bars, and a clean .spz round trip.
 */

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { BUILT_IN, metronomeSong } from '../js/metronome.js';
import { buildSpz, parseSpz, SAMPLE_RATE } from '../js/spz.js';

// The beats of each bar the Dance lands hard on (docs/scenes.md, the starred Nodes), from 0
const STRONG = { 2: [0], 3: [0], 4: [0, 2], 5: [0, 3], 6: [0, 3], 7: [0, 2, 4] };

test('one built-in song for each Meter from 2 to 7, its groups filling the bar', () => {
  assert.deepEqual(BUILT_IN.map((s) => s.meter), [2, 3, 4, 5, 6, 7]);
  assert.deepEqual(BUILT_IN.map((s) => s.tempo), [100, 90, 120, 108, 150, 168]);
  for (const s of BUILT_IN) assert.equal(s.groups.reduce((a, b) => a + b), s.meter);
});

for (const spec of BUILT_IN) {
  test(`Meter ${spec.meter} at ${spec.tempo} BPM: Beat marks, clicks and a Spectrumz round trip`, () => {
    {
      // Every Beat mark lands on its click
      const song = metronomeSong(spec);
      const period = (60 / spec.tempo) * SAMPLE_RATE;
      assert.equal(period, Math.round(period), 'the tempo must give whole samples per beat');
      // One mark per beat plus the closing one, with no drift anywhere
      assert.equal(song.marks.length, 16 * spec.meter + 1);
      assert.ok(song.marks.every((m, i) => m === i * period));
      assert.equal(song.marks.at(-1), song.pcm.length);
      // Silence just before each beat and a click just after, at one of three loudnesses
      const peak = (from, n) => Math.max(...song.pcm.subarray(from, from + n).map(Math.abs));
      for (let i = 0; i < 16 * spec.meter; i++) {
        if (i) assert.equal(peak(song.marks[i] - 200, 200), 0);
        const at = i % spec.meter, loud = peak(song.marks[i], 200);
        const [lo, hi] = at === 0 ? [20000, 32767] : STRONG[spec.meter].includes(at) ? [15000, 20000] : [8000, 15000];
        assert.ok(loud > lo && loud <= hi, `beat ${i} peaks at ${loud}`);
      }
    }
    {
      // A save and load of its Spectrumz file survives
      const song = metronomeSong(spec);
      const back = parseSpz(buildSpz(song));
      assert.equal(back.meter, spec.meter);
      assert.equal(back.firstDownbeat, 0);
      assert.deepEqual([...back.marks], [...song.marks]);
      assert.equal(back.pcm.length, song.pcm.length);
    }
  });
}
