/**
 * @file check.test.mjs
 * @brief The beat check without a truth: what two answers prove, and where a sample's truth lies.
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fMeasure, compare, retake, retakesOf, truthUrls, TRUTH_DIRS, AGREE_MIN, F_TARGET, TOLERANCE_S } from '../js/check.js';
import { TEMPO_RANGE } from '../js/tempo.js';

const FS = 22050, LENGTH = 45;
/** Beats of a steady song: period and first beat in seconds. */
const grid = (period, first, length = LENGTH) => Array.from({ length: Math.ceil((length - first) / period) }, (_, i) => first + i * period);

test('two answers that both pass N1 agree to at least AGREE_MIN, and no higher limit would hold', () => {
  let seed = 7;
  const rnd = () => (seed = (seed * 16807) % 2147483647) / 2147483647;
  assert.ok(Math.abs(AGREE_MIN - 0.5) < 1e-12);
  {
    // Any truth, any two answers: beats dropped, moved inside the window, and invented
    let passed = 0;
    for (let k = 0; k < 3000; k++) {
      const truth = grid(0.34 + rnd() * 0.6, rnd() * 0.3);
      const answer = () => {
        const drop = rnd() * 0.4, extra = rnd() * 0.4;
        return truth.filter(() => rnd() > drop).map((t) => t + (2 * rnd() - 1) * TOLERANCE_S)
          .concat(truth.filter(() => rnd() < extra).map((t) => t + 0.17)).sort((x, y) => x - y);
      };
      const a = answer(), b = answer();
      if (fMeasure(a, truth).f < F_TARGET || fMeasure(b, truth).f < F_TARGET) continue;
      passed++;
      assert.ok(fMeasure(a, b, 2 * TOLERANCE_S).f >= AGREE_MIN - 1e-9);
    }
    assert.ok(passed > 300, `only ${passed} pairs passed N1`);
  }
  {
    // The worst case is reached: each answer keeps two thirds of the beats, sharing one third
    const truth = grid(1, 0, 300), a = truth.slice(0, 200), b = truth.slice(100);
    assert.ok(Math.abs(fMeasure(a, truth).f - F_TARGET) < 1e-12);
    assert.ok(Math.abs(fMeasure(b, truth).f - F_TARGET) < 1e-12);
    assert.ok(Math.abs(fMeasure(a, b, 2 * TOLERANCE_S).f - AGREE_MIN) < 1e-12);
  }
  {
    // worst is the largest distance among hits: 10 and 40 ms here; the 0.2 s miss does not count
    const r = fMeasure([1.01, 2.04, 3.2], [1, 2, 3]);
    assert.equal(r.hits, 2);
    assert.ok(Math.abs(r.worst - 0.04) < 1e-12);
    assert.equal(fMeasure([], [1]).worst, 0);
  }
  {
    // Only a level 1 sample's name leads to a truth file
    assert.deepEqual(truthUrls('metro-3-8-150bpm.m4a'), TRUTH_DIRS.map((d) => `${d}metro-3-8-150bpm.beats`));
    for (const name of ['bai-hat.mp3', 'metro-3-8-150bpm (1).wav', '../metro-3-8-150bpm.wav']) assert.deepEqual(truthUrls(name), []);
  }
});

test('retakes clear a detector that follows the music and catch one that does not', () => {
  const period = 0.6, RETAKES = retakesOf(60 / period, TEMPO_RANGE), clip = ({ from, to, speed }) => ((to - from) * LENGTH) / speed;
  const own = { tempo: 60 / period, meter: 4, times: grid(period, 0.25) };
  /** What a true detector says about a retake; shift is its error in seconds of the song. */
  const hear = (c, shift = 0) => ({ tempo: own.tempo * c.speed, meter: 4, times: own.times.map((t) => (t + shift - c.from * LENGTH) / c.speed).filter((t) => t >= 0 && t < clip(c)) });
  const all = (base, detector) => RETAKES.map((c) => compare(base, detector(c), c, LENGTH));
  for (const c of RETAKES) {
    // A click in the song sits where the change says it must, to the sample
    const mono = new Float32Array(LENGTH * FS), at = 20 * FS, y = retake(mono.fill(1, at, at + 1), c), peak = y.findIndex((v) => v > 0.3);
    assert.ok(Math.abs(y.length - clip(c) * FS) <= 1);
    assert.ok(Math.abs(c.from * mono.length + peak * c.speed - at) <= 1);
    // The beats come back to song time
    assert.ok(compare(own, hear(c), c, LENGTH).times.every((t) => own.times.some((u) => Math.abs(t - u) < 1e-9)));
  }
  assert.ok(all(own, hear).every((r) => r.f === 1 && r.same && !r.proof));
  // Half a beat off, or no beat at all: proof that one answer fails N1
  for (const wrong of [(c) => hear(c, period / 2), () => ({ tempo: 0, meter: 0, times: [] })]) assert.ok(all(own, wrong).every((r) => r.proof && !r.same));
  // The right beats with another Meter do not count as the same answer
  assert.ok(all(own, (c) => ({ ...hear(c), meter: 2 })).every((r) => !r.same && !r.proof));
  // 120 BPM whatever is played: the tempo gives it away in each retake that changes the speed
  const stuck = (c) => ({ tempo: 120, meter: 4, times: grid(0.5, 0, clip(c)) });
  assert.deepEqual(all({ tempo: 120, meter: 4, times: grid(0.5, 0) }, stuck).map((r) => r.same), RETAKES.map((c) => c.speed === 1));
  // The blind spot: wrong in the same way each time looks clean, so the same answer is no pass
  assert.ok(all({ ...own, times: own.times.map((t) => t + period / 2) }, (c) => hear(c, period / 2)).every((r) => r.same));
  // Near the ends of the detector's range every retake stays inside it
  const [low, high] = TEMPO_RANGE;
  for (const tempo of [low, low + 2, 120, high - 2, high]) assert.ok(retakesOf(tempo, TEMPO_RANGE).every((c) => tempo * c.speed >= low && tempo * c.speed <= high), `${tempo} BPM`);
});
