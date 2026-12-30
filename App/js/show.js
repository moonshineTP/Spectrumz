/**
 * @file show.js
 * @brief Dam Dam on a 240 x 320 canvas: a mirror of Src/core/show.c for the Board ảo.
 *
 * The choreography (NODES, curve, showRig; isin for the notes), the shadow and the L8 raster are
 * copied term for term from show.c. tests/parity.test.mjs checks the rig, the shadow and a
 * hash of every whole frame against what the C code prints.
 * The art is not copied: loadArt() reads Src/art/damdam.h itself, so the cat has one
 * source of truth.
 */

import { STALL_DONE } from './input.js';

export const SHOW_W = 240;
export const SHOW_H = 320;

/* ---------------------------------------------------------------- choreography */

/* The Dance path (docs/scenes.md, NODES in show.c): a bar of M beats has M Nodes, one pose
 * per beat, reached on that beat's Flip 0; between two beats every column follows a cubic
 * curve through the Nodes around it, and body y adds a hop. Columns: body x, body y, lean,
 * head x, head y, hop, in pixels at ZOOM. Row 0 is the unknown Meter (two Nodes in turn). */
export const NODES = Object.freeze([
  // unknown Meter: Hào Hứng with no Downbeat, by the parity of the beat count
  [[-2, 0, -3, 0, 4, 14], [2, 0, 3, 0, -8, 14]],
  null,
  // Vô Tư
  [[-3, 3, -5, -12, 2, 6], [3, 0, 5, 12, -3, 3]],
  // Du Dương
  [[0, 5, 0, -9, 4, 0], [4, -2, 12, 8, -3, 0], [-4, -2, -12, 2, -3, 0]],
  // Hào Hứng
  [[0, 3, 0, 0, 6, 21], [-4, 0, -6, -5, -9, 14], [4, 1, 6, 5, 4, 17], [0, 0, 0, 0, -11, 14]],
  // 3 + 2: Du Dương, then Vô Tư
  [[0, 5, 0, -9, 4, 0], [4, -2, 12, 8, -3, 0], [-4, -2, -12, 2, -3, 5], [-3, 3, -5, -12, 2, 6], [3, 0, 5, 12, -3, 3]],
  // 3 + 3: Du Dương to the right, then to the left
  [[0, 5, 0, -9, 4, 0], [2, 0, 7, 0, -1, 0], [4, -3, 12, 8, -4, 0], [0, 4, 0, 9, 3, 0], [-2, 0, -7, 0, -1, 0], [-4, -3, -12, -8, -4, 0]],
  // 2 + 2 + 3: Vô Tư twice, then Du Dương
  [[-3, 5, -5, -12, 4, 8], [3, 0, 5, 12, -3, 3], [-2, 3, -3, -8, 2, 5], [2, 0, 3, 8, -3, 3], [0, 4, 0, -9, 4, 0], [4, -2, 12, 8, -3, 0], [-4, -2, -12, 2, -3, 5]],
].map((m) => m && Object.freeze(m.map((n) => Object.freeze(n)))));
const METER_MIN = 2, METER_MAX = 7;

/** The Dance of each Meter, for the page; the Board draws no name. */
const DANCE_NAMES = Object.freeze({ 0: 'Hào Hứng', 2: 'Vô Tư', 3: 'Du Dương', 4: 'Hào Hứng', 5: 'Du Dương + Vô Tư', 6: 'Du Dương hai bên', 7: 'Vô Tư + Vô Tư + Du Dương' });
/** How the page writes each Meter. */
export const METER_LABEL = Object.freeze({ 2: '2/4', 3: '3/4', 4: '4/4', 5: '5/4', 6: '6/8', 7: '7/8' });

/**
 * A Meter with a Dance of its own, else 0 (known_meter): 2..7 stay, anything else is unknown.
 * @param {number} meter M
 * @returns {number} M or 0
 */
export function knownMeter(meter) {
  return meter >= METER_MIN && meter <= METER_MAX ? meter : 0;
}

/**
 * How many Nodes the Dance of a known Meter (or 0) has (node_count): one per beat, or the two an
 * unknown Meter takes in turn.
 * @param {number} meter M or 0, already through knownMeter
 * @returns {number} Nodes, also the footer's dots
 */
export function nodeCount(meter) {
  return meter || 2;
}

/**
 * The Node this beat dances to (node_of): its place in the bar, or without a Meter the parity of
 * its count. The rig and the lit dot both take it, so they cannot disagree.
 * @param {{barBeat: number, count: number}} p Beat position
 * @param {number} meter M or 0, already through knownMeter
 * @returns {number} Node index
 */
export function nodeOf(p, meter) {
  return meter ? p.barBeat % meter : p.count & 1;
}

/**
 * The Dance's name for a Meter, as the page shows it.
 * @param {number} meter M or 0
 * @returns {string} name
 */
export function danceName(meter) {
  return DANCE_NAMES[knownMeter(meter)];
}

/**
 * One column between Nodes B (this beat) and C (the next), A before and D after them, at t in
 * 1/1024 of the beat (curve): the cubic through the Nodes, minus the hop's parabola, as one
 * numerator over 2^31 rounded once, halves away from zero. Every product stays below 2^53, so
 * plain numbers are exact here and no bit operator may touch them.
 * @param {number} a Node before
 * @param {number} b Node of this beat
 * @param {number} c Node of the next beat
 * @param {number} d Node after
 * @param {number} hop jump height, px (body y only)
 * @param {number} t beat phase, 0..1023
 * @returns {number} the column's value, px at ZOOM
 */
function curve(a, b, c, d, hop, t) {
  const n = 2 * b * 2 ** 30 + (c - a) * t * 2 ** 20 + (2 * a - 5 * b + 4 * c - d) * t * t * 2 ** 10 +
    (3 * b - a - 3 * c + d) * t * t * t - 4 * hop * t * (1024 - t) * 2 ** 11;
  // round_div(n, 2^31); the small quotient may take | 0, which also turns -0 into 0
  return Math.trunc((n + (n < 0 ? -(2 ** 30) : 2 ** 30)) / 2 ** 31) | 0;
}

/* sin(pi/2 * i/64) in Q14, i = 0..64: one quarter wave (SINQ in show.c), for the notes. */
const SINQ = [
  0, 402, 804, 1205, 1606, 2006, 2404, 2801, 3196, 3590, 3981, 4370, 4756,
  5139, 5520, 5897, 6270, 6639, 7005, 7366, 7723, 8076, 8423, 8765, 9102, 9434,
  9760, 10080, 10394, 10702, 11003, 11297, 11585, 11866, 12140, 12406, 12665, 12916, 13160,
  13395, 13623, 13842, 14053, 14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426, 15557,
  15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379, 16384,
];

