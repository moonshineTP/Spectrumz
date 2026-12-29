/**
 * @file lcd.js
 * @brief The App's LCD mirror: the four Scenes in L8 with the Theme (docs/scenes.md), drawn
 *        from scene.js (the core's scene_pose and SCENE_* constants) the way the Board's
 *        preview draws them (.tmp/board-scenes/board_scene.c), plus the scene clock.
 *
 * Begin draws the back head over the back body; Ready turns only the head. The Hole swallows
 * the Ready frame in a polar warp, then holds the loading ring for at least HOLE_MIN_MS; Dance
 * is today's show frame (show.js showUpdateIn, with its memory of the last frame drawn),
 * which first shows through the opening iris.
 * Everything lands in one 240 x 320 frame of Palette indices, so the spiral warps text too.
 */
import { SCENE, SCENE_K as K, scenePose } from './scene.js';
import { showUpdateIn, createShow, showIn, showRig, rasterizeAfter, compileArt, fillRect, paletteOf, CAT_GRID, THEME, SHOW_W, SHOW_H, ART_W, ART_HEAD_H, ART_BODY_Y, ART_BODY_H } from './show.js';
import { FONT12, FONT12_W, FONT12_H } from './font12.js';
import { TEXT_VI } from './text_vi.js';

/* Port-only layout, as on the Board: text lines and the footer, which the core leaves to each port. */
const WORD_Z = K.ZSLOT_W / K.GLYPH_W;          // wordmark zoom: 3
const WORD_X = K.ZSLOT_X - 8 * K.ZSLOT_W;      // 25: "Spectrum" before the z slot
const STATUS_Y = K.STATUS_Y, DOT_R = 3; // the status line sits right under the wordmark
const FOOT_H = 34, FOOT_Y = SHOW_H - FOOT_H;
const CX = SHOW_W / 2, CY = SHOW_H / 2, R_MAX = 200; // the Hole's centre; 200 = half-diagonal
const TAG_Y = CY - K.INK_R - 36; // the Song tag, 24 px tall, 12 px above the Ink disc

/* The end of a song: the cat stands still, turns its back and dozes; then the Hole, then Ready. */
export const OUTRO_TURN_MS = 300;    // how long it still faces us once the music is over
export const OUTRO_SLEEP_MS = 2200;  // on the Dance stage, the turn included
export const OUTRO_HOLE_MS = 1400;   // the spiral, then the ring
export const OUTRO_TOTAL_MS = OUTRO_SLEEP_MS + OUTRO_HOLE_MS;
const OUTRO_FULL_MS = 150;           // the ring stays full this long before Ready
const NAP_Z_DY = CAT_GRID.ROW_Y[0] - K.CAT_TOP; // Begin's z path, lifted to the bigger cat's head

/* ---------------------------------------------------------------- scene clock */

/** The App's scene machine, the Board's 1:1: which scene, and since when. */
export class SceneClock {
  /** @param {number} now milliseconds, performance.now() */
  constructor(now) {
    this.scene = SCENE.BEGIN;
    this.since = now;
    this.outroSince = null;
  }

  /** @returns {boolean} true while walking through the end-of-song outro */
  get inOutro() { return this.outroSince !== null; }

  /**
   * Moves to scene s; staying in the same scene keeps its clock.
   * @param {number} s a SCENE value
   * @param {number} now milliseconds
   */
  go(s, now) {
    if (s === this.scene && this.outroSince === null) return;
    this.outroSince = null;
    this.scene = s;
    this.since = now;
  }

  /**
   * Starts the end-of-song outro: sleeping cat -> loading ring -> Ready.
   * @param {number} now milliseconds
   */
  finish(now) {
    this.outroSince = now;
    this.since = now;
  }

  /**
   * Advances the outro timer and lands in Ready once OUTRO_TOTAL_MS has elapsed.
   * @param {number} now milliseconds
   */
  tick(now) {
    if (this.outroSince !== null && now - this.outroSince >= OUTRO_TOTAL_MS) {
      this.outroSince = null;
      this.scene = SCENE.READY;
      this.since = now;
    }
  }

  /**
   * Current outro phase, or null outside outro.
   * @param {number} now milliseconds
   * @returns {'sleep' | 'hole' | null}
   */
  outroPhase(now) {
    if (this.outroSince === null) return null;
    return now - this.outroSince < OUTRO_SLEEP_MS ? 'sleep' : 'hole';
  }

