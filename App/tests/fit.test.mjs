/**
 * @file fit.test.mjs
 * @brief The one-screen layout (js/fit.js): which windows get it, and at what scale.
 *
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fitOf } from '../js/fit.js';

test('fitOf: full size, scaled down, or scrolling, by window size', () => {
  {
    // FitOf: a window of 1280 x 640 or more is not scaled
    for (const [w, h] of [[1280, 640], [1440, 765], [1920, 960]]) assert.deepEqual(fitOf(w, h), { fit: true, short: h < 720, scale: 1, w, h });
  }
  {
    // FitOf: a smaller window gets the same page scaled down, never one it cannot hold
    // Chrome at 125 %, a side panel, a short window
    for (const [w, h] of [[1152, 612], [1040, 765], [1440, 560], [961, 500]]) {
      const f = fitOf(w, h);
      assert.ok(f.fit && f.scale < 1, `${w} x ${h}`);
      assert.ok(f.w >= 1280 - 1e-9 && f.h >= 640 - 1e-9, `${w} x ${h} gives ${f.w} x ${f.h}`);
      // Scaled back, the page is exactly the window
      assert.ok(Math.abs(f.w * f.scale - w) < 1e-6 && Math.abs(f.h * f.scale - h) < 1e-6);
    }
  }
  {
    // FitOf: a phone or a very low window scrolls as before
    for (const [w, h] of [[375, 812], [768, 1024], [960, 700], [1440, 440]]) assert.deepEqual(fitOf(w, h), { fit: false, short: false, scale: 1, w, h });
  }
});