/**
 * sin(2 pi t) in Q14 for t in Q16 of a cycle, 256 steps per cycle.
 * @param {number} t turn, Q16
 * @returns {number}
 */
function isin(t) {
  // Fold the quarter wave into the four quadrants
  const i = (t >>> 8) & 0xff, q = i >> 6, k = i & 63;
  const v = q & 1 ? SINQ[64 - k] : SINQ[k];
  return q & 2 ? -v : v;
}

/* Art geometry from damdam.h, at the 3x zoom show.c uses. */
export const ZOOM = 3, ART_W = 64, ART_H = 72, ART_HEAD_H = 48, ART_BODY_Y = 34, ART_BODY_H = 38;
const SLACK_X = 4 * ZOOM, SLACK_UP = 4 * ZOOM, SLACK_DOWN = 2 * ZOOM;
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);

/**
 * Rig pose at one Flip, sampled at Beat phase j/k (show_rig): the Nodes around this beat in
 * the closed bar, one curve per column.
 * @param {import('./beat.js').BeatPos | null} p beat position, null for the rest pose
 * @param {number} meter M or 0; outside 2..7 counts as unknown
 * @returns {{body:{x:number,y:number,lean:number}, head:{x:number,y:number,lean:number}}}
 */
export function showRig(p, meter) {
  const r = { body: { x: 0, y: 0, lean: 0 }, head: { x: 0, y: 0, lean: 0 } };
  // Outside the Beat map the cat stands still
  if (!p) return r;
  // The Nodes around this beat; without a Meter two Nodes take turns by the beat count's parity
  const k = knownMeter(meter), m = nodeCount(k), b = nodeOf(p, k);
  const n = NODES[k], n0 = n[(b + m - 1) % m], n1 = n[b], n2 = n[(b + 1) % m], n3 = n[(b + 2) % m];
  // Sample at the Flip's own phase j/k, in 1/1024 of the beat, so every target draws the same frame
  const phi = p.flips ? Math.floor((p.flip * 65536) / p.flips) : 0, t = phi >> 6;
  const col = (i, hop = 0) => curve(n0[i], n1[i], n2[i], n3[i], hop, t);
  r.body.x = col(0);
  r.body.y = col(1, n1[5]);
  r.body.lean = col(2);
  // The curve may swing a little past a Node; the head stays inside the art's slack
  r.head.x = clamp(col(3), -SLACK_X, SLACK_X);
  r.head.y = clamp(col(4), -SLACK_UP, SLACK_DOWN);
  return r;
}

/* ---------------------------------------------------------------- art */

/** Where loadArt looks for damdam.h: Pages copy, repo checkout, then GitHub. */
export const ART_URLS = [
  'art/damdam.h',
  '../Src/art/damdam.h',
  'https://raw.githubusercontent.com/moonshineTP/Spectrumz/main/Src/art/damdam.h',
];

/**
 * Reads ART_PALETTE_LIST and the layers out of damdam.h's text: ART_HEAD and ART_BODY seen
 * from the front, ART_HEAD_BACK and ART_BODY_BACK from behind, ART_HEAD_PANIC the startled
 * face of a kit tilted past 20 degrees, ART_HEAD_SULK the glare of a stalled song (each
 * optional layer null in older headers).
 * @param {string} text the header
 * @returns {{palette: number[], head: string[], body: string[], headBack: string[] | null, bodyBack: string[] | null, headPanic: string[] | null, headSulk: string[] | null}}
 */
export function parseArt(text) {
  // Palette: the hex list after the macro name
  const pal = /#define ART_PALETTE_LIST ([^\n]+)/.exec(text);
  const palette = pal ? pal[1].split(',').map((s) => parseInt(s, 16)) : [];
  // Layers: the quoted rows inside each array initializer
  const rows = (name) => {
    const m = new RegExp(`${name}\\[[^\\]]*\\]\\[[^\\]]*\\] = \\{([\\s\\S]*?)\\};`).exec(text);
    return m ? [...m[1].matchAll(/"([^"]*)"/g)].map((x) => x[1]) : [];
  };
  const art = {
    palette,
    head: rows('ART_HEAD'), body: rows('ART_BODY'),             // seen from the front: Dance
    headBack: rows('ART_HEAD_BACK'), bodyBack: rows('ART_BODY_BACK'), // from behind: Begin, Ready's body
    headPanic: rows('ART_HEAD_PANIC'),                                // startled: tilt past 20 degrees
    headSulk: rows('ART_HEAD_SULK'),                                  // glaring: the song stalled
  };
  // A header that does not match the expected geometry is unusable
  const fits = (layer, h) => layer.length === h && layer.every((r) => r.length === ART_W);
  if (!fits(art.head, ART_HEAD_H) || !fits(art.body, ART_BODY_H) || palette.length < 14)
    throw new Error('damdam.h không đúng định dạng');
  // The back view is optional (headers before 1e6a179 lack it) but must fit when present
  const back = art.headBack.length + art.bodyBack.length;
  if (back && (!fits(art.headBack, ART_HEAD_H) || !fits(art.bodyBack, ART_BODY_H)))
    throw new Error('damdam.h: lớp nhìn từ sau không đúng định dạng');
  if (!back) art.headBack = art.bodyBack = null;
  // The startled face is optional too (headers before af80eab lack it) but must fit when present
  if (art.headPanic.length && !fits(art.headPanic, ART_HEAD_H)) throw new Error('damdam.h: mặt giật mình không đúng định dạng');
  if (!art.headPanic.length) art.headPanic = null;
  if (art.headSulk.length && !fits(art.headSulk, ART_HEAD_H)) throw new Error('damdam.h: mặt cau có không đúng định dạng');
  if (!art.headSulk.length) art.headSulk = null;
  return art;
}

/**
 * Fetches and parses damdam.h from the first URL that answers.
 * @param {string[]} [urls] candidates, tried in order
 * @returns {Promise<{palette: number[], head: string[], body: string[], headBack: string[] | null, bodyBack: string[] | null}>}
 */
export async function loadArt(urls = ART_URLS) {
  // Try each source; keep the last error for the message
  let last;
  for (const u of urls) {
    try {
      const res = await fetch(u, { cache: 'no-cache' });
      if (res.ok) return parseArt(await res.text());
      last = new Error(`${u}: HTTP ${res.status}`);
    } catch (e) { last = e; }
  }
  throw last ?? new Error('không tải được damdam.h');
}