  /**
   * The Hole releases at max(START + HOLE_MIN_MS, STATUS state playing) (docs/scenes.md rule 1).
   * @param {boolean} playing the Board reports state 2
   * @param {number} now milliseconds
   */
  release(playing, now) {
    if (this.scene === SCENE.HOLE && playing && now - this.since >= K.HOLE_MIN_MS) this.go(SCENE.DANCE, now);
  }
}

/* ---------------------------------------------------------------- drawing */

/**
 * Blits a baked line with its top-left at (x, y).
 * @param {Uint8Array} fb framebuffer
 * @param {{w: number, h: number, bits: Uint8Array}} t baked line
 * @param {number} x left
 * @param {number} y top
 * @param {number} ink Palette index
 */
function text(fb, t, x, y, ink) {
  for (let r = 0; r < t.h; r++) for (let c = 0; c < t.w; c++) if (t.bits[r * t.w + c]) fillRect(fb, x + c, y + r, 1, 1, ink);
}

/**
 * Fills an ellipse: per row the widest dx with (dx/rx)^2 + (dy/ry)^2 <= 1 (board_scene.c ellipse).
 * @param {Uint8Array} fb framebuffer
 * @param {number} cx centre x
 * @param {number} cy centre y
 * @param {number} rx half width
 * @param {number} ry half height
 * @param {number} ink Palette index
 */
function ellipse(fb, cx, cy, rx, ry, ink) {
  for (let dy = -ry; dy <= ry; dy++) {
    let dx = rx;
    while (dx > 0 && dx * dx * ry * ry + dy * dy * rx * rx > rx * rx * ry * ry) dx--;
    fillRect(fb, cx - dx, cy + dy, 2 * dx + 1, 1, ink);
  }
}

/**
 * Draws one Font12 glyph scaled by sQ8 / 256, nearest neighbour, top-left at (x, y) (glyph_q8).
 * @param {Uint8Array} fb framebuffer
 * @param {string} ch ASCII character
 * @param {number} x left
 * @param {number} y top
 * @param {number} sQ8 scale in Q8, 256 = x1
 * @param {number} ink Palette index
 */
function glyph(fb, ch, x, y, sQ8, ink) {
  // Walk the destination box and sample the 7 x 12 source bit under each pixel
  const at = (ch.charCodeAt(0) - 32) * FONT12_H;
  const w = Math.floor((FONT12_W * sQ8) / 256), h = Math.floor((FONT12_H * sQ8) / 256);
  for (let dy = 0; dy < h; dy++) {
    const row = FONT12[at + Math.floor((dy * 256) / sQ8)];
    for (let dx = 0; dx < w; dx++) if (row & (0x80 >> Math.floor((dx * 256) / sQ8))) fillRect(fb, x + dx, y + dy, 1, 1, ink);
  }
}

/**
 * Writes a short ASCII text at 2x in Snow, centred across the LCD.
 * @param {Uint8Array} fb framebuffer
 * @param {string} text the text
 * @param {number} y top
 */
function bigText(fb, text, y) {
  [...text].forEach((ch, k) => glyph(fb, ch, CX - text.length * FONT12_W + k * 2 * FONT12_W, y, 512, THEME.SNOW));
}

/**
 * Draws the rows of one compiled art layer at zoom z, top-left at (x, y); -1 is transparent.
 * @param {Uint8Array} fb framebuffer
 * @param {Int8Array[]} rows compiled layer
 * @param {number} x left
 * @param {number} y top
 * @param {number} z zoom
 */
function layer(fb, rows, x, y, z) {
  for (let r = 0; r < rows.length; r++) for (let c = 0; c < ART_W; c++) if (rows[r][c] >= 0) fillRect(fb, x + c * z, y + r * z, z, z, rows[r][c]);
}

/**
 * The small cat at rig r: shadow, back-view body, then the back or front head (cat2).
 * @param {Uint8Array} fb framebuffer
 * @param {ReturnType<typeof compileArt>} a compiled art
 * @param {{body: {x: number, y: number, lean: number}, head: {x: number, y: number}}} r rig in zoom-2 pixels
 * @param {boolean} headBack Begin's back head, or Ready's front head
 */
