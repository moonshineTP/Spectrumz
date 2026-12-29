/**
 * @file show.js
 * @brief Dam Dam on a 240 x 320 canvas: a mirror of Src/core/show.c for the Board ảo.
 *
 * The choreography (DANCES, isin, motionPx, showRig), the shadow and the L8 raster are
 * copied term for term from show.c. tests/parity.test.mjs checks the rig, the shadow and a
 * hash of every whole frame against what the C code prints.
 * The art is not copied: loadArt() reads Src/art/damdam.h itself, so the cat has one
 * source of truth.
 */

export const SHOW_W = 240;
export const SHOW_H = 320;

/* ---------------------------------------------------------------- choreography */

const WAVE_NONE = 0, WAVE_SIN = 1, WAVE_HOP = 2;
const turn = (f) => Math.trunc(f * 65536); // TURN(f) in show.c
const NONE = { wave: WAVE_NONE, period: 0, amp: 0, lag: 0 };
/** @returns {{wave:number, period:number, amp:number, lag:number}} one motion term */
const term = (wave, period, amp, lag) => ({ wave, period, amp, lag });

export const DANCE = Object.freeze({ VO_TU: 0, DU_DUONG: 1, HAO_HUNG: 2 });
export const DANCE_NAME = ['Vô Tư', 'Du Dương', 'Hào Hứng'];

/* Same numbers as DANCES[] in show.c; unused terms stay NONE. */
const DANCES = [
  // Vô Tư, 2/4: the head shakes once per bar, the body drifts over two bars
  { head_x: term(WAVE_SIN, 2, -12, turn(0.25)), head_y: term(WAVE_HOP, 1, -3, 0),
    body_x: term(WAVE_SIN, 4, 5, 0), body_y: NONE, body_lean: term(WAVE_SIN, 4, 4, 0), accent_q4: 16 },
  // Du Dương, 3/4: one sway per bar from the feet up, the head half a beat behind
  { body_lean: term(WAVE_SIN, 3, 12, 0), body_x: term(WAVE_SIN, 3, 4, 0),
    body_y: term(WAVE_SIN, 3, 3, turn(0.25)), head_x: term(WAVE_SIN, 3, 10, turn(-1 / 6)), head_y: NONE, accent_q4: 16 },
  // Hào Hứng, 4/4: the body hops every beat, the head lifts on beats 2 and 4
  { body_y: term(WAVE_HOP, 1, -14, 0), body_lean: term(WAVE_SIN, 2, 3, 0),
    head_y: term(WAVE_SIN, 2, -10, turn(-0.25)), body_x: NONE, head_x: NONE, accent_q4: 24 },
];

/* sin(pi/2 * i/64) in Q14, i = 0..64: one quarter wave (SINQ in show.c). */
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

/**
 * One motion term at beat count `count` and Beat phase `phi`, in screen pixels.
 * @param {{wave:number, period:number, amp:number, lag:number}} m term
 * @param {number} count beats since the first Downbeat
 * @param {number} phi Beat phase, Q16
 * @param {number} boostQ4 amplitude scale, 16 = 1x
 * @returns {number}
 */
function motionPx(m, count, phi, boostQ4) {
  // Unused terms contribute nothing
  if (m.wave === WAVE_NONE || m.period === 0) return 0;
  // Place in the cycle: (count mod period + phi) / period, in Q16 turns, plus the lag
  let c = count % m.period;
  if (c < 0) c += m.period;
  const t = (Math.floor(((c << 16) + phi) / m.period) + m.lag) & 0xffff;
  // HOP takes half a sine wave, so it starts at 0 and never goes negative
  const s = m.wave === WAVE_HOP ? isin(t >>> 1) : isin(t);
  return Math.trunc((m.amp * boostQ4 * s) / (16 << 14)) | 0; // | 0 turns -0 into 0, as in C
}

/* Art geometry from damdam.h, at the 3x zoom show.c uses. */
export const ZOOM = 3, ART_W = 64, ART_H = 72, ART_HEAD_H = 48, ART_BODY_Y = 34, ART_BODY_H = 38;
const SLACK_X = 4 * ZOOM, SLACK_UP = 4 * ZOOM, SLACK_DOWN = 2 * ZOOM;
const clamp = (v, lo, hi) => (v < lo ? lo : v > hi ? hi : v);

