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
const ZOOM = 3, ART_W = 64, ART_H = 72, ART_HEAD_H = 48, ART_BODY_Y = 34, ART_BODY_H = 38;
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
 * from the front, ART_HEAD_BACK and ART_BODY_BACK from behind (null in older headers).
 * @param {string} text the header
 * @returns {{palette: number[], head: string[], body: string[], headBack: string[] | null, bodyBack: string[] | null}}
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
const ART_BASE = 16, PALETTE_SIZE = 32;

/* Roles on screen, as aliases of Theme slots (the enum at the top of show.c). */
const BG = THEME.ESPRESSO, FLOOR = THEME.MOCHA, SHADOW = THEME.INK;
const DOT_ON = THEME.SNOW, DOT_OFF = THEME.STONE, DOT_DOWN = THEME.HOLLY;
const SEG_ON = THEME.SAND, SEG_OFF = THEME.ASH;

/* Screen layout from show.c: a footer stage at the bottom, the 3x cat standing CAT_LIFT px
 * above it, with its shadow on the ground line in between. */
const FOOT_W = SHOW_W / 2, FOOT_H = 34, FOOT_X = (SHOW_W - FOOT_W) / 2, FOOT_Y = SHOW_H - FOOT_H;
const CAT_LIFT = 20;
const CAT_X = (SHOW_W - ART_W * ZOOM) / 2, CAT_Y = FOOT_Y - (ART_H - 1) * ZOOM - CAT_LIFT;
const GROUND_Y = CAT_Y + ART_H * ZOOM; // feet bottom at rest; the shadow stays on it
const SHADOW_RX = 52, SHADOW_RY = 6;  // shadow half-axes at rest
const DOTS_Y = FOOT_Y + 12, DOT_R = 4, DOT_PITCH = 20;
const SEG_Y = FOOT_Y + 24, SEG_H = 4, SEG_W_TOTAL = 100, SEG_GAP = 2, SEG_MAX = 20;
const HEAD_LAST = ART_HEAD_H - 1;

/**
 * The cat's shadow for a pose (show_shadow): centre on the ground, shrinking as the cat rises.
 * @param {ReturnType<typeof showRig>} rig pose
 * @returns {{cx: number, cy: number, rx: number, ry: number}} ellipse in screen pixels
 */
export function showShadow(rig) {
  // Height above the ground; a dip keeps the full shadow
  const h = rig.body.y < 0 ? -rig.body.y : 0;
  // Centre under the body as the Board's rigid images place it, lean/2 included
  const cx = CAT_X + (ART_W * ZOOM) / 2 + rig.body.x + Math.trunc(rig.body.lean / 2);
  // The higher the hop, the smaller the shadow, never below one pixel
  const rx = Math.max(1, SHADOW_RX - Math.trunc(h / 2));
  const ry = Math.max(1, SHADOW_RY - Math.trunc(h / 8));
  return { cx, cy: GROUND_Y, rx, ry };
}

/* ---------------------------------------------------------------- L8 raster */

/** Art rows as Palette indices, -1 for transparent; computed once per art object. */
const compiled = new WeakMap();

/**
 * @param {{head: string[], body: string[]}} art parsed damdam.h
 * @returns {{head: Int8Array[], body: Int8Array[]}} tone_of applied to every pixel
 */