/* ---------------------------------------------------------------- layout */

/* The Theme in Palette slots 0..7, slot = rank - 1 (show_theme_t in show.h); style.css
 * carries the same eight colours as CSS variables. The cat tones start at ART_BASE. */
export const THEME = Object.freeze({ ESPRESSO: 0, MOCHA: 1, SNOW: 2, SAND: 3, STONE: 4, ASH: 5, INK: 6, HOLLY: 7 });
export const THEME_RGB = [0x2a201b, 0x3d312a, 0xfbf8f1, 0xc9b9a3, 0x907e6d, 0x6d5d4f, 0x0f0b09, 0xff6b6b];
/* Slots 8..15 fade Snow, then Holly, toward Espresso: 80, 60, 40, 20 %. An L8 pixel cannot be
 * translucent, so a fading note steps through these slots instead. */
const FADE_RGB = [0xd1cdc6, 0xa7a29b, 0x7e7671, 0x544b46, 0xd45c5b, 0xaa4d4b, 0x7f3e3b, 0x552f2b];
const ART_BASE = 16, PALETTE_SIZE = 32;

/** The glow, note and fade constants of show.h, without the SHOW_ prefix; "showconsts" locks them. */
export const SHOW_K = Object.freeze({
  GLOW_X: 60, GLOW_W: 120, GLOW_Y: 276, GLOW_H: 10, NOTES: 3, NOTE_W: 8, NOTE_H: 11, NOTE_ZOOM: 2,
  FADE_STEPS: 4, FADE_SNOW: 8, FADE_HOLLY: 12,
});

/** show_note_art: an eighth note, and the beamed pair a Downbeat sends up; MSB on the left. */
export const NOTE_ART = [
  [0x0c, 0x0e, 0x0b, 0x09, 0x09, 0x0a, 0x08, 0x78, 0xf8, 0xf8, 0x70],
  [0x3f, 0x3f, 0x21, 0x21, 0x21, 0x21, 0x21, 0xe7, 0xe7, 0xc6, 0x00],
];

/* Roles on screen, as aliases of Theme slots (the enum at the top of show.c). */
const BG = THEME.ESPRESSO, FLOOR = THEME.MOCHA, SHADOW = THEME.INK;
const DOT_ON = THEME.SNOW, DOT_OFF = THEME.STONE, DOT_DOWN = THEME.HOLLY;
const SEG_ON = THEME.SAND, SEG_OFF = THEME.ASH;

/* Screen layout from show.c: a footer stage at the bottom; the dancing cat, drawn at 2.7 screen
 * pixels per art pixel (90 % of ZOOM, user 29-12-2026), stands on the ground line above it,
 * with its shadow on that line. Rigs still count in pixels at ZOOM. */
const FOOT_W = SHOW_W / 2, FOOT_H = 34, FOOT_X = (SHOW_W - FOOT_W) / 2, FOOT_Y = SHOW_H - FOOT_H;
export const CAT_NUM = 27, CAT_DEN = 10; // SHOW_CAT_NUM / SHOW_CAT_DEN
const GROUND_Y = FOOT_Y - 27;           // feet bottom at rest, the shadow on it: the cat's height (user 30-12-2026)
const SHADOW_RX = 47, SHADOW_RY = 5;    // shadow half-axes at rest
const HEAD_FIRST = 9;                   // the head art's leftmost column; 54 mirrors it
const DOTS_Y = FOOT_Y + 12, DOT_R = 4, DOT_PITCH = 20, DOT_PITCH_LONG = 16; // 16 for 6 and 7 beats
const HEAD_GAP = 2; // px that stay free between the head and either side of the screen
const SEG_Y = FOOT_Y + 24, SEG_H = 4, SEG_W_TOTAL = 100, SEG_GAP = 2, SEG_MAX = 20;
const HEAD_LAST = ART_HEAD_H - 1;

/**
 * n / d to the nearest integer, halves away from zero (round_div), so -n gives exactly minus it.
 * @param {number} n numerator, int32
 * @param {number} d denominator, > 0
 * @returns {number} the rounded quotient, never -0
 */
export function roundDiv(n, d) {
  // C truncating division on both sides; | 0 also turns -0 into 0
  return ((n < 0 ? n - ((d / 2) | 0) : n + ((d / 2) | 0)) / d) | 0;
}

/** Screen x where canvas column c of the cat begins at rest (cat_x), c = 0..ART_W; 32 +- k mirror. */
const COL_X = Array.from({ length: ART_W + 1 }, (_, c) => SHOW_W / 2 + roundDiv((c - ART_W / 2) * CAT_NUM, CAT_DEN));
/** Screen y where canvas row r of the cat begins at rest (cat_y), r = 0..ART_H; the feet end on the ground. */
const ROW_Y = Array.from({ length: ART_H + 1 }, (_, r) => GROUND_Y + roundDiv((r - ART_H) * CAT_NUM, CAT_DEN));
export const CAT_GRID = Object.freeze({ COL_X, ROW_Y });

/**
 * A rig in screen pixels of the drawn cat, from pixels at ZOOM (on_screen): the body rounds to
 * the nearest pixel, the head's own offset cuts towards 0 so rounding never uses up the slack.
 * @param {ReturnType<typeof showRig>} rig pose at ZOOM
 * @returns {ReturnType<typeof showRig>} pose in screen pixels
 */
export function onScreen(rig) {
  const num = CAT_NUM, den = CAT_DEN * ZOOM;
  return {
    body: { x: roundDiv(rig.body.x * num, den), y: roundDiv(rig.body.y * num, den), lean: roundDiv(rig.body.lean * num, den) },
    head: { x: ((rig.head.x * num) / den) | 0, y: ((rig.head.y * num) / den) | 0, lean: 0 },
  };
}

/**
 * The cat's shadow for a pose (show_shadow): centre on the ground, shrinking as the cat rises.
 * @param {ReturnType<typeof showRig>} rig pose at ZOOM
 * @returns {{cx: number, cy: number, rx: number, ry: number}} ellipse in screen pixels
 */
export function showShadow(rig) {
  // The pose as drawn; height above the ground, a dip keeps the full shadow
  const r = onScreen(rig);
  const h = r.body.y < 0 ? -r.body.y : 0;
  // Centre under the body as the Board's rigid images place it, lean/2 included
  const cx = SHOW_W / 2 + r.body.x + Math.trunc(r.body.lean / 2);
  // The higher the hop, the smaller the shadow, never below one pixel
  const rx = Math.max(1, SHADOW_RX - Math.trunc(h / 2));
  const ry = Math.max(1, SHADOW_RY - Math.trunc(h / 8));
  return { cx, cy: GROUND_Y, rx, ry };
}