function cat2(fb, a, r, headBack) {
  // Rigid layers slide by half the lean, as show_place does at zoom 3
  const z = K.IDLE_ZOOM, half = (r.body.lean / 2) | 0;
  const bx = K.CAT_X + r.body.x + half, by = K.CAT_TOP + ART_BODY_Y * z + r.body.y;
  const hx = bx + r.head.x, hy = K.CAT_TOP + r.body.y + r.head.y;
  // The shadow stays on the ground and shrinks as the body rises; never below 1 px
  const h = r.body.y < 0 ? -r.body.y : 0;
  const rx = Math.max(1, K.SHADOW_RX - ((h / 2) | 0)), ry = Math.max(1, K.SHADOW_RY - ((h / 8) | 0));
  ellipse(fb, K.CAT_X + (ART_W * z) / 2 + r.body.x + half, K.CAT_FEET, rx, ry, THEME.INK);
  // A header without the back view falls back to the front layers
  layer(fb, a.bodyBack ?? a.body, bx, by, z);
  layer(fb, headBack ? a.headBack ?? a.head : a.head, hx, hy, z);
}

/**
 * Draws "Spectrum" in Snow and, if withZ, the "z" in Holly in its slot.
 * @param {Uint8Array} fb framebuffer
 * @param {boolean} withZ the wordmark's own z
 */
function wordmark(fb, withZ) {
  [...'Spectrum'].forEach((ch, i) => glyph(fb, ch, WORD_X + i * K.ZSLOT_W, K.ZSLOT_Y, WORD_Z * 256, THEME.SNOW));
  if (withZ) glyph(fb, 'z', K.ZSLOT_X, K.ZSLOT_Y, WORD_Z * 256, THEME.HOLLY);
}

/**
 * The status line under the wordmark: a dot, a 5 px gap, the text; centred (status).
 * @param {Uint8Array} fb framebuffer
 * @param {{w: number, h: number, bits: Uint8Array}} t baked line
 * @param {number} dot Palette index of the dot
 * @param {boolean} hollow Begin's hollow dot
 */
function status(fb, t, dot, hollow) {
  const w = 2 * DOT_R + 1 + 5 + t.w, x = ((SHOW_W - w) / 2) | 0, cy = STATUS_Y + ((t.h / 2) | 0);
  ellipse(fb, x + DOT_R, cy, DOT_R, DOT_R, dot);
  if (hollow) ellipse(fb, x + DOT_R, cy, DOT_R - 1, DOT_R - 1, THEME.ESPRESSO);
  text(fb, t, x + 2 * DOT_R + 1 + 5, STATUS_Y, THEME.SAND);
}

/**
 * The full-width Mocha footer with one hint line centred in it.
 * @param {Uint8Array} fb framebuffer
 * @param {{w: number, h: number, bits: Uint8Array}} hint baked line
 */
function footer(fb, hint) {
  fillRect(fb, 0, FOOT_Y, SHOW_W, FOOT_H, THEME.MOCHA);
  text(fb, hint, ((SHOW_W - hint.w) / 2) | 0, FOOT_Y + (((FOOT_H - hint.h) / 2) | 0), THEME.SAND);
}

/** The polar tables of scene_init: distance and angle of every pixel centre from the screen centre. */
const polar = (() => {
  let t = null;
  return () => {
    if (t) return t;
    // Whole pixels up to R_MAX; 1024 angle steps per turn, 0 = right, clockwise (y points down)
    const radius = new Uint8Array(SHOW_W * SHOW_H), angle = new Uint16Array(SHOW_W * SHOW_H), sin = new Int16Array(1024);
    for (let k = 0; k < 1024; k++) sin[k] = Math.round(16384 * Math.sin((2 * Math.PI * k) / 1024));
    for (let y = 0; y < SHOW_H; y++)
      for (let x = 0; x < SHOW_W; x++) {
        const dx = x + 0.5 - CX, dy = y + 0.5 - CY, i = y * SHOW_W + x;
        radius[i] = Math.min(R_MAX, Math.floor(Math.hypot(dx, dy)));
        angle[i] = Math.round((Math.atan2(dy, dx) * 1024) / (2 * Math.PI)) & 1023;
      }
    return (t = { radius, angle, sin });
  };
})();