function compileArt(art) {
  let c = compiled.get(art);
  if (!c) {
    // tone_of: hex digit to ART_BASE + tone, '.' to -1
    const row = (s) => Int8Array.from(s, (ch) => (ch === '.' ? -1 : ART_BASE + parseInt(ch, 16)));
    c = { head: art.head.map(row), body: art.body.map(row), headBack: art.headBack?.map(row) ?? null, bodyBack: art.bodyBack?.map(row) ?? null };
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
function fillRect(fb, x, y, w, h, ink) {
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
 * Draws one art row at 3x; transparent pixels leave what is behind (draw_art_row).
 * @param {Uint8Array} fb framebuffer
 * @param {Int8Array} row compiled art row
 * @param {number} x screen x of column 0
 * @param {number} y screen y
 */
function artRow(fb, row, x, y) {
  for (let c = 0; c < ART_W; c++) if (row[c] >= 0) fillRect(fb, x + c * ZOOM, y, ZOOM, ZOOM, row[c]);
}

/**
 * Draws the rig: body sheared about the feet, then the head hung on the ruff (draw_cat).
 * @param {Uint8Array} fb framebuffer
 * @param {{head: Int8Array[], body: Int8Array[]}} art compiled art
 * @param {ReturnType<typeof showRig>} rig pose
 */
function drawCat(fb, art, rig) {
  const span = ART_H - 1 - HEAD_LAST;
  // Body rows below the ruff shear about the feet; rows behind the head move with the ruff
  for (let r = 0; r < ART_BODY_H; r++) {
    const row = ART_BODY_Y + r;
    const dist = ART_H - 1 - (row < HEAD_LAST ? HEAD_LAST : row);
    const lean = span ? Math.trunc((rig.body.lean * dist) / span) : 0;
    artRow(fb, art.body[r], CAT_X + rig.body.x + lean, CAT_Y + rig.body.y + row * ZOOM);
  }
  // Head on top: the ruff row's full lean plus the clamped head offset
  const hx = CAT_X + rig.body.x + rig.body.lean + rig.head.x;
  const hy = CAT_Y + rig.body.y + rig.head.y;
  for (let r = 0; r < ART_HEAD_H; r++) artRow(fb, art.head[r], hx, hy + r * ZOOM);
}

/**
 * Draws one whole frame, exactly as show_update draws it into the Board's L8 buffer.
 * @param {Uint8Array} fb 240 x 320 Palette indices, row-major
 * @param {{head: string[], body: string[]}} art parsed damdam.h
 * @param {import('./beat.js').BeatPos | null} p beat position, null outside the Beat map
 * @param {number} meter M or 0
 */
export function rasterize(fb, art, p, meter) {
  const a = compileArt(art);
  const rig = showRig(showDance(meter), p, meter);
  // Background, the footer stage, the shadow, then the dancing cat
  fillRect(fb, 0, 0, SHOW_W, SHOW_H, BG);
  fillRect(fb, FOOT_X, FOOT_Y, FOOT_W, FOOT_H, FLOOR);
  // The raster shears the feet in place, so the shadow skips the rigid images' lean/2
  const s = showShadow(rig);
  ellipse(fb, s.cx - Math.trunc(rig.body.lean / 2), s.cy, s.rx, s.ry, SHADOW);
  drawCat(fb, a, rig);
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

/* ---------------------------------------------------------------- canvas */

/** Shows the L8 frame on a canvas through the Palette, one frame per Flip (show_update). */
export class ShowCanvas {
  /**
   * @param {HTMLCanvasElement} canvas 240 x 320 canvas
   */
  constructor(canvas) {
    this.ctx = canvas.getContext('2d');
    this.img = this.ctx.createImageData(SHOW_W, SHOW_H);
    this.px = new Uint32Array(this.img.data.buffer); // RGBA bytes seen as one u32 per pixel
    this.fb = new Uint8Array(SHOW_W * SHOW_H);
    this.art = null;
    this.lut = null;
    this.last = '';
  }

  /**
   * Takes the art and builds the Palette lookup, like the LTDC CLUT on the Board.
   * @param {{palette: number[], head: string[], body: string[]}} art parsed damdam.h
   */
  setArt(art) {
    this.art = art;
    // Little-endian u32 over RGBA bytes is ABGR
    this.lut = Uint32Array.from(paletteOf(art), (rgb) => 0xff000000 | ((rgb & 0xff) << 16) | (rgb & 0xff00) | ((rgb >> 16) & 0xff));
    this.last = '';
  }

  /**
   * Redraws on a Flip; the same beat and Flip as last time costs nothing.
   * @param {import('./beat.js').BeatPos | null} p beat position
   * @param {number} meter M or 0
   * @returns {boolean} true when the canvas changed
   */
  update(p, meter) {
    // Same Flip as last time: nothing to draw
    const key = p ? `${p.beat}:${p.flip}:${meter}` : `rest:${meter}`;
    if (key === this.last || !this.art) return false;
    this.last = key;
    // Raster in Palette indices, then expand through the lookup
    rasterize(this.fb, this.art, p, meter);
    for (let i = 0; i < this.fb.length; i++) this.px[i] = this.lut[this.fb[i]];
    this.ctx.putImageData(this.img, 0, 0);
    return true;
  }
}