/**
 * Picks the Dance for a Meter: 2 Vô Tư, 3 Du Dương, 4 or unknown Hào Hứng.
 * @param {number} meter M or 0
 * @returns {number} a DANCE value
 */
export function showDance(meter) {
  return meter === 2 ? DANCE.VO_TU : meter === 3 ? DANCE.DU_DUONG : DANCE.HAO_HUNG;
}

/**
 * Rig pose at one Flip, sampled at Beat phase j/k (show_rig).
 * @param {number} dance DANCE value
 * @param {import('./beat.js').BeatPos | null} p beat position, null for the rest pose
 * @param {number} meter M or 0
 * @returns {{body:{x:number,y:number,lean:number}, head:{x:number,y:number,lean:number}}}
 */
export function showRig(dance, p, meter) {
  const r = { body: { x: 0, y: 0, lean: 0 }, head: { x: 0, y: 0, lean: 0 } };
  // Outside the Beat map the cat stands still
  if (!p) return r;
  // Sample at the Flip's own phase j/k, so every target draws the same frame
  const d = DANCES[dance];
  const phi = p.flips ? Math.floor((p.flip * 65536) / p.flips) : 0;
  const boost = meter && p.barBeat === 0 ? d.accent_q4 : 16;
  // Body and head each follow their own terms; the head stays inside the art's slack
  r.body.x = motionPx(d.body_x, p.count, phi, 16);
  r.body.y = motionPx(d.body_y, p.count, phi, boost);
  r.body.lean = motionPx(d.body_lean, p.count, phi, 16);
  r.head.x = clamp(motionPx(d.head_x, p.count, phi, 16), -SLACK_X, SLACK_X);
  r.head.y = clamp(motionPx(d.head_y, p.count, phi, 16), -SLACK_UP, SLACK_DOWN);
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
const GROUND_Y = FOOT_Y - 17;           // feet bottom at rest; the shadow stays on it
const SHADOW_RX = 47, SHADOW_RY = 5;    // shadow half-axes at rest
const HEAD_FIRST = 9;                   // the head art's leftmost column; 54 mirrors it
const DOTS_Y = FOOT_Y + 12, DOT_R = 4, DOT_PITCH = 20;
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

/**
 * The kit's inputs as show_update_in reads them (show_in_t): none, or all zeros, is
 * show_update's frame; lean wraps like an int16_t.
 * @param {{lean?: number, panic?: boolean, stall?: boolean} | null} [input] the kit's inputs
 * @returns {{lean: number, panic: boolean, stall: boolean}} normalised inputs
 */
export function showIn(input) {
  if (!input) return { lean: 0, panic: false, stall: false };
  return { lean: (input.lean << 16) >> 16, panic: !!input.panic, stall: !!input.stall };
}

/**
 * What the framebuffer shows now (show_t), from all zeros: nothing drawn yet.
 * @returns {{drawn: boolean, valid: boolean, beat: number, flip: number, in: {lean: number, panic: boolean, stall: boolean}}}
 */
export function createShow() {
  return { drawn: false, valid: false, beat: 0, flip: 0, in: showIn(null) };
}

/**
 * Redraws fb on a Flip or when an input changed (show_update_in). A stalled cat is stiff: once
 * something is drawn, it keeps the lean and face of the last frame, whatever the kit does.
 * @param {ReturnType<typeof createShow>} s what fb shows, updated in place
 * @param {Uint8Array} fb 240 x 320 Palette indices
 * @param {{head: string[], body: string[]}} art parsed damdam.h
 * @param {import('./beat.js').BeatPos | null} p beat position, null outside the Beat map
 * @param {number} meter M or 0
 * @param {{lean?: number, panic?: boolean, stall?: boolean} | null} [input] the kit's inputs
 * @returns {boolean} true when fb was drawn
 */
export function showUpdateIn(s, fb, art, p, meter, input = null) {
  // A stall keeps what was last drawn, once something was
  let now = showIn(input);
  if (now.stall && s.drawn) now = { lean: s.in.lean, panic: s.in.panic, stall: true };
  // Same Flip and same inputs as last time: nothing to draw
  const valid = !!p;
  const same = s.in.lean === now.lean && s.in.panic === now.panic && s.in.stall === now.stall;
  if (s.drawn && same && s.valid === valid && (!valid || (s.beat === p.beat && s.flip === p.flip))) return false;
  Object.assign(s, { drawn: true, valid, in: now });
  if (valid) Object.assign(s, { beat: p.beat, flip: p.flip });
  rasterize(fb, art, p, meter, now);
  return true;
}

/**
 * Draws one whole frame as show_update_in draws it from a fresh show_t, so with no memory of
 * the last frame: the Board's L8 buffer, pixel for pixel.
 * @param {Uint8Array} fb 240 x 320 Palette indices, row-major
 * @param {{head: string[], body: string[]}} art parsed damdam.h
 * @param {import('./beat.js').BeatPos | null} p beat position, null outside the Beat map
 * @param {number} meter M or 0
 * @param {{lean?: number, panic?: boolean, stall?: boolean} | null} [input] the kit's inputs; none draws show_update's frame
 */
export function rasterize(fb, art, p, meter, input = null) {
  const a = compileArt(art);
  const now = showIn(input);
  const rig = showRig(showDance(meter), p, meter);
  // A stalled cat hangs its head as low as the neck allows
  if (now.stall) rig.head.y = SLACK_DOWN;
  // The tilt adds to the Dance's lean (an int16_t sum); then the pose goes to screen pixels and
  // the lean stops where the head would leave the screen
  rig.body.lean = clamp(rig.body.lean + now.lean, -32768, 32767);
  const px = onScreen(rig);
  const room = COL_X[HEAD_FIRST], off = px.body.x + px.head.x;
  px.body.lean = clamp(px.body.lean, -room - off, room - off);
  // Background, the glow line on the footer, the shadow, the notes over it, then the cat in front
  fillRect(fb, 0, 0, SHOW_W, SHOW_H, BG);
  // A stall takes the glow and the notes away
  for (let y = SHOW_K.GLOW_Y; !now.stall && y < SHOW_K.GLOW_Y + SHOW_K.GLOW_H; y++)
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
  for (const n of now.stall ? [] : showNotes(p, meter))
    for (let r = 0; n.on && r < SHOW_K.NOTE_H * Z && n.y + r < SHOW_K.GLOW_Y; r++)
      for (let c = 0; c < SHOW_K.NOTE_W; c++) if (NOTE_ART[n.glyph][(r / Z) | 0] & (0x80 >> c)) fillRect(fb, n.x + c * Z, n.y + r, Z, 1, n.slot);
  // The glaring face of a stall, else the startled one, replaces the calm one in the same rows;
  // an older header without them keeps the calm one
  drawCat(fb, a, px, now.stall && a.headSulk ? a.headSulk : now.panic && a.headPanic ? a.headPanic : a.head);
  // Bar dots (only with a known Meter): the lit dot is this beat, red on the Downbeat
  for (let b = 0; b < meter; b++) {
    const lit = p ? p.barBeat : -1;
    const cx = SHOW_W / 2 + Math.trunc(((2 * b - (meter - 1)) * DOT_PITCH) / 2);
    disc(fb, cx, DOTS_Y, DOT_R, b !== lit ? DOT_OFF : b === 0 ? DOT_DOWN : DOT_ON);
  }
  // Flip segments: k of them, 0..j lit
  if (p && p.flips) {
    const n = Math.min(p.flips, SEG_MAX);
    const w = Math.trunc((SEG_W_TOTAL - (n - 1) * SEG_GAP) / n);
    const x0 = Math.trunc((SHOW_W - (n * w + (n - 1) * SEG_GAP)) / 2);
    for (let i = 0; i < n; i++) fillRect(fb, x0 + i * (w + SEG_GAP), SEG_Y, w, SEG_H, i <= p.flip ? SEG_ON : SEG_OFF);
  }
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