/* ---------------------------------------------------------------- glow and notes */

const GLOW_BAND = 2, GLOW_STEP = 48, GLOW_END = 3;   // rows per step, units per step, steps dimmer at the ends
const NOTE_RISE = 28, NOTE_HOP = 14, NOTE_SWING = 2; // px climbed per beat, hop over the first beat, swing
const NOTE_PATH = [{ from: SHOW_K.GLOW_X, to: 8 }, { from: SHOW_K.GLOW_X + 10, to: 26 }]; // outer, inner

/**
 * Slot of a colour after `step` fade steps: 0 is the colour itself, 1..4 its ramp (faded).
 * @param {number} full Theme slot
 * @param {number} ramp first ramp slot
 * @param {number} step 0..FADE_STEPS
 * @returns {number} Palette slot
 */
const faded = (full, ramp, step) => (step === 0 ? full : ramp + step - 1);

/**
 * Palette slot of the glow line at screen (x, y), or -1 where it does not reach (show_glow):
 * as long as the footer box, brightest on its edge at the centre, fading upward and outward.
 * @param {number} x screen x
 * @param {number} y screen y
 * @returns {number} slot or -1
 */
export function showGlow(x, y) {
  const K = SHOW_K;
  // Outside its rows, or past the ends of the box, there is no glow
  if (y < K.GLOW_Y || y >= K.GLOW_Y + K.GLOW_H || x < K.GLOW_X || x >= K.GLOW_X + K.GLOW_W) return -1;
  // One step dimmer per band upward; sideways a parabola, GLOW_END steps dimmer at the ends
  const side = x < SHOW_W / 2 ? SHOW_W / 2 - 1 - x : x - SHOW_W / 2;
  const up = K.GLOW_Y + K.GLOW_H - 1 - y, end = K.GLOW_W / 2 - 1;
  const step = Math.floor((Math.floor((up * GLOW_STEP) / GLOW_BAND) + Math.floor((side * side * GLOW_END * GLOW_STEP) / (end * end))) / GLOW_STEP);
  return step > K.FADE_STEPS ? -1 : faded(THEME.HOLLY, K.FADE_HOLLY, step);
}

/**
 * The music notes at beat position p (show_notes): one leaves the glow on every beat, hops,
 * leaps away from the cat and fades out over 3 beats. The note of beat b sits in out[b % 3].
 * @param {import('./beat.js').BeatPos | null} p beat position, null for no notes
 * @param {number} meter M or 0
 * @returns {{x: number, y: number, glyph: number, slot: number, on: boolean}[]} SHOW_K.NOTES notes
 */
export function showNotes(p, meter) {
  const K = SHOW_K;
  // Nothing flies until a launch below says so
  const out = Array.from({ length: K.NOTES }, () => ({ x: 0, y: K.GLOW_Y, glyph: 0, slot: THEME.SNOW, on: false }));
  if (!p) return out;
  meter = knownMeter(meter);
  const phi = p.flips ? Math.floor((p.flip * 65536) / p.flips) : 0;
  const life = K.NOTES * 65536, fadeFrom = life / 2;
  for (let back = 0; back < K.NOTES && back <= p.beat; back++) {
    // The note launched `back` beats ago, on beat b; its age is in Q16 beats, always >= 0
    const b = p.beat - back, age = back * 65536 + phi, n = out[b % K.NOTES];
    // A steady climb, plus one hop over the first beat; >> floors like C's arithmetic shift
    let rise = (NOTE_RISE * age) >> 16;
    if (age < 65536) rise += (NOTE_HOP * isin(age >> 1)) >> 14;
    n.y = K.GLOW_Y - rise;
    // Leap outward, then slow: 1 - (1 - age / life)^2 in Q14; swing and travel summed, then
    // truncated toward zero once, as C's int division does on the mostly negative sum
    const left = 256 - Math.floor(age / (life / 256)), gone = (65536 - left * left) >> 2;
    const { from, to } = NOTE_PATH[(b >>> 1) & 1];
    const x = from + (((NOTE_SWING * isin(age & 0xffff) + (to - from) * gone) / 16384) | 0);
    n.x = b & 1 ? SHOW_W - K.NOTE_W * K.NOTE_ZOOM - x : x;
    // A Downbeat sends a beamed pair in Holly; every other beat an eighth note in Snow
    const down = !!meter && (p.barBeat + K.NOTES * meter - back) % meter === 0;
    n.glyph = down ? 1 : 0;
    // Full colour for half its life, then one ramp step at a time
    const step = age < fadeFrom ? 0 : 1 + Math.floor(((age - fadeFrom) * K.FADE_STEPS) / (life - fadeFrom));
    n.slot = down ? faded(THEME.HOLLY, K.FADE_HOLLY, step) : faded(THEME.SNOW, K.FADE_SNOW, step);
    n.on = true;
  }
  return out;
}

/* ---------------------------------------------------------------- L8 raster */

/** Art rows as Palette indices, -1 for transparent; computed once per art object. */
const compiled = new WeakMap();

/**
 * @param {{head: string[], body: string[]}} art parsed damdam.h
 * @returns {{head: Int8Array[], body: Int8Array[]}} tone_of applied to every pixel
 */
export function compileArt(art) {
  let c = compiled.get(art);
  if (!c) {
    // tone_of: hex digit to ART_BASE + tone, '.' to -1
    const row = (s) => Int8Array.from(s, (ch) => (ch === '.' ? -1 : ART_BASE + parseInt(ch, 16)));
    c = {
      head: art.head.map(row), body: art.body.map(row),
      headBack: art.headBack?.map(row) ?? null, bodyBack: art.bodyBack?.map(row) ?? null,
      headPanic: art.headPanic?.map(row) ?? null, headSulk: art.headSulk?.map(row) ?? null,
    };
    compiled.set(art, c);
  }
  return c;
}

/**
 * Fills a clipped rectangle with one Palette index (fill_rect).
 * @param {Uint8Array} fb 240 x 320 Palette indices
 * @param {number} x left
 * @param {number} y top
 * @param {number} w width
 * @param {number} h height
 * @param {number} ink Palette index
 */
