/**
 * @file parity.test.mjs
 * @brief The App's mirrors of beat.c and show.c must match the C core on every vector:
 *        beat position, rig, shadow, a hash of the whole 240 x 320 frame, and the Palette,
 *        which style.css must carry too.
 *
 * vectors.txt comes from gen_vectors.c; set VECTORS=<file> to check a denser dump.
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { BeatLocator } from '../js/beat.js';
import { showRig, showDance, showShadow, parseArt, rasterize, frameHash, paletteOf, THEME, SHOW_W, SHOW_H } from '../js/show.js';

const file = process.env.VECTORS ?? new URL('./vectors.txt', import.meta.url);
const lines = readFileSync(file, 'utf8').trim().split(/\r?\n/);
// Header lines: the Beat marks, then the C Palette
const marks = Uint32Array.from(lines[0].split(' ').slice(1).map(Number));
const cPalette = lines[1].split(' ').slice(1).map((h) => parseInt(h, 16));
const cases = lines.slice(2);
// The same art the firmware compiles
const art = parseArt(readFileSync(new URL('../../Src/art/damdam.h', import.meta.url), 'utf8'));

test('the Palette matches show_palette, and style.css carries the Theme slots', () => {
  assert.deepEqual([...paletteOf(art)], cPalette);
  // Each Theme name is a CSS variable whose value is that slot's colour
  const css = readFileSync(new URL('../style.css', import.meta.url), 'utf8');
  for (const [name, slot] of Object.entries(THEME)) {
    const m = new RegExp(`--${name.toLowerCase()}:\\s*#([0-9a-f]{6})`, 'i').exec(css);
    assert.ok(m, `style.css has no --${name.toLowerCase()}`);
    assert.equal(parseInt(m[1], 16), cPalette[slot], `--${name.toLowerCase()} differs from slot ${slot}`);
  }
});

test('back view: same geometry, head silhouette unchanged, body only gains the tail', () => {
  const opaque = (row) => [...row].map((ch) => ch !== '.');
  assert.ok(art.headBack && art.bodyBack, 'damdam.h has no back view');
  // Every pixel is a tone digit of the art Palette, or transparent
  for (const row of [...art.headBack, ...art.bodyBack]) assert.match(row, /^[0-9a-d.]+$/);
  // The back head covers exactly the front head's pixels, so each body pairs with either head
  art.head.forEach((row, y) => assert.deepEqual(opaque(art.headBack[y]), opaque(row), `head row ${y}`));
  // The back body keeps every front body pixel and only adds (the tail)
  let added = 0;
  art.body.forEach((row, y) => {
    const front = opaque(row), back = opaque(art.bodyBack[y]);
    front.forEach((on, x) => { if (on) assert.ok(back[x], `body row ${y} lost x=${x}`); else if (back[x]) added++; });
  });
  assert.ok(added > 0, 'no tail');
  // A header from before the back view still parses, without it
  const old = readFileSync(new URL('../../Src/art/damdam.h', import.meta.url), 'utf8').replace(/static const char ART_(HEAD|BODY)_BACK[\s\S]*?\};/g, '');
  const a = parseArt(old);
  assert.equal(a.headBack, null);
  assert.equal(a.bodyBack, null);
});

test('beat_locate, show_rig, show_shadow and show_update match the C core', () => {
  const fb = new Uint8Array(SHOW_W * SHOW_H);
  let locator = null, key = '', checked = 0;
  for (const line of cases) {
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
