/**
 * @file parity.test.mjs
 * @brief The App's mirrors of beat.c, show.c, scene.c and input.c must match the C core on
 *        every vector: beat position, rig, shadow, a hash of the whole 240 x 320 frame, the
 *        Palette (which style.css must carry too), the Scenes' constants, poses and ring arcs,
 *        and the kit's tilt, USER button, stall clock and show_update_in frames.
 *
 * vectors.txt comes from gen_vectors.c; set VECTORS=<file> to check a denser dump.
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { BeatLocator } from '../js/beat.js';
import { showRig, showShadow, knownMeter, NODES, showGlow, showNotes, showIn, showUpdateIn, createShow, parseArt, rasterize, rasterizeAfter, frameHash, paletteOf, THEME, SHOW_K, NOTE_ART, SHOW_W, SHOW_H, ART_W, ART_HEAD_H } from '../js/show.js';
import * as input from '../js/input.js';
import { scenePose, sceneRingQ16, sceneOutroRingQ16, sceneOutroSunkQ8, SCENE, SCENE_K } from '../js/scene.js';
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

test('scene_pose and scene_ring_q16 match the C core', () => {
  {
    // Scene_pose matches at sampled times, and over one whole period plus the wrap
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
  }
  {
    // Scene_ring_q16 matches at the edges and over a dense grid
    for (const [t, b, cap, q] of tagged.ring.map((f) => f.map(Number))) assert.equal(sceneRingQ16(t, b, cap), q, `ring t=${t} buffered=${b} cap=${cap}`);
    // The digest walks caps, then t, then buffered, as gen_vectors.c does
    let h = 0x811c9dc5;
    for (const cap of [65536, 40000, 1]) for (let t = 0; t < 3100; t += 13) for (let b = 0; b < 70000; b += 997) h = fnvI32(h, sceneRingQ16(t, b, cap));
    assert.equal(h, Number(tagged.ringsum[0][0]));
  }
});

test('the Outro: its ring and its sinking footer box at every ms, and the stage after the music pixel for pixel', () => {
  let h = 0x811c9dc5;
  for (let t = 0; t <= 4000; t++) h = fnvI32(h, sceneOutroRingQ16(t));
  assert.equal(fnvI32(h, sceneOutroRingQ16(4294967295)), Number(tagged.outroring[0][0]));
  h = 0x811c9dc5;
  for (let t = 0; t <= 4000; t++) h = fnvI32(h, sceneOutroSunkQ8(t));
  assert.equal(fnvI32(h, sceneOutroSunkQ8(4294967295)), Number(tagged.outrosunk[0][0]));
  const fb = new Uint8Array(SHOW_W * SHOW_H), frames = {};
  for (const [meter, back, t, fnv] of tagged.after.map((f) => f.map(Number))) {
    rasterizeAfter(fb, art, scenePose(SCENE.OUTRO, t).rig, meter, !!back, false, sceneOutroSunkQ8(t));
    assert.equal(frameHash(fb), fnv, `M=${meter} t=${t}`);
    (frames[t] ??= new Set()).add(fnv);
  }
  // 2 to 7 dots make six frames (an unknown Meter keeps two, as 2/4 does) until the box has taken them down
  assert.equal(tagged.after.length, 72);
  assert.deepEqual(Object.entries(frames).map(([t, f]) => [Number(t), f.size]), [[0, 6], [299, 6], [300, 6], [600, 6], [800, 1], [1300, 1], [1700, 1], [2199, 1], [2200, 1]]);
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

/* ---------------------------------------------------------------- the kit's inputs (F7, F8) */

/** One step of the 32-bit LCG gen_vectors.c uses for its random walks. */
const lcg = (x) => (Math.imul(x, 1664525) + 1013904223) >>> 0;
const num = (rows) => rows.map((f) => f.map(Number));

test('input.js carries every input.h constant', () => {
  const c = Object.fromEntries(tagged.inputconsts[0].map((kv) => kv.split('=')).map(([k, v]) => [k, Number(v)]));
  for (const [k, v] of Object.entries(c)) assert.equal(input[k], v, k);
});

