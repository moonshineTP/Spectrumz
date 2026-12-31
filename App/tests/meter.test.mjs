/**
 * @file meter.test.mjs
 * @brief Unit tests of meter.js: the Meter and first Downbeat estimated from beat accents.
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { METERS, barScore, estimateMeter } from '../js/meter.js';
import { BUILT_IN } from '../js/metronome.js';

const DOWN = 1, HEAD = 0.45, BEAT = 0.2; // bass energy of a Downbeat, a group's first beat, any other beat

/**
 * Accents of a song in Meter m: groups as the built-in songs have them, the first Downbeat
 * at beat d, and a little fixed noise so no two bars are exactly alike.
 * @param {number} m beats per bar
 * @param {number[]} groups beats per group, adding up to m
 * @param {number} d index of the first Downbeat
 * @param {number} [beats] how many beats
 * @returns {Float64Array} one accent per beat
 */
function accents(m, groups, d, beats = 64) {
  // Where each group starts inside the bar
  const heads = new Set(groups.map((_, g) => groups.slice(0, g).reduce((a, b) => a + b, 0)));
  let seed = 12345;
  return Float64Array.from({ length: beats }, (_, i) => {
    const at = (((i - d) % m) + m) % m;
    seed = (seed * 1664525 + 1013904223) >>> 0;
    // ±5 % of noise on top of the beat's own level
    return (at === 0 ? DOWN : heads.has(at) ? HEAD : BEAT) * (0.95 + (seed / 2 ** 32) * 0.1);
  });
}

test('the Board has a Dance for every Meter from 2 to 7', () => {
  assert.deepEqual(METERS, [2, 3, 4, 5, 6, 7]);
});

for (const { meter, groups } of BUILT_IN) {
  test(`Meter ${meter} (${groups.join(' + ')}) is found wherever its first Downbeat falls`, () => {
    for (let d = 0; d < meter; d++) assert.deepEqual(estimateMeter(accents(meter, groups, d)), { meter, firstDownbeat: d }, `Downbeat at beat ${d}`);
  });
}

test('4/4 is not taken for 2/4, and 2/4 is not taken for 4/4', () => {
  // 4/4: a strong third beat, weaker than the Downbeat; 2/4: every other beat alike
  assert.deepEqual(estimateMeter(accents(4, [2, 2], 1)), { meter: 4, firstDownbeat: 1 });
  assert.deepEqual(estimateMeter(accents(2, [2], 1)), { meter: 2, firstDownbeat: 1 });
});

test('equal accents, or silence, give an unknown Meter and never NaN', () => {
  assert.deepEqual(estimateMeter(new Float64Array(64).fill(0.3)), { meter: 0, firstDownbeat: 0 });
  assert.deepEqual(estimateMeter(new Float64Array(64)), { meter: 0, firstDownbeat: 0 });
  assert.equal(barScore(new Float64Array(64).fill(0.3), 4), 0);
});

test('fewer than 16 beats are too few to see a bar, however clear', () => {
  assert.deepEqual(estimateMeter(accents(4, [2, 2], 0, 15)), { meter: 0, firstDownbeat: 0 });
  assert.deepEqual(estimateMeter(accents(4, [2, 2], 0, 16)), { meter: 4, firstDownbeat: 0 });
});