/** Draws the four Scenes into an L8 frame; no DOM, so Node tests can drive it. */
export class SceneDrawer {
  /**
   * @param {{palette: number[], head: string[], body: string[]}} art parsed damdam.h
   * @param {typeof TEXT_VI} [text] the Vietnamese lines, baked 1-bit as on the Board
   */
  constructor(art, text = TEXT_VI) {
    this.art = art;
    this.a = compileArt(art);
    this.txt = text;
    this.src = new Uint8Array(SHOW_W * SHOW_H); // the Ready frame the spiral swallows
    this.aux = new Uint8Array(SHOW_W * SHOW_H); // the loading frame the iris opens over
    this.show = createShow();                    // what showFb holds: show_update_in's show_t
    this.showFb = new Uint8Array(SHOW_W * SHOW_H); // the Dance frame, kept between redraws
  }

  /**
   * Begin: the cat from behind, asleep and nodding; a z leaves its head every second and
   * slips up into the title, whose own z appears at the first landing. All on scene time.
   * @param {Uint8Array} fb framebuffer
   * @param {number} t ms since Begin began
   */
  begin(fb, t) {
    const p = scenePose(SCENE.BEGIN, t);
    fillRect(fb, 0, 0, SHOW_W, SHOW_H, THEME.ESPRESSO);
    footer(fb, this.txt.beginHint);
    cat2(fb, this.a, p.rig, true);
    wordmark(fb, p.wordZ);
    status(fb, this.txt.beginStatus, THEME.STONE, true);
    // The z's fly in front of everything
    for (const z of p.z) if (z.on) glyph(fb, 'z', z.x, z.y, z.zoomQ6 * 4, z.slot);
  }

  /**
   * Ready: same layout; only the face and neck turn to the front.
   * @param {Uint8Array} fb framebuffer
   * @param {number} now free-running ms
   */
  ready(fb, now) {
    const p = scenePose(SCENE.READY, now);
    fillRect(fb, 0, 0, SHOW_W, SHOW_H, THEME.ESPRESSO);
    footer(fb, this.txt.readyHint);
    cat2(fb, this.a, p.rig, false);
    wordmark(fb, p.wordZ);
    status(fb, this.txt.readyChip, THEME.HOLLY, false);
  }

  /**
   * Swallows src into the hole, t ms into the spiral (spiral): ease-in, the centre turns most.
   * @param {Uint8Array} fb destination
   * @param {Uint8Array} src the Ready frame at START
   * @param {number} t ms, < SPIRAL_MS
   */
  spiral(fb, src, t) {
    const { radius, angle, sin } = polar();
    // Ease in (u^2): slow at first, then everything rushes into the centre
    const u = Math.floor((t * 256) / K.SPIRAL_MS), e = Math.floor((u * u) / 256);
    const inkR = Math.floor((K.INK_R * e) / 256);
    // Per radius: where the content there came from, and how far it has turned
    const fromR = new Uint32Array(R_MAX + 1), twist = new Uint32Array(R_MAX + 1);
    for (let r = 0; r <= R_MAX; r++) {
      const d = R_MAX - r;
      fromR[r] = e >= 256 ? 0xffff : Math.floor((r * 256) / (256 - e));
      twist[r] = Math.floor((e * K.SPIRAL_HALF_TURNS * 512 * d * d) / (256 * R_MAX * R_MAX));
    }
    // Each destination pixel samples the source at its warped polar position
    for (let i = 0; i < fb.length; i++) {
      const r = radius[i];
      if (r < inkR) { fb[i] = THEME.INK; continue; }
      const rs = fromR[r], a = (angle[i] - twist[r]) & 1023;
      const xs = CX + ((rs * sin[(a + 256) & 1023]) >> 14), ys = CY + ((rs * sin[a]) >> 14);
      fb[i] = rs > R_MAX || xs < 0 || xs >= SHOW_W || ys < 0 || ys >= SHOW_H ? THEME.ESPRESSO : src[ys * SHOW_W + xs];
    }
  }

  /**
   * The loading hole: Ink disc, ring with a Holly arc of arcQ16 / 65536 clockwise from the top,
   * the Song tag in Snow above the disc, the percent in Snow, the caption in Sand (loading).
   * @param {Uint8Array} fb framebuffer
   * @param {number} arcQ16 scene_ring_q16
   * @param {string} [tag] Song tag, '' for none
   */
  loading(fb, arcQ16, tag = '') {
    const { radius, angle } = polar();
    const arc = arcQ16 >> 6, full = arcQ16 === 65535, lo = K.RING_R - K.RING_W / 2, hi = K.RING_R + K.RING_W / 2;
    for (let i = 0; i < fb.length; i++) {
      const r = radius[i];
      if (r >= lo && r < hi) fb[i] = ((angle[i] - 768) & 1023) < arc || full ? THEME.HOLLY : THEME.STONE;
      else fb[i] = r < K.INK_R ? THEME.INK : THEME.ESPRESSO;
    }
    bigText(fb, tag, TAG_Y);
    // Percent, centred on the hole
    const pct = `${full ? 100 : (arcQ16 * 100) >> 16}%`;
    bigText(fb, pct, CY - 12);
    text(fb, this.txt.hole, ((SHOW_W - this.txt.hole.w) / 2) | 0, CY + K.INK_R + 10, THEME.SAND);
  }