export function fillRect(fb, x, y, w, h, ink) {
  for (let r = Math.max(y, 0); r < y + h && r < SHOW_H; r++)
    for (let c = Math.max(x, 0); c < x + w && c < SHOW_W; c++) fb[r * SHOW_W + c] = ink;
}

/**
 * Fills a clipped disc (disc).
 * @param {Uint8Array} fb framebuffer
 * @param {number} cx centre x
 * @param {number} cy centre y
 * @param {number} radius radius
 * @param {number} ink Palette index
 */
function disc(fb, cx, cy, radius, ink) {
  for (let dy = -radius; dy <= radius; dy++)
    for (let dx = -radius; dx <= radius; dx++) if (dx * dx + dy * dy <= radius * radius) fillRect(fb, cx + dx, cy + dy, 1, 1, ink);
}

/**
 * Fills a clipped ellipse one row span at a time (ellipse): pixel centres tested against
 * half-axes grown by half a pixel, in doubled integers, so the caps are flat.
 * @param {Uint8Array} fb framebuffer
 * @param {number} cx centre x
 * @param {number} cy centre y
 * @param {number} rx half width
 * @param {number} ry half height
 * @param {number} ink Palette index
 */
function ellipse(fb, cx, cy, rx, ry, ink) {
  const ax = 2 * rx + 1, ay = 2 * ry + 1, lim = ax * ax * ay * ay;
  for (let dy = -ry; dy <= ry; dy++) {
    // Widest w whose pixel centre still lies inside
    let w = 0;
    while (w < rx && (2 * w + 2) * (2 * w + 2) * ay * ay + 4 * dy * dy * ax * ax <= lim) w++;
    fillRect(fb, cx - w, cy + dy, 2 * w + 1, 1, ink);
  }
}

/**
 * Draws canvas row r of one art layer, dx and dy screen pixels from its rest place
 * (draw_art_row): one block of 2 or 3 px a side per opaque pixel; transparent leaves what is behind.
 * @param {Uint8Array} fb framebuffer
 * @param {Int8Array} row compiled art row
 * @param {number} r canvas row, 0..ART_H - 1
 * @param {number} dx screen shift right
 * @param {number} dy screen shift down
 */
function artRow(fb, row, r, dx, dy) {
  const y = ROW_Y[r] + dy, h = ROW_Y[r + 1] - ROW_Y[r];
  for (let c = 0; c < ART_W; c++) if (row[c] >= 0) fillRect(fb, COL_X[c] + dx, y, COL_X[c + 1] - COL_X[c], h, row[c]);
}

/**
 * Draws the rig: body sheared about the feet, then the head hung on the ruff (draw_cat).
 * @param {Uint8Array} fb framebuffer
 * @param {{head: Int8Array[], body: Int8Array[]}} art compiled art
 * @param {ReturnType<typeof showRig>} px pose in screen pixels (onScreen), lean already clamped
 * @param {Int8Array[]} [head] head rows to draw: the calm, the startled or the glaring face
 */
function drawCat(fb, art, px, head = art.head) {
  const span = ART_H - 1 - HEAD_LAST;
  // Body rows below the ruff shear about the feet; rows behind the head move with the ruff
  for (let r = 0; r < ART_BODY_H; r++) {
    const row = ART_BODY_Y + r;
    const dist = ART_H - 1 - (row < HEAD_LAST ? HEAD_LAST : row);
    const lean = span ? Math.trunc((px.body.lean * dist) / span) : 0;
    artRow(fb, art.body[r], row, px.body.x + lean, px.body.y);
  }
  // Head on top: the ruff row's full lean plus the head's own offset
  const hx = px.body.x + px.body.lean + px.head.x;
  const hy = px.body.y + px.head.y;
  for (let r = 0; r < ART_HEAD_H; r++) artRow(fb, head[r], r, hx, hy);
}

/* ---------------------------------------------------------------- the LED sign (user, 30-12-2026) */

const SIGN_X = SHOW_K.GLOW_X, SIGN_W = SHOW_K.GLOW_W;            // as wide as the footer box
const SIGN_Y = 6, SIGN_H = 29;                                   // on two cables from the top; 2 + 2 px around 21 px of LEDs
const SIGN_CABLE_L = SIGN_X + 22, SIGN_CABLE_R = SIGN_X + SIGN_W - 24;
const SIGN_PAD = 2, SIGN_ROWS = 7 + 2 * SIGN_PAD;                // unlit LED rows above and below the text (user, 30-12-2026)
const SIGN_COLS = 56, SIGN_PITCH = 2, SIGN_LED = 1;              // 1 px LEDs 2 px apart: small text, over 9 letters
const SIGN_LX = SIGN_X + 4, SIGN_LY = SIGN_Y + 4;                // 2 px of black between the rim and the LEDs
const SIGN_GAP = 8, SIGN_STEP = 6;                               // dark columns between passes; columns per beat
const LAMP_X = SIGN_X + SIGN_W / 2, LAMP_Y = SIGN_Y + SIGN_H;    // the light comes from the sign's bottom middle
const RAY_N = 12, RAY_HALF = 896, RAY_TURN = 2112;               // 30 degrees apart; Q16 half width and turn per beat
const RAY_END = SHOW_K.GLOW_Y, RAY_NEAR = 120, RAY_FAR = 190, RAY_CORE = 80; // ray rows end; dither and core radii
const GLITTER = 60, GLITTER_NEAR = 110;                          // glints per beat; farther ones are dimmer

/** 5 x 7 LED font (SIGN_FONT): one byte per column, bit 0 on top; digits, then A to Z, then '.'. */
const SIGN_FONT = [
  '3E5149453E', '00427F4000', '4261514946', '2141454B31', '1814127F10', '2745454539', '3C4A494930', '0171090503',
  '3649494936', '064949291E', '7E1111117E', '7F49494936', '3E41414122', '7F4141221C', '7F49494941', '7F09090901',
  '3E4149497A', '7F0808087F', '00417F4100', '2040413F01', '7F08142241', '7F40404040', '7F020C027F', '7F0408107F',
  '3E4141413E', '7F09090906', '3E4151215E', '7F09192946', '4649494931', '01017F0101', '3F4040403F', '1F2040201F',
  '3F4038403F', '6314081463', '0708700807', '6151494543', '0060600000',
].map((g) => g.match(/../g).map((h) => parseInt(h, 16)));

/**
 * Column col (0..4) of ch's LED letter, bit 0 on top (sign_column); 0 for a character the font lacks.
 * @param {string} ch one character
 * @param {number} col 0..4
 * @returns {number} the column's 7 bits
 */