test('tilt matches the C core: steps, edges, random walks, lean table', () => {
  {
    // Tilt_step, tilt_mdeg and tilt_lean match step by step, at the edges and on a swing
    let seq = -1, t = null;
    for (const [s, rate, dt, udeg, panic, mdeg, lean] of num(tagged.tilt)) {
      // A new run starts from a level kit
      if (s !== seq) { seq = s; t = input.createTilt(); }
      input.tiltStep(t, rate, dt);
      assert.deepEqual([t.udeg, +t.panic, input.tiltMdeg(t), input.tiltLean(t)], [udeg, panic, mdeg, lean], `tilt seq ${s} rate ${rate} dt ${dt}`);
    }
    assert.ok(tagged.tilt.length > 200);
  }
  {
    // Tilt matches over long random walks
    for (const [seed, steps, want, udeg] of num(tagged.tiltwalk)) {
      let x = seed, h = 0x811c9dc5;
      const t = input.createTilt();
      for (let i = 0; i < steps; i++) {
        // Two draws per step, as in gen_vectors.c: a mode and rate, then dt
        const a = (x = lcg(x)), b = (x = lcg(x));
        const rate = (a & 3) === 0 ? ((a >>> 8) % 5001) - 2500 : (a & 3) === 3 ? 0 : ((a >>> 8) % 1000001) - 500000;
        input.tiltStep(t, rate, b % 121);
        h = fnvI32(fnvI32(fnvI32(h, t.udeg), +t.panic), input.tiltLean(t));
      }
      assert.equal(t.udeg, udeg, `tiltwalk ${seed} end`);
      assert.equal(h, want, `tiltwalk ${seed} digest`);
    }
  }
  {
    // Tilt_lean matches at the table nodes and over the whole range, and never gives -0
    for (const [udeg, mdeg, lean] of num(tagged.lean)) {
      const t = { udeg, panic: false };
      assert.equal(input.tiltMdeg(t), mdeg, `mdeg at ${udeg}`);
      assert.equal(input.tiltLean(t), lean, `lean at ${udeg}`);
    }
    let h = 0x811c9dc5;
    for (let v = -30000000; v <= 30000000; v += 333) {
      const t = { udeg: v, panic: false };
      h = fnvI32(fnvI32(h, input.tiltMdeg(t)), input.tiltLean(t));
    }
    assert.equal(h, Number(tagged.leansum[0][0]));
    // Small negative angles cut to 0, not -0
    assert.ok(Object.is(input.tiltLean({ udeg: -1000 }), 0));
    assert.ok(Object.is(input.tiltMdeg({ udeg: -999 }), 0));
  }
});

test('button_step matches the C core: set runs and random walks', () => {
  {
    // Button_step matches on clean, bouncing, slow, edge, frozen and wrapping runs
    let seq = -1, b = null;
    for (const [s, raw, dt, ret, down, held] of num(tagged.button)) {
      // A new run starts released
      if (s !== seq) { seq = s; b = input.createButton(); }
      const r = input.buttonStep(b, !!raw, dt);
      assert.deepEqual([+r, +b.down, b.held], [ret, down, held], `button seq ${s} raw ${raw} dt ${dt}`);
    }
  }
  {
    // Button_step matches over long random walks
    for (const [seed, steps, presses, want] of num(tagged.buttonwalk)) {
      let x = seed, h = 0x811c9dc5, n = 0, level = false;
      const b = input.createButton();
      for (let i = 0; i < steps; i++) {
        // The level flips about every 16 readings; polls every 0..6 ms, now and then 50 ms
        const a = (x = lcg(x));
        if ((a >>> 4) % 16 === 0) level = !level;
        const dt = (a >>> 20) % 97 === 0 ? 50 : (a >>> 12) % 7;
        const r = input.buttonStep(b, level, dt);
        n += r;
        h = fnvI32(fnvI32(fnvI32(h, +r), +b.down), b.held);
      }
      assert.equal(n, presses, `buttonwalk ${seed} presses`);
      assert.equal(h, want, `buttonwalk ${seed} digest`);
    }
  }
});

