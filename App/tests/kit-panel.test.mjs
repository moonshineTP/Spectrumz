/**
 * @file kit-panel.test.mjs
 * @brief The Board ảo's kit comes back upright once nobody holds it, and its wires reach the
 *        PAM8403's holes as the README schematic wires them, at every angle. The amplifier's
 *        knob turns with the hand between its two stops.
 */
import assert from 'node:assert/strict';
import { test } from 'node:test';

import { settle, WIRES, AMP_PAD_X, wirePath, knobGain, turnKnob } from '../js/kit-panel.js';

test('the wires reach the holes of the real board, at every angle', () => {
  {
    // The PAM8403 holes in the order the real board has them, from the knob
    // User, 30-12-2026: R, G, L, power +, power −, lout −, lout +, rout +, rout −, left to right
    const order = Object.entries(AMP_PAD_X).sort((a, b) => a[1] - b[1]).map(([k]) => k);
    assert.deepEqual(order, ['R', 'G', 'L', 'power+', 'power−', 'lout−', 'lout+', 'rout+', 'rout−']);
  }
  {
    // Four wires, each from its pin into its hole, at every angle the kit can take
    // README schematic (cce7134): 5V to power +, both GNDs to power − and G, PA5 to L
    assert.deepEqual(WIRES.map((w) => `${w.pin}>${w.pad}`), ['P1-2>power+', 'P1-64>power−', 'P2-64>G', 'P2-21>L']);
    for (const deg of [-30, -12.5, 0, 12.5, 30])
      for (const w of WIRES) {
        const d = wirePath(w, deg), end = /H(-?[\d.]+) V(-?[\d.]+)$/.exec(d);
        assert.deepEqual([Number(end[1]), Number(end[2])], [AMP_PAD_X[w.pad], 380], `${w.pin} at ${deg}°`);
      }
  }
});

/** Frames of 16 ms until the kit is upright, keeping every angle on the way. */
function release(deg) {
  const path = [deg];
  // 100 frames are far more than the 30 degrees need
  while (path.at(-1) !== 0 && path.length < 100) path.push(settle(path.at(-1), 16));
  return path;
}

test('a released kit comes back upright, smoothly and in time', () => {
  {
    // A released kit comes back upright without swinging past
    for (const from of [30, -30, 7.3, -0.4]) {
      const path = release(from);
      assert.equal(path.at(-1), 0, `from ${from}`);
      // Every frame is closer to upright, and never on the other side
      path.slice(1).forEach((deg, i) => assert.ok(Math.abs(deg) < Math.abs(path[i]) && deg * from >= 0));
    }
  }
  {
    // The return takes about a third of a second, the same both ways
    const right = release(30), left = release(-30);
    assert.equal(right.length, left.length);
    assert.ok(right.length * 16 >= 300 && right.length * 16 <= 400, `${right.length} frames`);
  }
  {
    // A kit already upright stays put
    assert.equal(settle(0, 16), 0);
  }
});

const rad = (deg) => (deg * Math.PI) / 180;

test('the knob follows the hand, stops at both ends, and sets the volume', () => {
  {
    // The knob turns with the hand: 27 degrees are a tenth of its way
    assert.ok(Math.abs(turnKnob(0.5, rad(10), rad(37)) - 0.6) < 1e-9);
    assert.ok(Math.abs(turnKnob(0.5, rad(37), rad(10)) - 0.4) < 1e-9);
    // Across the jump of atan2 from +180 to −180 degrees, both ways
    assert.ok(Math.abs(turnKnob(0.5, rad(170), rad(-163)) - 0.6) < 1e-9);
    assert.ok(Math.abs(turnKnob(0.5, rad(-163), rad(170)) - 0.4) < 1e-9);
  }
  {
    // The knob stops at both ends, and turns back at once
    let level = 0.95;
    for (let deg = 0; deg < 90; deg += 10) level = turnKnob(level, rad(deg), rad(deg + 10));
    assert.equal(level, 1);
    assert.ok(turnKnob(level, rad(90), rad(63)) < 0.91);
    assert.equal(turnKnob(0.05, rad(90), rad(0)), 0);
  }
  {
    // The volume is silent at the left stop, full at the right one, and rises all the way
    assert.equal(knobGain(0), 0);
    assert.equal(knobGain(1), 1);
    for (let i = 1; i <= 100; i++) assert.ok(knobGain(i / 100) > knobGain((i - 1) / 100));
    // Half way is about 12 dB down
    assert.ok(Math.abs(20 * Math.log10(knobGain(0.5)) + 12) < 0.1);
  }
});