function signColumn(ch, col) {
  const c = ch.charCodeAt(0);
  const i = c >= 48 && c <= 57 ? c - 48 : c >= 65 && c <= 90 ? 10 + c - 65 : ch === '.' ? 36 : -1;
  return i < 0 ? 0 : SIGN_FONT[i][col];
}

/**
 * How far the sign has come at p (sign_travel): steps per beat, split evenly over its Flips; 0
 * off the map. Only the beat position moves it, so a pause freezes it.
 * @param {import('./beat.js').BeatPos | null} p beat position
 * @param {number} perBeat steps per beat
 * @returns {number} steps
 */
function signTravel(p, perBeat) {
  if (!p) return 0;
  return perBeat * p.beat + (p.flips ? Math.floor((perBeat * p.flip) / p.flips) : 0);
}

/**
 * sin(2 pi turn) in Q14 for turn in Q16, between the table's 256 steps too (sin_fine).
 * @param {number} turn Q16 of a cycle, non-negative
 * @returns {number} Q14
 */
function sinFine(turn) {
  // isin at the step below and the one above, and the straight line between them
  const i = (turn >>> 8) & 0xff, f = turn & 0xff;
  const a = isin(i << 8), b = isin(((i + 1) & 0xff) << 8);
  return a + Math.trunc(((b - a) * f) / 256);
}

/**
 * The wedge of directions lo..hi from the lamp, Q16 of a turn, 0 pointing right and a quarter
 * down (wedge_of): each edge's cos and sin once, or open at the horizontal.
 * @param {number} lo smaller direction
 * @param {number} hi larger direction
 * @returns {{rightOpen: boolean, leftOpen: boolean, rc: number, rs: number, lc: number, ls: number} | null} null when it misses the space below the lamp
 */
function wedgeOf(lo, hi) {
  if (hi <= 0 || lo >= 32768) return null;
  const rightOpen = lo <= 0, leftOpen = hi >= 32768;
  return {
    rightOpen, leftOpen,
    rc: rightOpen ? 0 : sinFine(lo + 16384), rs: rightOpen ? 1 : sinFine(lo),
    lc: leftOpen ? 0 : sinFine(hi + 16384), ls: leftOpen ? 1 : sinFine(hi),
  };
}

/**
 * The columns a wedge covers dy rows below the lamp (wedge_row).
 * @param {NonNullable<ReturnType<typeof wedgeOf>>} w the wedge
 * @param {number} dy rows below the lamp, 1 and up
 * @returns {[number, number] | null} x0 and x1, or null for none
 */
function wedgeRow(w, dy) {
  // The x of a direction a is LAMP_X + dy cos a / sin a; an open edge is the screen's side
  const x0 = Math.max(0, w.leftOpen ? 0 : LAMP_X + Math.trunc((dy * w.lc) / w.ls));
  const x1 = Math.min(SHOW_W - 1, w.rightOpen ? SHOW_W - 1 : LAMP_X + Math.trunc((dy * w.rc) / w.rs));
  return x0 <= x1 ? [x0, x1] : null;
}

/**
 * One ray of light from the lamp, centre at direction c (draw_ray): dimmer with distance,
 * brighter in its middle near the lamp.
 * @param {Uint8Array} fb framebuffer
 * @param {number} c centre direction, Q16 of a turn, may be negative
 */
function drawRay(fb, c) {
  const ray = wedgeOf(c - RAY_HALF, c + RAY_HALF);
  if (!ray) return;
  const core = wedgeOf(c - RAY_HALF / 2, c + RAY_HALF / 2);
  for (let y = LAMP_Y; y < RAY_END; y++) {
    const dy = y - LAMP_Y + 1;
    const span = wedgeRow(ray, dy);
    if (!span) continue;
    // The brighter middle only near the lamp
    const [m0, m1] = (core && dy < RAY_CORE && wedgeRow(core, dy)) || [1, 0];
    for (let x = span[0]; x <= span[1]; x++) {
      // Every pixel near the lamp, then every other one, then one in four
      const dx = x - LAMP_X, r2 = dx * dx + dy * dy;
      const on = r2 < RAY_NEAR * RAY_NEAR ? true : r2 < RAY_FAR * RAY_FAR ? ((x + y) & 1) === 0 : (x & 1) === 0 && (y & 1) === 0;
      if (on) fb[y * SHOW_W + x] = x >= m0 && x <= m1 && r2 < RAY_CORE * RAY_CORE ? SHOW_K.FADE_SNOW + 3 : FLOOR;
    }
  }
}

/**
 * The sign's light, behind everything else (sign_light): rays turning with the beat, glints that
 * change every beat, and the white glow under the sign, the floor's glow turned over.
 * @param {Uint8Array} fb framebuffer
 * @param {import('./beat.js').BeatPos | null} p beat position
 */
function signLight(fb, p) {
  // Rays 30 degrees apart, turned by the beat position; each also tried a turn back
  const turn = signTravel(p, RAY_TURN) % 65536;
  for (let i = 0; i < RAY_N; i++) {
    const c = (turn + Math.floor((i * 65536) / RAY_N)) % 65536;
    drawRay(fb, c);
    drawRay(fb, c - 65536);
  }
  // Glints from a small LCG seeded by the beat, under the sign's glow and above the floor's
  let g = (Math.imul(p ? p.beat : 0, 2654435761 | 0) + 12345) >>> 0;
  for (let i = 0; i < GLITTER; i++) {
    g = (Math.imul(g, 1664525) + 1013904223) >>> 0;
    const x = (g >>> 8) % SHOW_W;
    g = (Math.imul(g, 1664525) + 1013904223) >>> 0;
    const y = LAMP_Y + SHOW_K.GLOW_H + ((g >>> 8) % (RAY_END - LAMP_Y - SHOW_K.GLOW_H));
    const dx = x - LAMP_X, dy = y - LAMP_Y + 1;
    fb[y * SHOW_W + x] = dx * dx + dy * dy < GLITTER_NEAR * GLITTER_NEAR ? THEME.SNOW : SHOW_K.FADE_SNOW + 1;
  }
  // The glow under the sign: showGlow's rows upside down, Holly turned to Snow
  for (let y = 0; y < SHOW_K.GLOW_H; y++)
    for (let x = SIGN_X; x < SIGN_X + SIGN_W; x++) {
      const slot = showGlow(x, SHOW_K.GLOW_Y + SHOW_K.GLOW_H - 1 - y);
      if (slot >= 0) fb[(LAMP_Y + y) * SHOW_W + x] = slot === THEME.HOLLY ? THEME.SNOW : slot - SHOW_K.FADE_HOLLY + SHOW_K.FADE_SNOW;
    }
}