test('stall_step matches the C core: set runs and random walks', () => {
  {
    // Stall_step matches at the 1,200 ms edge, past it, through the fall, at 33 ms polls and with no time passing
    let seq = -1, s = null;
    for (const [q, stalled, dt, ret, ms] of num(tagged.stall)) {
      // A new run starts with a running song
      if (q !== seq) { seq = q; s = input.createStall(); }
      const r = input.stallStep(s, !!stalled, dt);
      assert.deepEqual([r, s.ms], [ret, ms], `stall seq ${q} stalled ${stalled} dt ${dt}`);
    }
    assert.ok(tagged.stall.length > 50);
  }
  {
    // Stall_step matches over long random walks
    for (const [seed, steps, glares, want] of num(tagged.stallwalk)) {
      let x = seed, h = 0x811c9dc5, n = 0, stalled = false;
      const s = input.createStall();
      for (let i = 0; i < steps; i++) {
        // The song stops or runs again about one reading in 8; gaps of 0..40 ms, now and then 2 s
        const a = (x = lcg(x));
        if ((a >>> 4) % 8 === 0) stalled = !stalled;
        const dt = (a >>> 20) % 61 === 0 ? 2000 : (a >>> 12) % 41;
        const r = input.stallStep(s, stalled, dt);
        n += r;
        h = fnvI32(fnvI32(h, r), s.ms);
      }
      assert.equal(n, glares, `stallwalk ${seed} glares`);
      assert.equal(h, want, `stallwalk ${seed} digest`);
    }
  }
});

test('show_update_in matches the C core: frames and redraws', () => {
  {
    // Show_update_in: lean, startled face and stall draw the same frame as the C core
    const fb = new Uint8Array(SHOW_W * SHOW_H);
    for (const [meter, n, lean, panic, stall, ret, fnv] of num(tagged.showin)) {
      // A fresh show_t in C draws every line, so each one is a full frame
      assert.equal(ret, 1);
      const p = new BeatLocator({ marks, sampleRate: 22050, meter, firstDownbeat: 0 }).locate(n);
      assert.equal(showUpdateIn(createShow(), fb, art, p, meter, { lean, panic: !!panic, stall }), true);
      assert.equal(frameHash(fb), fnv, `showin M=${meter} n=${n} lean=${lean} panic=${panic} stall=${stall}`);
    }
    assert.equal(tagged.showin.length, 7 * 4 * 11);
  }
  {
    // Show_update_in remembers what it drew: no redraw, and a stall stays stiff
    const fb = new Uint8Array(SHOW_W * SHOW_H);
    let seq = -1, s = null, redraws = 0, skips = 0;
    for (const [q, meter, n, lean, panic, stall, ret, fnv] of num(tagged.showseq)) {
      // One show_t per run, as in gen_vectors.c; a skipped redraw leaves the last frame in fb
      if (q !== seq) { seq = q; s = createShow(); }
      const p = new BeatLocator({ marks, sampleRate: 22050, meter, firstDownbeat: 0 }).locate(n);
      const r = showUpdateIn(s, fb, art, p, meter, { lean, panic: !!panic, stall });
      const at = `showseq ${q} M=${meter} n=${n} lean=${lean} panic=${panic} stall=${stall}`;
      assert.equal(+r, ret, `redraw at ${at}`);
      assert.equal(frameHash(fb), fnv, `frame at ${at}`);
      if (r) redraws++; else skips++;
    }
    // The script has both outcomes, so neither rule passes by never firing
    assert.ok(redraws > 0 && skips > 0);
  }
});

