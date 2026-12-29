/**
 * @file kit-panel.test.mjs
 * @brief The Board ảo's kit comes back upright once nobody holds it.
 */
import assert from 'node:assert/strict';
import { test } from 'node:test';

import { settle } from '../js/kit-panel.js';

/** Frames of 16 ms until the kit is upright, keeping every angle on the way. */
function release(deg) {
  const path = [deg];
  // 100 frames are far more than the 30 degrees need
  while (path.at(-1) !== 0 && path.length < 100) path.push(settle(path.at(-1), 16));
  return path;
}

test('a released kit comes back upright without swinging past', () => {
  for (const from of [30, -30, 7.3, -0.4]) {
    const path = release(from);
    assert.equal(path.at(-1), 0, `from ${from}`);
    // Every frame is closer to upright, and never on the other side
    path.slice(1).forEach((deg, i) => assert.ok(Math.abs(deg) < Math.abs(path[i]) && deg * from >= 0));
  }
});

test('the return takes about a third of a second, the same both ways', () => {
  const right = release(30), left = release(-30);
  assert.equal(right.length, left.length);
  assert.ok(right.length * 16 >= 300 && right.length * 16 <= 400, `${right.length} frames`);
});

test('a kit already upright stays put', () => {
  assert.equal(settle(0, 16), 0);
});