/**
 * The sign itself (sign_case): two cables, the case, the LEDs. Lit, they show "<tag>.SPZ"
 * coming in from the right, one letter per beat, the tag in Snow and ".SPZ" in Holly; unlit,
 * every LED is out.
 * @param {Uint8Array} fb framebuffer
 * @param {string} tag Song tag, up to 4 characters
 * @param {import('./beat.js').BeatPos | null} p beat position
 * @param {boolean} lit the LEDs are on
 */
function signCase(fb, tag, p, lit) {
  // The cables, the case's rim and its black face
  for (let y = 0; y < SIGN_Y; y++) {
    fb[y * SHOW_W + SIGN_CABLE_L] = fb[y * SHOW_W + SIGN_CABLE_R] = THEME.ASH;
    fb[y * SHOW_W + SIGN_CABLE_L + 1] = fb[y * SHOW_W + SIGN_CABLE_R + 1] = THEME.STONE;
  }
  fillRect(fb, SIGN_X, SIGN_Y, SIGN_W, SIGN_H, FLOOR);
  fillRect(fb, SIGN_X + 2, SIGN_Y + 2, SIGN_W - 4, SIGN_H - 4, THEME.INK);
  // The text and SIGN_GAP dark columns make one pass; column c shows it SIGN_COLS columns behind
  const n = Math.min(tag.length, 4), chars = n + 4, len = chars * 6 + SIGN_GAP, at0 = signTravel(p, SIGN_STEP) % len;
  for (let c = 0; c < SIGN_COLS; c++) {
    const at = (at0 + c + len - (SIGN_COLS % len)) % len, ch = Math.floor(at / 6), col = at % 6;
    const letter = ch < n ? tag[ch] : '.SPZ'[ch < chars ? ch - n : 0];
    const bits = lit && ch < chars && col < 5 ? signColumn(letter, col) : 0;
    for (let r = 0; r < SIGN_ROWS; r++) {
      // Row r shows the letter's bit r - SIGN_PAD; the SIGN_PAD rows above and below stay unlit
      const bit = r - SIGN_PAD, on = bit >= 0 && bit < 7 && ((bits >> bit) & 1) === 1;
      fillRect(fb, SIGN_LX + c * SIGN_PITCH, SIGN_LY + r * SIGN_PITCH, SIGN_LED, SIGN_LED, on ? (ch < n ? THEME.SNOW : THEME.HOLLY) : THEME.ESPRESSO);
    }
  }
}

/**
 * The kit's inputs as show_update_in reads them (show_in_t): none, or all zeros, is
 * show_update's frame; lean wraps like an int16_t, stall like a uint8_t (stall_step's 0..255).
 * @param {{lean?: number, panic?: boolean, stall?: number} | null} [input] the kit's inputs
 * @returns {{lean: number, panic: boolean, stall: number}} normalised inputs
 */
export function showIn(input) {
  if (!input) return { lean: 0, panic: false, stall: 0 };
  return { lean: (input.lean << 16) >> 16, panic: !!input.panic, stall: +input.stall & 255 };
}

/**
 * What the framebuffer shows now (show_t), from all zeros: nothing drawn yet.
 * @param {string} [tag] the Song tag on the LED sign over the cat, up to 4 characters; '' for no sign
 * @returns {{drawn: boolean, valid: boolean, beat: number, flip: number, in: {lean: number, panic: boolean, stall: number}, tag: string}}
 */
export function createShow(tag = '') {
  return { drawn: false, valid: false, beat: 0, flip: 0, in: showIn(null), tag: String(tag).slice(0, 4) };
}

/**
 * Redraws fb on a Flip or when an input changed (show_update_in). A stalled cat is stiff: once
 * something is drawn, it keeps the lean and face of the last frame, whatever the kit does.
 * @param {ReturnType<typeof createShow>} s what fb shows, updated in place
 * @param {Uint8Array} fb 240 x 320 Palette indices
 * @param {{head: string[], body: string[]}} art parsed damdam.h
 * @param {import('./beat.js').BeatPos | null} p beat position, null outside the Beat map
 * @param {number} meter M or 0
 * @param {{lean?: number, panic?: boolean, stall?: number} | null} [input] the kit's inputs
 * @returns {boolean} true when fb was drawn
 */
export function showUpdateIn(s, fb, art, p, meter, input = null) {
  // A stall keeps what was last drawn, once something was
  let now = showIn(input);
  if (now.stall && s.drawn) now = { lean: s.in.lean, panic: s.in.panic, stall: now.stall };
  // Same Flip and same inputs as last time: nothing to draw
  const valid = !!p;
  const same = s.in.lean === now.lean && s.in.panic === now.panic && s.in.stall === now.stall;
  if (s.drawn && same && s.valid === valid && (!valid || (s.beat === p.beat && s.flip === p.flip))) return false;
  Object.assign(s, { drawn: true, valid, in: now });
  if (valid) Object.assign(s, { beat: p.beat, flip: p.flip });
  rasterize(fb, art, p, meter, now, s.tag ?? '');
  return true;
}

/**
 * Draws one whole frame as show_update_in draws it from a fresh show_t, so with no memory of
 * the last frame: the Board's L8 buffer, pixel for pixel.
 * @param {Uint8Array} fb 240 x 320 Palette indices, row-major
 * @param {{head: string[], body: string[]}} art parsed damdam.h
 * @param {import('./beat.js').BeatPos | null} p beat position, null outside the Beat map
 * @param {number} meter M or 0
 * @param {{lean?: number, panic?: boolean, stall?: number} | null} [input] the kit's inputs; none draws show_update's frame
 * @param {string} [tag] show_t's Song tag: the LED sign over the cat; '' for none
 */