  /**
   * Hole: the spiral over the Ready frame as it was at START, then the loading ring.
   * @param {Uint8Array} fb framebuffer
   * @param {number} t ms since START
   * @param {number} now free-running ms
   * @param {number} arcQ16 scene_ring_q16 from the last STATUS
   * @param {string} [tag] Song tag, '' for none
   */
  hole(fb, t, now, arcQ16, tag = '') {
    if (t < K.SPIRAL_MS) {
      this.ready(this.src, now - t);
      this.spiral(fb, this.src, t);
    } else this.loading(fb, arcQ16, tag);
  }

  /**
   * Dance: today's show frame; for RELEASE_MS the hole's Ink rim, Holly edge outside, widens
   * from the centre past the corners and the finished loading frame stays outside it.
   * @param {Uint8Array} fb framebuffer
   * @param {number} t ms since the release began
   * @param {import('./beat.js').BeatPos | null} p beat position
   * @param {number} meter M or 0
   * @param {{lean: number, panic: boolean, stall: number} | null} [input] the kit's inputs, null for none
   * @param {string} [tag] Song tag, still on the loading frame the iris opens over
   */
  dance(fb, t, p, meter, input = null, tag = '') {
    // The show frame redraws only on a Flip or a new input, as on the Board; a stall keeps it stiff
    showUpdateIn(this.show, this.showFb, this.art, p, meter, input);
    fb.set(this.showFb);
    if (t >= K.RELEASE_MS) return;
    // Ease out: fast start, soft landing
    this.loading(this.aux, 65535, tag);
    const { radius } = polar();
    const u = Math.floor((t * 256) / K.RELEASE_MS), e = 256 - Math.floor(((256 - u) * (256 - u)) / 256);
    const inner = Math.floor(((R_MAX + K.RIM_W) * e) / 256), outer = Math.max(inner + K.RIM_W, K.INK_R);
    for (let i = 0; i < fb.length; i++) {
      const r = radius[i];
      if (r >= outer) fb[i] = this.aux[i];
      else if (r >= inner) fb[i] = r >= outer - K.RIM_EDGE ? THEME.HOLLY : THEME.INK;
    }
  }

  /**
   * The nap: Dam Dam on the Dance stage after the song, first facing us at rest, then from behind
   * with Begin's nod and z's. The z's rise off the top: there is no title here for them to land in.
   * @param {Uint8Array} fb framebuffer
   * @param {number} t ms since the song ended
   * @param {number} meter M or 0 of the song that ended: its bar dots stay, unlit
   */
  nap(fb, t, meter) {
    if (t < OUTRO_TURN_MS) { rasterizeAfter(fb, this.art, showRig(null, 0), meter, false); return; }
    const p = scenePose(SCENE.BEGIN, t - OUTRO_TURN_MS);
    rasterizeAfter(fb, this.art, p.rig, meter, true);
    for (const z of p.z) if (z.on) glyph(fb, 'z', z.x, z.y + NAP_Z_DY, z.zoomQ6 * 4, z.slot);
  }

  /**
   * The end of a song: the nap, the spiral that swallows it, and a short loading ring.
   * @param {Uint8Array} fb framebuffer
   * @param {number} t ms since the song ended, < OUTRO_TOTAL_MS
   * @param {number} meter M or 0 of the song that ended
   * @param {string} [tag] its Song tag
   */
  outro(fb, t, meter, tag = '') {
    if (t < OUTRO_SLEEP_MS) { this.nap(fb, t, meter); return; }
    const u = t - OUTRO_SLEEP_MS;
    if (u < K.SPIRAL_MS) {
      this.nap(this.src, OUTRO_SLEEP_MS, meter);
      this.spiral(fb, this.src, u);
      return;
    }
    // Full a little before Ready, so the ring is seen to close
    const ringMs = OUTRO_HOLE_MS - K.SPIRAL_MS - OUTRO_FULL_MS;
    this.loading(fb, Math.min(65535, Math.floor(((u - K.SPIRAL_MS) * 65535) / ringMs)), tag);
  }
}

