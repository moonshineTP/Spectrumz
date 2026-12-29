/**
 * @file parity.test.mjs
 * @brief The App's mirrors of beat.c and show.c must match the C core on every vector:
 *        beat position, rig, shadow, and a hash of the whole 240 x 320 frame.
 *
 * vectors.txt comes from gen_vectors.c; set VECTORS=<file> to check a denser dump.
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { BeatLocator } from '../js/beat.js';
import { showRig, showDance, showShadow, parseArt, rasterize, frameHash, SHOW_W, SHOW_H } from '../js/show.js';

const file = process.env.VECTORS ?? new URL('./vectors.txt', import.meta.url);
const lines = readFileSync(file, 'utf8').trim().split(/\r?\n/);
const marks = Uint32Array.from(lines[0].split(' ').slice(1).map(Number));
// The same art the firmware compiles
const art = parseArt(readFileSync(new URL('../../Src/art/damdam.h', import.meta.url), 'utf8'));

test('beat_locate, show_rig, show_shadow and show_update match the C core', () => {
  const fb = new Uint8Array(SHOW_W * SHOW_H);
  let locator = null, key = '', checked = 0;
  for (const line of lines.slice(1)) {
    const v = line.split(' ').map(Number);
    const [meter, fd, n, valid, beat, count, flip, flips, barBeat, phase, bx, by, bl, hx, hy, cx, cy, rx, ry, fnv] = v;
    // A new (Meter, Downbeat) block starts a fresh cursor, as the C loop does
    if (`${meter}:${fd}` !== key) {
      key = `${meter}:${fd}`;
      locator = new BeatLocator({ marks, sampleRate: 22050, meter, firstDownbeat: fd });
    }
    const at = `M=${meter} fd=${fd} n=${n}`;
    // Beat position
    const p = locator.locate(n);
    assert.equal(!!p, !!valid, `valid at ${at}`);
    if (p) assert.deepEqual([p.beat, p.count, p.flip, p.flips, p.barBeat, p.phaseQ16], [beat, count, flip, flips, barBeat, phase], `beat at ${at}`);
    // Rig and shadow
    const r = showRig(showDance(meter), p, meter);
    assert.deepEqual([r.body.x, r.body.y, r.body.lean, r.head.x, r.head.y], [bx, by, bl, hx, hy], `rig at ${at}`);
    const s = showShadow(r);
    assert.deepEqual([s.cx, s.cy, s.rx, s.ry], [cx, cy, rx, ry], `shadow at ${at}`);
    // The whole frame, pixel for pixel
    rasterize(fb, art, p, meter);
    assert.equal(frameHash(fb), fnv, `frame at ${at}`);
    checked++;
  }
  assert.ok(checked > 1000);
});
