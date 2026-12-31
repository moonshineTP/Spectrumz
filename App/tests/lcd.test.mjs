/**
 * @file lcd.test.mjs
 * @brief The LCD mirror's scene clock and the five Scenes' drawing (js/lcd.js): the rules of
 *        docs/scenes.md that a frame can show, checked on the frame itself.
 *
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { SceneClock, SceneDrawer } from '../js/lcd.js';
import { SCENE, SCENE_K, sceneOutroSunkQ8 } from '../js/scene.js';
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

/** Asserts two frames equal byte for byte; deepEqual would spend minutes on the diff of a wrong one. */
const same = (a, b, msg) => assert.ok(Buffer.compare(a, b) === 0, msg);

const Z_SLOT = [SCENE_K.ZSLOT_X, SCENE_K.ZSLOT_Y, SCENE_K.ZSLOT_X + SCENE_K.ZSLOT_W, SCENE_K.ZSLOT_Y + SCENE_K.ZSLOT_H];

test('Begin and Ready: the wordmark z, and back or face', () => {
  {
    // Begin: the wordmark z waits for the first landing; Ready always has it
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
  }
  {
    // Begin turns its back, Ready shows the face: the head layers differ
    const a = frame(), b = frame();
    drawer.begin(a, 5000);
    drawer.ready(b, 0);
    const head = [SCENE_K.CAT_X - 16, SCENE_K.CAT_TOP - 8, SCENE_K.CAT_X + 144, SCENE_K.CAT_TOP + 96];
    let diff = 0;
    for (let y = head[1]; y < head[3]; y++) for (let x = head[0]; x < head[2]; x++) diff += a[y * SHOW_W + x] !== b[y * SHOW_W + x];
    assert.ok(diff > 200, `only ${diff} head pixels differ`);
  }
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

test('Hole: spiral, ring arc and Song tag', () => {
  {
    // Hole: the spiral ends in Ink; the ring fills with the arc and is all Holly at 100 %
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
  }
  {
    // Loading ring renders <=4-letter song tag in Snow above the Hole disc
    const withTag = frame(), noTag = frame();
    drawer.loading(withTag, 32768, 'ECHO');
    drawer.loading(noTag, 32768, '');
    // Tag sits above the Hole Ink disc (CY - INK_R = 160 - 56 = 104)
    const tagBox = [0, 56, SHOW_W, 100];
    assert.equal(count(noTag, THEME.SNOW, tagBox), 0);
    assert.ok(count(withTag, THEME.SNOW, tagBox) > 30, 'expected Snow tag glyphs above Hole');
  }
});

test('the scene clock: 3 s Hole, the Outro and its steps', () => {
  {
    // The scene clock moves 1:1 with the Board and releases the Hole no earlier than 3 s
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
  }
  {
    // Outro: nap, loading ring, Ready; go() cuts it short
    const c = new SceneClock(0);
    c.go(SCENE.DANCE, 1000);
    c.go(SCENE.OUTRO, 5000);
    c.tick(5000 + SCENE_K.OUTRO_MS - 1);
    assert.equal(c.scene, SCENE.OUTRO);
    c.tick(5000 + SCENE_K.OUTRO_MS);
    assert.equal(c.scene, SCENE.READY);
    assert.equal(c.since, 5000 + SCENE_K.OUTRO_MS);

    // Play again, or a lost Link, in the middle of it; the clock then leaves the new scene alone
    for (const s of [SCENE.HOLE, SCENE.BEGIN]) {
      c.go(SCENE.OUTRO, 10000);
      c.go(s, 10500);
      c.tick(10500 + 2 * SCENE_K.OUTRO_MS);
      assert.equal(c.scene, s);
      assert.equal(c.since, 10500);
    }
  }
  {
    // Step: the nap counts as Dance and the end of the Outro as Loading, never as Begin
    const c = new SceneClock(0), at = (s) => { c.go(s, 1000); return c.step(1000); };
    assert.deepEqual([SCENE.READY, SCENE.HOLE, SCENE.DANCE, SCENE.BEGIN].map(at), ['ready', 'hole', 'dance', 'begin']);
    c.go(SCENE.OUTRO, 2000);
    assert.equal(c.step(2000), 'dance');
    assert.equal(c.step(2000 + SCENE_K.OUTRO_SLEEP_MS - 1), 'dance');
    assert.equal(c.step(2000 + SCENE_K.OUTRO_SLEEP_MS), 'hole');
  }
});

test('Outro: the cat naps, turns its back, and the ring carries the Song tag to Ready', () => {
  {
    // Outro: the nap is on the Dance stage, never on the title screen
    const fb = frame(), stage = frame();
    // The Dance at rest: the same floor, every dot out
    rasterize(stage, art, null, 4);
    const floor = SHOW_H - 34, rows = (f, y0, y1) => f.subarray(y0 * SHOW_W, y1 * SHOW_W);
    // Cat pixels are the Palette slots from 16 up; its box on screen
    const cat = (f) => { const b = [SHOW_W, SHOW_H, 0, 0]; f.forEach((v, i) => { if (v < 16) return; const x = i % SHOW_W, y = (i / SHOW_W) | 0; b[0] = Math.min(b[0], x); b[1] = Math.min(b[1], y); b[2] = Math.max(b[2], x); b[3] = Math.max(b[3], y); }); return b; };
    const danceCat = cat(stage);
    let sunk = 0;
    // Through the nap and the spiral: no wordmark (Snow), no status or footer text (Sand)
    for (let t = 0; t < SCENE_K.OUTRO_SLEEP_MS + SCENE_K.SPIRAL_MS; t += 50) {
      drawer.outro(fb, t, 4, 'JAZZ');
      assert.equal(count(fb, THEME.SNOW) + count(fb, THEME.SAND), 0, `text on screen at ${t} ms`);
      if (t >= SCENE_K.OUTRO_SLEEP_MS) continue;
      // The footer box stands until the turn, then sinks for 0.6 s as one piece and is gone
      const down = Math.floor((34 * sceneOutroSunkQ8(t)) / 256);
      assert.ok(down >= sunk && (t > SCENE_K.OUTRO_TURN_MS || down === 0) && (t < SCENE_K.OUTRO_TURN_MS + SCENE_K.OUTRO_SINK_MS || down === 34), `the box ${down} px down at ${t} ms`);
      sunk = down;
      same(rows(fb, floor + down, SHOW_H), rows(stage, floor, SHOW_H - down), `the footer box at ${t} ms`);
      assert.equal(count(fb, THEME.MOCHA, [0, floor, SHOW_W, floor + down]), 0, `nothing left above the box at ${t} ms`);
      // Same feet and same size as in the Dance; only the nod moves the head, 2 px up to 5 px down
      const c = cat(fb);
      assert.equal(c[3], danceCat[3], `feet at ${t} ms`);
      assert.ok(c[1] >= danceCat[1] - 2 && c[1] <= danceCat[1] + 5, `top of the head at ${t} ms: ${c[1]}, ${danceCat[1]} in the Dance`);
    }
  }
  {
    // Outro: the cat faces us, then turns its back and lets z out
    const front = frame(), back = frame(), rest = frame();
    rasterize(rest, art, null, 4);
    drawer.outro(front, SCENE_K.OUTRO_TURN_MS - 1, 4);
    drawer.outro(back, SCENE_K.OUTRO_TURN_MS + 1500, 4);
    // The calm front cat at rest, as show.js draws it; the glow is out
    const catOnly = (f) => f.map((v) => (v >= 16 ? v : 0));
    same(catOnly(front), catOnly(rest), 'the calm cat at rest');
    // Tones only the face has (eyes, nose, inner ears): all there at first, none once it has turned
    const tones = (...layers) => new Set(layers.flat().join('').replaceAll('.', ''));
    const behind = tones(art.headBack, art.bodyBack), face = [...tones(art.head)].filter((c) => !behind.has(c)).map((c) => 16 + parseInt(c, 16));
    assert.ok(face.length > 0, 'the face has tones of its own');
    for (const ink of face) {
      assert.ok(count(front, ink) > 0, `tone ${ink} on the face`);
      assert.equal(count(back, ink), 0, `tone ${ink} seen from behind`);
    }
    assert.equal(count(front, THEME.HOLLY), 0);
    assert.ok(count(back, THEME.HOLLY, [140, 0, SHOW_W, 80]) > 10, 'z above the head');
  }
  {
    // Outro: the ring carries the Song tag and is full before Ready
    const fb = frame(), full = frame();
    const ring = SCENE_K.OUTRO_SLEEP_MS + SCENE_K.SPIRAL_MS;
    drawer.outro(fb, ring + 300, 4, 'JAZZ');
    assert.ok(count(fb, THEME.HOLLY) > 0, 'an arc');
    assert.ok(count(fb, THEME.STONE) > 0, 'not full yet');
    assert.ok(count(fb, THEME.SNOW, [0, 56, SHOW_W, 100]) > 30, 'the tag');
    drawer.outro(fb, SCENE_K.OUTRO_MS - 100, 4, 'JAZZ');
    drawer.loading(full, 65535, 'JAZZ');
    same(fb, full, 'the full ring');
  }
});