export function rasterize(fb, art, p, meter, input = null, tag = '') {
  // A Meter without a Dance of its own counts as unknown, as in show_update_in
  meter = knownMeter(meter);
  const a = compileArt(art);
  const now = showIn(input);
  const rig = showRig(p, meter);
  // A stalled cat comes down (fall_rig): the head towards the lowest the neck allows, a hop
  // towards the ground, by the square of the time gone; a dip (body.y > 0) stays
  if (now.stall) {
    const way = now.stall * now.stall, all = STALL_DONE * STALL_DONE;
    rig.head.y += ((SLACK_DOWN - rig.head.y) * way / all) | 0;
    if (rig.body.y < 0) rig.body.y -= (rig.body.y * way / all) | 0;
  }
  // Only a cat all the way down glares, and the glow and the notes go
  const sulk = now.stall === STALL_DONE;
  // The tilt adds to the Dance's lean (an int16_t sum); then the pose goes to screen pixels and
  // the lean stops where the head would leave the screen
  rig.body.lean = clamp(rig.body.lean + now.lean, -32768, 32767);
  const px = onScreen(rig);
  const room = COL_X[HEAD_FIRST] - HEAD_GAP, off = px.body.x + px.head.x;
  px.body.lean = clamp(px.body.lean, -room - off, room - off);
  // Background, the glow line on the footer, the shadow, the notes over it, then the cat in front
  fillRect(fb, 0, 0, SHOW_W, SHOW_H, BG);
  // With a Song tag the LED sign hangs over the cat, behind everything else; a glare puts its
  // light out with the floor's glow, and its text stands where it is
  if (tag) {
    if (!sulk) signLight(fb, p);
    signCase(fb, tag, p, true);
  }
  // A stall takes the glow and the notes away
  for (let y = SHOW_K.GLOW_Y; !sulk && y < SHOW_K.GLOW_Y + SHOW_K.GLOW_H; y++)
    for (let x = 0; x < SHOW_W; x++) {
      const slot = showGlow(x, y);
      if (slot >= 0) fb[y * SHOW_W + x] = slot;
    }
  fillRect(fb, FOOT_X, FOOT_Y, FOOT_W, FOOT_H, FLOOR);
  // The raster shears the feet in place, so the shadow is the upright pose's: lean taken as 0
  const s = showShadow({ body: { ...rig.body, lean: 0 }, head: rig.head });
  ellipse(fb, s.cx, s.cy, s.rx, s.ry, SHADOW);
  // Notes: one NOTE_ZOOM block per set bit, only for rows above the glow's top
  const Z = SHOW_K.NOTE_ZOOM;
  for (const n of sulk ? [] : showNotes(p, meter))
    for (let r = 0; n.on && r < SHOW_K.NOTE_H * Z && n.y + r < SHOW_K.GLOW_Y; r++)
      for (let c = 0; c < SHOW_K.NOTE_W; c++) if (NOTE_ART[n.glyph][(r / Z) | 0] & (0x80 >> c)) fillRect(fb, n.x + c * Z, n.y + r, Z, 1, n.slot);
  // The glaring face of a stall, else the startled one, replaces the calm one in the same rows;
  // an older header without them keeps the calm one
  drawCat(fb, a, px, sulk && a.headSulk ? a.headSulk : now.panic && a.headPanic ? a.headPanic : a.head);
  // One dot per Node: the lit dot is the Node the cat dances to, red only on a known Downbeat
  barDots(fb, meter, p ? nodeOf(p, meter) : -1);
  // Flip segments: k of them, 0..j lit
  if (p && p.flips) {
    const n = Math.min(p.flips, SEG_MAX);
    const w = Math.trunc((SEG_W_TOTAL - (n - 1) * SEG_GAP) / n);
    const x0 = Math.trunc((SHOW_W - (n * w + (n - 1) * SEG_GAP)) / 2);
    for (let i = 0; i < n; i++) fillRect(fb, x0 + i * (w + SEG_GAP), SEG_Y, w, SEG_H, i <= p.flip ? SEG_ON : SEG_OFF);
  }
}

/**
 * One dot per Node of the Dance, in the footer (draw_bar): M dots, or two for an unknown Meter.
 * @param {Uint8Array} fb framebuffer
 * @param {number} meter M or 0, already through knownMeter
 * @param {number} lit Node that is lit (nodeOf), -1 for none; red only on a known Downbeat
 */
function barDots(fb, meter, lit) {
  const n = nodeCount(meter), pitch = n > 5 ? DOT_PITCH_LONG : DOT_PITCH; // a long bar draws its dots closer
  for (let b = 0; b < n; b++) {
    const cx = SHOW_W / 2 + Math.trunc(((2 * b - (n - 1)) * pitch) / 2);
    disc(fb, cx, DOTS_Y, DOT_R, b !== lit ? DOT_OFF : b === 0 && meter ? DOT_DOWN : DOT_ON);
  }
}

/**
 * The Dance stage once the music is over: no glow, no notes, every dot out, and the cat on its
 * usual spot at its usual size (show_after).
 * @param {Uint8Array} fb 240 x 320 Palette indices
 * @param {{head: string[], body: string[]}} art parsed damdam.h
 * @param {ReturnType<typeof showRig>} rig pose in ZOOM pixels with body.lean 0 (scenePose of SCENE.OUTRO)
 * @param {number} meter M or 0
 * @param {boolean} back the cat has turned its back
 * @param {boolean} [sign] the Dance had an LED sign (a Song tag): it hangs there dark, with no light
 */
export function rasterizeAfter(fb, art, rig, meter, back, sign = false) {
  const a = compileArt(art), s = showShadow(rig);
  fillRect(fb, 0, 0, SHOW_W, SHOW_H, BG);
  if (sign) signCase(fb, '', null, false);
  fillRect(fb, FOOT_X, FOOT_Y, FOOT_W, FOOT_H, FLOOR);
  ellipse(fb, s.cx, s.cy, s.rx, s.ry, SHADOW);
  // A header without the back view keeps the front layers
  const seen = back && a.headBack && a.bodyBack ? { head: a.headBack, body: a.bodyBack } : a;
  drawCat(fb, seen, onScreen(rig));
  barDots(fb, knownMeter(meter), -1);
}

/**
 * The full Palette, RGB888: UI slots, then the cat tones at ART_BASE (show_palette).
 * @param {{palette: number[]}} art parsed damdam.h
 * @returns {Uint32Array} 32 colours
 */
export function paletteOf(art) {
  const pal = new Uint32Array(PALETTE_SIZE);
  pal.set(THEME_RGB, 0);
  pal.set(FADE_RGB, SHOW_K.FADE_SNOW);
  pal.set(art.palette, ART_BASE);
  return pal;
}

/**
 * FNV-1a over the framebuffer, the hash gen_vectors.c prints for show_update's frame.
 * @param {Uint8Array} fb framebuffer
 * @returns {number} unsigned 32-bit hash
 */
export function frameHash(fb) {
  let h = 0x811c9dc5;
  for (let i = 0; i < fb.length; i++) h = Math.imul(h ^ fb[i], 0x01000193) >>> 0;
  return h;
}