/* ---------------------------------------------------------------- canvas */

/** Shows the scene frames on the 240 x 320 canvas through the Palette, like the LTDC CLUT. */
export class LcdMirror {
  /** @param {HTMLCanvasElement} canvas 240 x 320 canvas */
  constructor(canvas) {
    this.ctx = canvas.getContext('2d');
    this.img = this.ctx.createImageData(SHOW_W, SHOW_H);
    this.px = new Uint32Array(this.img.data.buffer); // RGBA bytes seen as one u32 per pixel
    this.fb = new Uint8Array(SHOW_W * SHOW_H);
    this.drawer = null;
    this.lut = null;
    this.last = '';
  }

  /**
   * Takes the art and builds the Palette lookup.
   * @param {{palette: number[], head: string[], body: string[]}} art parsed damdam.h
   */
  setArt(art) {
    this.drawer = new SceneDrawer(art);
    // Little-endian u32 over RGBA bytes is ABGR
    this.lut = Uint32Array.from(paletteOf(art), (rgb) => 0xff000000 | ((rgb & 0xff) << 16) | (rgb & 0xff00) | ((rgb >> 16) & 0xff));
    this.last = '';
  }

  /**
   * Draws the scene the clock is in; a frame equal to the last one costs nothing.
   * @param {SceneClock} clock scene and its start
   * @param {number} now free-running ms
   * @param {{p: import('./beat.js').BeatPos | null, meter: number, arcQ16: number, input?: object | null, tag?: string}} live Dance
   *        position, Hole arc, Song tag, and the inputs: tilt from the Board ảo, stall from the Play position
   */
  draw(clock, now, live) {
    const d = this.drawer;
    if (!d) return;
    clock.tick(now);
    const tag = live.tag ?? '';
    const n = Math.floor(now);
    if (clock.inOutro) {
      if (d.show.drawn) d.show = createShow();
      const t = Math.max(0, Math.floor(now - clock.outroSince));
      const key = `O${t}:${tag}`;
      if (key === this.last) return;
      this.last = key;
      d.outro(this.fb, t, live.meter, tag);
      for (let i = 0; i < this.fb.length; i++) this.px[i] = this.lut[this.fb[i]];
      this.ctx.putImageData(this.img, 0, 0);
      return;
    }
    const t = Math.max(0, Math.floor(now - clock.since));
    // Each Dance starts from a fresh show_t: nothing drawn yet
    if (clock.scene !== SCENE.DANCE && d.show.drawn) d.show = createShow();
    // A key per visible state, so unchanged frames skip the raster
    let key;
    switch (clock.scene) {
      case SCENE.BEGIN: key = `B${JSON.stringify(scenePose(SCENE.BEGIN, t))}`; break;
      case SCENE.READY: key = `R${JSON.stringify(scenePose(SCENE.READY, n).rig)}`; break;
      case SCENE.HOLE: key = t < K.SPIRAL_MS ? `S${t}` : `L${live.arcQ16}:${tag}`; break;
      default: {
        // Same Flip and same inputs as the last frame: nothing to draw; showUpdateIn applies the
        // stall's stiffness itself, so the key may only redraw more often, never less
        const i = showIn(live.input);
        key = t < K.RELEASE_MS ? `I${t}:${tag}` : `D${live.p ? `${live.p.beat}:${live.p.flip}` : ''}:${live.meter}:${i.lean}:${+i.panic}:${i.stall}`;
      }
    }
    if (key === this.last) return;
    this.last = key;
    // Raster in Palette indices, then expand through the lookup
    if (clock.scene === SCENE.BEGIN) d.begin(this.fb, t);
    else if (clock.scene === SCENE.READY) d.ready(this.fb, n);
    else if (clock.scene === SCENE.HOLE) d.hole(this.fb, t, n, live.arcQ16, tag);
    else d.dance(this.fb, t, live.p, live.meter, live.input ?? null, tag);
    for (let i = 0; i < this.fb.length; i++) this.px[i] = this.lut[this.fb[i]];
    this.ctx.putImageData(this.img, 0, 0);
  }
}
