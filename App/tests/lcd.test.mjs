/**
 * @file lcd.test.mjs
 * @brief The LCD mirror's scene clock and the four Scenes' drawing (js/lcd.js): the rules of
 *        docs/scenes.md that a frame can show, checked on the L8 frame itself.
 *
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { SceneClock, SceneDrawer } from '../js/lcd.js';
import { SCENE, SCENE_K } from '../js/scene.js';
import { parseArt, rasterize, THEME, SHOW_W, SHOW_H } from '../js/show.js';

const art = parseArt(readFileSync(new URL('../../Src/art/damdam.h', import.meta.url), 'utf8'));
// The real baked lines (js/text_vi.js), so the frames are the ones the page shows
const drawer = new SceneDrawer(art);
const frame = () => new Uint8Array(SHOW_W * SHOW_H);

/**
 * Counts pixels of one Palette index inside a box.
 * @param {Uint8Array} fb frame
 * @param {number} ink Palette index
 * @param {number[]} box [x0, y0, x1, y1), ends exclusive
 * @returns {number} count
 */
function count(fb, ink, [x0, y0, x1, y1] = [0, 0, SHOW_W, SHOW_H]) {
  let n = 0;
  for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) n += fb[y * SHOW_W + x] === ink;
  return n;
}

const Z_SLOT = [SCENE_K.ZSLOT_X, SCENE_K.ZSLOT_Y, SCENE_K.ZSLOT_X + SCENE_K.ZSLOT_W, SCENE_K.ZSLOT_Y + SCENE_K.ZSLOT_H];

test('the scene clock moves 1:1 with the Board and releases the Hole no earlier than 3 s', () => {
  const c = new SceneClock(0);
  assert.equal(c.scene, SCENE.BEGIN);
  c.go(SCENE.READY, 100);
  c.go(SCENE.READY, 900); // staying keeps the clock
  assert.deepEqual([c.scene, c.since], [SCENE.READY, 100]);
  c.go(SCENE.HOLE, 1000);
  // State playing before START + HOLE_MIN_MS does not release; after it, it does
  c.release(true, 1000 + SCENE_K.HOLE_MIN_MS - 1);
  assert.equal(c.scene, SCENE.HOLE);
  c.release(false, 1000 + SCENE_K.HOLE_MIN_MS + 500);
  assert.equal(c.scene, SCENE.HOLE);
  c.release(true, 1000 + SCENE_K.HOLE_MIN_MS + 500);
  assert.deepEqual([c.scene, c.since], [SCENE.DANCE, 1000 + SCENE_K.HOLE_MIN_MS + 500]);
  // Release only ever leaves the Hole
  c.release(true, 99999);
  assert.equal(c.scene, SCENE.DANCE);
});

test('Begin: the wordmark z waits for the first landing; Ready always has it', () => {
  const fb = frame();
  drawer.begin(fb, 0);
  assert.equal(count(fb, THEME.HOLLY, Z_SLOT), 0, 'z slot empty at t = 0');
  // The flying z leaves the head top in Holly
  assert.ok(count(fb, THEME.HOLLY, [SCENE_K.Z_FROM_X, SCENE_K.Z_FROM_Y, SCENE_K.Z_FROM_X + 7, SCENE_K.Z_FROM_Y + 12]) > 0, 'flying z at take-off');
  drawer.begin(fb, SCENE_K.Z_FLIGHT_MS + 100);
  assert.ok(count(fb, THEME.HOLLY, Z_SLOT) > 20, 'wordmark z after landing');
  drawer.ready(fb, 0);
  assert.ok(count(fb, THEME.HOLLY, Z_SLOT) > 20, 'wordmark z in Ready');
  // Both stand on Espresso with the full-width Mocha footer, its hint line in Sand
  const foot = [0, SHOW_H - 34, SHOW_W, SHOW_H], hint = count(fb, THEME.SAND, foot);
  assert.ok(hint > 100, `hint line has only ${hint} Sand pixels`);
  assert.equal(count(fb, THEME.MOCHA, foot) + hint, SHOW_W * 34);
});

test('Begin turns its back, Ready shows the face: the head layers differ', () => {
  const a = frame(), b = frame();
  drawer.begin(a, 5000);
  drawer.ready(b, 0);
  const head = [SCENE_K.CAT_X - 16, SCENE_K.CAT_TOP - 8, SCENE_K.CAT_X + 144, SCENE_K.CAT_TOP + 96];
  let diff = 0;
  for (let y = head[1]; y < head[3]; y++) for (let x = head[0]; x < head[2]; x++) diff += a[y * SHOW_W + x] !== b[y * SHOW_W + x];
  assert.ok(diff > 200, `only ${diff} head pixels differ`);
});

test('Hole: the spiral ends in Ink; the ring fills with the arc and is all Holly at 100 %', () => {
  const fb = frame();
  drawer.hole(fb, SCENE_K.SPIRAL_MS - 1, 10000, 0);
  // Near the end of the spiral the Ink disc has almost reached INK_R
  assert.equal(fb[(SHOW_H / 2) * SHOW_W + SHOW_W / 2], THEME.INK);
  // Loading: no arc, then half, then full
  drawer.loading(fb, 0);
  const none = count(fb, THEME.HOLLY);
  drawer.loading(fb, 32768);
  const half = count(fb, THEME.HOLLY);
  drawer.loading(fb, 65535);
  const full = count(fb, THEME.HOLLY);
  assert.equal(none, 0);
  assert.ok(half > 0 && Math.abs(full / half - 2) < 0.1, `half ${half}, full ${full}`);
  assert.equal(count(fb, THEME.STONE), 0, 'no track left at 100 %');
});

test('Dance: the release opens with the rim at the centre and ends on the plain show frame', () => {
  const fb = frame(), show = frame();
  drawer.dance(fb, 0, null, 4);
  assert.equal(fb[(SHOW_H / 2) * SHOW_W + SHOW_W / 2], THEME.INK, 'rim covers the centre at t = 0');
  assert.ok(count(fb, THEME.HOLLY) > 0, 'Holly edge');
  // After RELEASE_MS the frame is exactly show_update's
  drawer.dance(fb, SCENE_K.RELEASE_MS, null, 4);
  rasterize(show, art, null, 4);
  assert.deepEqual(fb, show);
});