test('the LED sign matches the C core: frames, Flips, and dark in the Outro', () => {
  {
    // The LED sign: every Meter, tag, position and stall draws the same frame as the C core
    const fb = new Uint8Array(SHOW_W * SHOW_H), frames = new Set();
    for (const [meter, tag, n, stall, ret, fnv] of tagged.sign.map(([m, t, ...rest]) => [Number(m), t, ...rest.map(Number)])) {
      // A fresh show_t with the tag set, as the caller does before the Dance's first frame
      assert.equal(ret, 1);
      const p = new BeatLocator({ marks, sampleRate: 22050, meter, firstDownbeat: 0 }).locate(n);
      assert.equal(showUpdateIn(createShow(tag), fb, art, p, meter, { lean: 0, panic: false, stall }), true);
      assert.equal(frameHash(fb), fnv, `sign M=${meter} tag=${tag} n=${n} stall=${stall}`);
      frames.add(fnv);
    }
    // 7 Meters, 3 tags, 5 positions, 3 stalls, and no two cases alike by accident
    assert.equal(tagged.sign.length, 7 * 3 * 5 * 3);
    assert.ok(frames.size > 7 * 3 * 3 * 2, `${frames.size} different frames`);
  }
  {
    // The LED sign moves Flip by Flip only: one show_t through 40 positions in a row
    const fb = new Uint8Array(SHOW_W * SHOW_H), s = createShow('PINE');
    let redraws = 0;
    for (const [n, ret, beat, flip, fnv] of num(tagged.signseq)) {
      const p = new BeatLocator({ marks, sampleRate: 22050, meter: 4, firstDownbeat: 0 }).locate(n);
      assert.deepEqual([p.beat, p.flip], [beat, flip], `position at n=${n}`);
      assert.equal(+showUpdateIn(s, fb, art, p, 4, null), ret, `redraw at n=${n}`);
      assert.equal(frameHash(fb), fnv, `frame at n=${n}`);
      redraws += ret;
    }
    assert.ok(redraws > 5 && redraws < 40, `${redraws} redraws`);
  }
  {
    // The Outro keeps the LED sign hanging dark, no light
    const fb = new Uint8Array(SHOW_W * SHOW_H);
    for (const [meter, back, t, fnv] of num(tagged.signafter)) {
      rasterizeAfter(fb, art, scenePose(SCENE.OUTRO, t).rig, meter, !!back, true, sceneOutroSunkQ8(t));
      assert.equal(frameHash(fb), fnv, `signafter M=${meter} t=${t}`);
    }
    assert.equal(tagged.signafter.length, 8);
  }
});

test('show_in_t: no input is the plain frame, lean wraps like C, the extra faces fit', () => {
  assert.deepEqual(showIn(null), { lean: 0, panic: false, stall: 0 });
  // int16_t lean and uint8_t stall wrap like C
  assert.deepEqual(showIn({ lean: 32768, panic: 1, stall: 256 + 7 }), { lean: -32768, panic: true, stall: 7 });
  // All zeros draws show_update's frame
  const f0 = new Uint8Array(SHOW_W * SHOW_H), f1 = new Uint8Array(SHOW_W * SHOW_H);
  rasterize(f0, art, null, 3, null);
  rasterize(f1, art, null, 3, { lean: 0, panic: false, stall: 0 });
  assert.equal(frameHash(f0), frameHash(f1));
  // The startled and the glaring face: same geometry as the calm one
  for (const head of [art.headPanic, art.headSulk]) {
    assert.equal(head?.length, ART_HEAD_H);
    for (const row of head) assert.equal(row.length, ART_W);
  }
  // A header without them still parses, and then the calm face stays
  const old = readFileSync(new URL('../../Src/art/damdam.h', import.meta.url), 'utf8').replace(/static const char ART_HEAD_(PANIC|SULK)[\s\S]*?\};/g, '');
  const a = parseArt(old), f2 = new Uint8Array(SHOW_W * SHOW_H);
  assert.equal(a.headPanic, null);
  assert.equal(a.headSulk, null);
  rasterize(f1, a, null, 4, { lean: 0, panic: true, stall: 0 });
  rasterize(f2, a, null, 4, null);
  assert.equal(frameHash(f1), frameHash(f2));
});
