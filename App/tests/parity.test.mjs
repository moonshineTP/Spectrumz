/**
 * @file parity.test.mjs
 * @brief The App's mirrors of beat.c, show.c and scene.c must match the C core on every
 *        vector: beat position, rig, shadow, a hash of the whole 240 x 320 frame, the Palette
 *        (which style.css must carry too), and the Scenes' constants, poses and ring arcs.
 *
 * vectors.txt comes from gen_vectors.c; set VECTORS=<file> to check a denser dump.
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { BeatLocator } from '../js/beat.js';
import { showRig, showShadow, knownMeter, NODES, showGlow, showNotes, parseArt, rasterize, frameHash, paletteOf, THEME, SHOW_K, NOTE_ART, SHOW_W, SHOW_H } from '../js/show.js';
import { scenePose, sceneRingQ16, SCENE_K } from '../js/scene.js';
import { HOLD_SAMPLES } from '../js/ring.js';
import { SAMPLE_RATE } from '../js/spz.js';

const file = process.env.VECTORS ?? new URL('./vectors.txt', import.meta.url);
const lines = readFileSync(file, 'utf8').trim().split(/\r?\n/);
// Tagged lines ("marks", "palette", "consts", "pose", ...) by tag; untagged lines are show cases
const tagged = {};
const cases = [];
for (const line of lines) {
  const m = /^([a-z]+) (.*)$/.exec(line);
  if (m) (tagged[m[1]] ??= []).push(m[2].split(' '));
  else cases.push(line);
}
const marks = Uint32Array.from(tagged.marks[0].map(Number));
const cPalette = tagged.palette[0].map((h) => parseInt(h, 16));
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
    const r = showRig(p, meter);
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

/** Folds one int32 into an FNV-1a hash as 4 bytes, little-endian (fnv_i32 in gen_vectors.c). */
const fnvI32 = (h, v) => {
  for (let k = 0; k < 4; k++) h = Math.imul(h ^ ((v >>> (8 * k)) & 0xff), 0x01000193) >>> 0;
  return h;
};

/** The scene_pose fields in gen_vectors.c's print order. */
const poseFields = (p) => [p.rig.body.x, p.rig.body.y, p.rig.body.lean, p.rig.head.x, p.rig.head.y, ...p.z.flatMap((z) => [z.x, z.y, z.zoomQ6, z.slot, +z.on]), +p.wordZ];

test('SCENE_K carries every scene.h constant, and HOLD_SAMPLES follows SCENE_HOLE_MIN_MS', () => {
  const c = Object.fromEntries(tagged.consts[0].map((kv) => kv.split('=')).map(([k, v]) => [k, Number(v)]));
  assert.deepEqual({ ...SCENE_K }, c);
  // The Board ảo's silent wait is the Hole's minimum, in samples at the only rate
  assert.equal(HOLD_SAMPLES, (c.HOLE_MIN_MS * SAMPLE_RATE) / 1000);
});

test('scene_pose matches at sampled times, and over one whole period plus the wrap', () => {
  // Sampled lines: every field, so a failure names the time
  for (const [s, t, ...want] of tagged.pose.map((f) => f.map(Number))) assert.deepEqual(poseFields(scenePose(s, t)), want, `scene ${s} t=${t}`);
  assert.ok(tagged.pose.length > 500);
  // Digests: t = 0..IDLE_PERIOD_MS - 1, then 30000, 31499 and 2^32 - 1, as gen_vectors.c walks them
  const ts = [...Array(SCENE_K.IDLE_PERIOD_MS).keys(), 30000, 31499, 4294967295];
  for (const [s, want] of tagged.posesum.map((f) => f.map(Number))) {
    let h = 0x811c9dc5;
    for (const t of ts) for (const v of poseFields(scenePose(s, t))) h = fnvI32(h, v);
    assert.equal(h, want, `posesum of scene ${s}`);
  }
});

test('scene_ring_q16 matches at the edges and over a dense grid', () => {
  for (const [t, b, cap, q] of tagged.ring.map((f) => f.map(Number))) assert.equal(sceneRingQ16(t, b, cap), q, `ring t=${t} buffered=${b} cap=${cap}`);
  // The digest walks caps, then t, then buffered, as gen_vectors.c does
  let h = 0x811c9dc5;
  for (const cap of [65536, 40000, 1]) for (let t = 0; t < 3100; t += 13) for (let b = 0; b < 70000; b += 997) h = fnvI32(h, sceneRingQ16(t, b, cap));
  assert.equal(h, Number(tagged.ringsum[0][0]));
});

test('SHOW_K, the note art and the glow line match show.h and show.c', () => {
  const c = Object.fromEntries(tagged.showconsts[0].map((kv) => kv.split('=')).map(([k, v]) => [k, Number(v)]));
  assert.deepEqual({ ...SHOW_K }, c);
  assert.deepEqual(NOTE_ART.flat(), tagged.noteart[0].map((h) => parseInt(h, 16)));
  // The glow digest walks the band with 4 rows and 2 columns of margin, as gen_vectors.c does
  let h = 0x811c9dc5;
  for (let y = SHOW_K.GLOW_Y - 4; y < SHOW_K.GLOW_Y + SHOW_K.GLOW_H + 4; y++) for (let x = -2; x < SHOW_W + 2; x++) h = fnvI32(h, showGlow(x, y));
  assert.equal(h, Number(tagged.glowsum[0][0]));
});

test('show_notes matches field by field at sampled beat positions', () => {
  // A fresh locator per line: each notes line names its own (Meter, Downbeat, n)
  for (const [meter, fd, n, ...want] of tagged.notes.map((f) => f.map(Number))) {
    const p = new BeatLocator({ marks, sampleRate: 22050, meter, firstDownbeat: fd }).locate(n);
    const got = showNotes(p, meter).flatMap((x) => [x.x, x.y, x.glyph, x.slot, +x.on]);
    assert.deepEqual(got, want, `notes at M=${meter} fd=${fd} n=${n}`);
  }
  assert.ok(tagged.notes.length > 100);
});

test('Dance path: Flip 0 of every beat is that beat\'s Node, and Meters outside 2..7 dance as unknown', () => {
  for (const meter of [0, 2, 3, 4, 5, 6, 7]) {
    const m = meter || 2;
    for (let beat = 0; beat < 2 * m; beat++) {
      // On the beat itself (Flip 0) the curve stands exactly on the Node; the head within its slack
      const p = { beat, count: beat, flip: 0, flips: 4, barBeat: meter ? beat % m : -1 };
      const node = NODES[meter][meter ? beat % m : beat & 1];
      const r = showRig(p, meter);
      const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));
      assert.deepEqual([r.body.x, r.body.y, r.body.lean, r.head.x, r.head.y],
        [node[0], node[1], node[2], clamp(node[3], -12, 12), clamp(node[4], -12, 6)], `M=${meter} beat ${beat}`);
    }
  }
  // 1, 8 and anything else draw the unknown Meter's Dance
  const p = { beat: 5, count: 5, flip: 1, flips: 3, barBeat: 0 };
  for (const odd of [1, 8, 9, 255]) {
    assert.equal(knownMeter(odd), 0);
    assert.deepEqual(showRig(p, odd), showRig({ ...p, barBeat: -1 }, 0));
  }
});
