/**
 * @file kit-panel.test.mjs
 * @brief The Board ảo's kit comes back upright once nobody holds it, and its wires reach the
 *        PAM8403's holes as the README schematic wires them, at every angle.
 */
import assert from 'node:assert/strict';
import { test } from 'node:test';

import { settle, WIRES, AMP_PAD_X, wirePath } from '../js/kit-panel.js';

test('the PAM8403 holes in the order the real board has them, from the knob', () => {
  // User, 30-12-2026: R, G, L, power +, power −, lout −, lout +, rout +, rout −, left to right
  const order = Object.entries(AMP_PAD_X).sort((a, b) => a[1] - b[1]).map(([k]) => k);
  assert.deepEqual(order, ['R', 'G', 'L', 'power+', 'power−', 'lout−', 'lout+', 'rout+', 'rout−']);
});

test('four wires, each from its pin into its hole, at every angle the kit can take', () => {
  // README schematic (cce7134): 5V to power +, both GNDs to power − and G, PA5 to L
  assert.deepEqual(WIRES.map((w) => `${w.pin}>${w.pad}`), ['P1-2>power+', 'P1-64>power−', 'P2-64>G', 'P2-21>L']);
  for (const deg of [-30, -12.5, 0, 12.5, 30])
    for (const w of WIRES) {
      const d = wirePath(w, deg), end = /H(-?[\d.]+) V(-?[\d.]+)$/.exec(d);
      assert.deepEqual([Number(end[1]), Number(end[2])], [AMP_PAD_X[w.pad], 380], `${w.pin} at ${deg}°`);
    }
});

test('the two sides cross four times, and each crossing hops', () => {
  const hops = WIRES.map((w) => (wirePath(w, 0).match(/ a4 4 /g) ?? []).length);
  assert.deepEqual(hops, [2, 2, 0, 0]);
});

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
