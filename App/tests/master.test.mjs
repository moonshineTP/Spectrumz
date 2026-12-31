/**
 * @file master.test.mjs
 * @brief Unit tests of master.js: what the highpass lets through, and the limiter's ceiling.
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { CEILING, highpass, master } from '../js/master.js';

const FS = 22050;

/** One second of a sine of the given frequency and amplitude, full scale = 1. */
const sine = (hz, amp) => Float32Array.from({ length: FS }, (_, i) => amp * Math.sin((2 * Math.PI * hz * i) / FS));
const s16 = (x) => Int16Array.from(x, (v) => Math.round(v * 32767));
const peak = (x) => x.reduce((m, v) => Math.max(m, Math.abs(v)), 0);
/** Quiet 1 kHz music with one full-scale click in the middle. */
const spiked = () => { const x = sine(1000, 0.05); x[FS / 2] = 1; return x; };

/** Level change through the highpass in dB, read after the filter has settled. */
const through = (hz) => 20 * Math.log10(peak(highpass(sine(hz, 0.5), FS).subarray(FS / 2)) / 0.5);

test("the kit's mix: bass cut, quiet music raised, the ceiling held and the input left alone", () => {
  {
    // The highpass removes 100 Hz and keeps 1 kHz
    assert.ok(through(100) < -30, `100 Hz: ${through(100)} dB`);
    assert.ok(Math.abs(through(1000)) < 1, `1 kHz: ${through(1000)} dB`);
  }
  {
    // The song handed in is not changed: main.js passes song.pcm itself, which the beat analysis and the download read later
    const pcm = s16(sine(440, 0.5)), copy = pcm.slice();
    assert.notStrictEqual(master(pcm, FS), pcm);
    assert.deepEqual(pcm, copy);
  }
  {
    // No sample passes the ceiling, not even a lone spike in quiet music
    const square = sine(1000, 1).map(Math.sign);
    for (const x of [spiked(), square, sine(1000, 0.9)]) {
      const out = master(s16(x), FS);
      assert.equal(out.length, x.length);
      assert.ok(peak(out) <= Math.ceil(CEILING * 32767), `peak ${peak(out)}`);
    }
  }
  {
    // One stray click does not keep a quiet song quiet
    const before = s16(spiked()), after = master(before, FS);
    assert.ok(peak(after.subarray(0, FS / 4)) > 6 * peak(before.subarray(0, FS / 4)));
  }
  {
    // A quiet song comes out louder, and silence stays silent
    const quiet = s16(sine(1000, 0.03));
    assert.ok(peak(master(quiet, FS)) > 6 * peak(quiet));
    assert.equal(peak(master(new Int16Array(FS), FS)), 0);
  }
});
