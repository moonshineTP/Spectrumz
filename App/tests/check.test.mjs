/**
 * @file check.test.mjs
 * @brief What the beat check accepts as a reference, and where it finds a sample's truth.
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { refuseReference, fMeasure, parseBeats, truthUrls, TRUTH_DIRS } from '../js/check.js';
import { beatGrid } from '../js/convert.js';
import { beatsText } from '../js/spz.js';

const FS = 22050, TOTAL = 45 * FS;
const truth = readFileSync(new URL('../../Samples/L1-metronome/truth/metro-3-8-150bpm.beats', import.meta.url), 'utf8');

test("a reference with beat times is accepted, the App's own export is not, and worst ignores misses", () => {
  {
    // The App's own export is refused, with or without its closing line
    // A wrong Beat map: 100 BPM for a 150 BPM song
    const marks = beatGrid(100, 0.503, TOTAL);
    const own = beatsText(marks);
    assert.match(refuseReference(own, marks, FS), /chính App/);
    assert.match(refuseReference(own.trim().split('\n').slice(0, -1).join('\n'), marks, FS), /chính App/);
  }
  {
    // The true beats are accepted, and they fail that wrong Beat map
    const marks = beatGrid(100, 0.503, TOTAL);
    assert.equal(refuseReference(truth, marks, FS), null);
    assert.ok(fMeasure(Array.from(marks, (m) => m / FS), parseBeats(truth, FS).times).f < 0.5);
  }
  {
    // A reference in seconds that matches the marks exactly is accepted
    // Only the sample-index export is refused: a perfect detection must not be
    const marks = beatGrid(150, 0.5, TOTAL);
    assert.equal(refuseReference(Array.from(marks, (m) => (m / FS).toFixed(6)).join('\n'), marks, FS), null);
  }
  {
    // A file without beat times is refused instead of scoring 0
    for (const text of ['', 'xin chào\nđây không phải file nhịp\n', '7\n']) {
      assert.match(refuseReference(text, beatGrid(100, 0, TOTAL), FS), /Không đọc được/);
    }
  }
  {
    // worst is the largest distance among hits, and a miss does not count
    // Hits 10 ms and 40 ms off; the 0.2 s one lies outside ±70 ms
    const r = fMeasure([1.01, 2.04, 3.2], [1, 2, 3]);
    assert.equal(r.hits, 2);
    assert.ok(Math.abs(r.worst - 0.04) < 1e-12);
    assert.equal(fMeasure([], [1]).worst, 0);
  }
});

test("only a level 1 sample's name leads to a truth file", () => {
  assert.deepEqual(truthUrls('metro-3-8-150bpm.m4a'), TRUTH_DIRS.map((d) => `${d}metro-3-8-150bpm.beats`));
  for (const name of ['bai-hat.mp3', 'metro-3-8-150bpm (1).wav', '../metro-3-8-150bpm.wav']) assert.deepEqual(truthUrls(name), []);
});
