/**
 * @file kit-panel.js
 * @brief The Board ảo on screen: the DISC1 wired as docs/assets/spectrumz-schematic.svg, with
 * the App's LCD mirror as its screen.
 *
 * It only shows and pokes; every rule lives in board-mock.js. USER sends its raw level, RESET
 * calls reset(), the plug is the one USB cable (power and Link), and turning the kit (drag it,
 * or hold ← →) sends the angle turned since the last frame, as a gyroscope would feel it. Let go
 * and the kit comes back upright, which the gyroscope feels too. The amplifier's knob sets how loud
 * the Board ảo sounds; as on the real board, the firmware never learns of it.
 * While USER holds the song paused, a note by the cable says the App is waiting for Credit.
 */

const W = 310, H = 430;                  // the stage, in design pixels
const PIVOT = { x: 155, y: 178 };        // the kit turns about its centre
const BOARD = { x: 62, y: 30, w: 186, h: 296 };
const MAX_DEG = 30;                      // user, 29-12-2026
const KEY_DEG_PER_S = 90;                // a held arrow key
const DRAG_DEG_PER_PX = 0.25;            // a drag of 120 stage pixels reaches 30 degrees
const MIN_PRESS_MS = 120;                // a finger's tap; the Board needs two reads inside it
const ARROWS = { ArrowLeft: -1, ArrowRight: 1 };

// The PAM8403 board (README schematic, cce7134): its 9 holes in one row, in mm from the far end,
// as on the real board; counted from the knob they read R, G, L, power +, power −, lout −, lout +,
// rout +, rout − (user, 30-12-2026). Here the board lies turned a quarter clockwise, never
// mirrored, so the row runs along its top edge and the knob sits on the left.
const AMP_PADS_MM = { 'rout−': 2.30, 'rout+': 4.84, 'lout+': 7.38, 'lout−': 9.92, 'power−': 15.00, 'power+': 17.54, L: 22.62, G: 25.16, R: 27.70 };
const AMP = { x: 12, y: 372, w: 196, h: 52, padY: 380, mm: 6 }; // stage px; 6 px per mm along the row
/** Stage x of each hole: R first, at the knob's end. */
export const AMP_PAD_X = Object.fromEntries(Object.entries(AMP_PADS_MM).map(([k, mm]) => [k, 44 + Math.round((AMP_PADS_MM.R - mm) * AMP.mm)]));
const AMP_GROUPS = [['input', ['R', 'G', 'L']], ['power', ['power+', 'power−']], ['lout', ['lout−', 'lout+']], ['rout', ['rout+', 'rout−']]];

// The volume knob, over the board's left edge. It turns 270 degrees between its two stops.
const KNOB = { x: 17, y: 398, r: 12, hit: 20, sweep: 270 };
const KNOB_START = 0.7;                  // where it stands when the page opens
const KNOB_KEYS = { ArrowUp: 0.05, ArrowRight: 0.05, ArrowDown: -0.05, ArrowLeft: -0.05, PageUp: 0.2, PageDown: -0.2, Home: -1, End: 1 };

/**
 * The amplifier's gain at a knob level. Ears hear ratios, so the gain falls with the square:
 * half way is 12 dB down, a tenth of the way 40 dB.
 * @param {number} level 0 (off) to 1
 * @returns {number} 0 to 1
 */
export const knobGain = (level) => level * level;

/**
 * The knob after the hand on it moved round its centre.
 * @param {number} level 0 to 1, before
 * @param {number} from the hand's angle before, radians
 * @param {number} to the hand's angle now, radians, clockwise +
 * @returns {number} the level now; at a stop the knob stays, and turns back at once
 */
export function turnKnob(level, from, to) {
  // The short way round, also across the ±180 degrees where atan2 jumps
  const d = Math.atan2(Math.sin(to - from), Math.cos(to - from));
  return Math.max(0, Math.min(1, level + (d * 180) / Math.PI / KNOB.sweep));
}

// The four wires from the kit: header pin (board coordinates), side rail, run height and hole.
// Each side nests its two wires so they never cross; but the left pins feed the power holes and
// the right pins the input holes further left, so the two sides must cross 4 times. There the
// lower runs hop over the higher wires' drops, as the README schematic does.
export const WIRES = [
  { name: '5V <0.1A', pin: 'P1-2', at: [5, 76], rail: 18, drop: 356, pad: 'power+', colour: '#e0484f' },
  { name: 'GND', pin: 'P1-64', at: [5, 272], rail: 28, drop: 350, pad: 'power−', colour: '#907e6d' },
  { name: 'GND', pin: 'P2-64', at: [181, 272], rail: 264, drop: 334, pad: 'G', colour: '#907e6d' },
  { name: 'PA5 DAC', pin: 'P2-21', at: [181, 150], rail: 276, drop: 342, pad: 'L', colour: '#f08c12' },
];
// The speaker's two wires: from lout − and lout + up, over, and down to the cone's terminals,
// nested so they do not cross; R, rout + and rout − stay free.
const SPEAKER_WIRES = [
  { pad: 'lout−', up: 360, side: 218, term: 394 },
  { pad: 'lout+', up: 366, side: 212, term: 408 },
];

/**
 * Where a kit wire runs along its height crosses another wire's drop into its hole, the run hops.
 * @param {(typeof WIRES)[number]} w the wire
 * @returns {number[]} the stage x of each hop, in the order the run passes them
 */
function hopsOf(w) {
  const x = AMP_PAD_X[w.pad], lo = Math.min(w.rail, x), hi = Math.max(w.rail, x);
  const hops = WIRES.filter((o) => o !== w && w.drop > o.drop).map((o) => AMP_PAD_X[o.pad]).filter((ox) => ox > lo && ox < hi);
  return hops.sort((a, b) => (x > w.rail ? a - b : b - a));
}

const clamp = (deg) => Math.max(-MAX_DEG, Math.min(MAX_DEG, deg));

/**
 * @brief Where the kit's angle goes in dtMs once nobody holds it (drag or arrow key released).
 * @param {number} deg angle now, degrees, clockwise +
 * @param {number} dtMs time since the last frame, ms
 * @returns {number} the new angle
 */
export function settle(deg, dtMs) {
  // A hand bringing it back: a steady speed, well above the gyroscope's dead zone, so the Board
  // feels the return just as it felt the turn
  const step = (KEY_DEG_PER_S * dtMs) / 1000;
  // Stop exactly upright instead of swinging past it
  return Math.abs(deg) <= step ? 0 : deg - Math.sign(deg) * step;
}

/** A point of the board, carried round the pivot by the board's angle. */
function turned([x, y], deg) {
  const r = (deg * Math.PI) / 180, dx = BOARD.x + x - PIVOT.x, dy = BOARD.y + y - PIVOT.y;
  return [PIVOT.x + dx * Math.cos(r) - dy * Math.sin(r), PIVOT.y + dx * Math.sin(r) + dy * Math.cos(r)];
}

/**
 * A kit wire's path at the kit's angle: from its header pin out to its rail, down to its run,
 * along the run with a small arc over each wire it crosses, then down into its hole.
 * @param {(typeof WIRES)[number]} w the wire
 * @param {number} deg the kit's angle, degrees, clockwise +
 * @returns {string} SVG path data, ending on the hole's centre
 */
export function wirePath(w, deg) {
  const [x, y] = turned(w.at, deg), to = AMP_PAD_X[w.pad], dir = Math.sign(to - w.rail);
  let d = `M${x.toFixed(1)} ${y.toFixed(1)} L${w.rail} ${y.toFixed(1)} V${w.drop}`;
  // A 4 px half circle over each crossing, bulging up whichever way the run goes
  for (const hx of hopsOf(w)) d += ` H${hx - 4 * dir} a4 4 0 0 ${dir > 0 ? 1 : 0} ${8 * dir} 0`;
  return `${d} H${to} V${AMP.padY}`;
}

/** The amplifier board drawn as the README draws it, turned a quarter clockwise. */
function ampMarkup() {
  const wired = Object.fromEntries([...WIRES.map((w) => [w.pad, w.colour]), ...SPEAKER_WIRES.map((s) => [s.pad, '#2e9e6b'])]);
  const mark = { R: 'R', G: 'G', L: 'L', 'power+': '+', 'power−': '−', 'lout−': '−', 'lout+': '+', 'rout+': '+', 'rout−': '−' };
  // The board, the chip, then the holes with their silk marks and groups; the knob is knobMarkup()
  let s = `<rect x="${AMP.x}" y="${AMP.y}" width="${AMP.w}" height="${AMP.h}" rx="3" fill="#1e7a4a" stroke="#145535" stroke-width="1.5"/>` +
    `<rect x="122" y="409" width="62" height="12" rx="2" fill="#1b1b1b"/><text x="153" y="418" text-anchor="middle" fill="#cfd4d9" style="font-size:8px">PAM8403</text>` +
    `<text x="70" y="419" text-anchor="middle" fill="#fbf8f1" style="font-weight:700">Ampli PAM8403</text>`;
  for (const [name, x] of Object.entries(AMP_PAD_X))
    s += `<circle cx="${x}" cy="${AMP.padY}" r="4.5" fill="#c9ced3" stroke="${wired[name] ?? '#8b9299'}" stroke-width="${wired[name] ? 2 : 1}"/>` +
      `<circle cx="${x}" cy="${AMP.padY}" r="2" fill="#3b4046"/>` +
      `<text x="${x}" y="${AMP.padY + 13}" text-anchor="middle" fill="#fbf8f1" style="font-size:8px">${mark[name]}</text>`;
  for (const [group, pads] of AMP_GROUPS) {
    const xs = pads.map((p) => AMP_PAD_X[p]);
    s += `<text x="${(Math.min(...xs) + Math.max(...xs)) / 2}" y="${AMP.padY + 23}" text-anchor="middle" fill="#fbf8f1" style="font-size:7px">${group}</text>`;
  }
  return s;
}

/** The knob: a dial with a mark, and 11 ticks round it that light up to the level. */
function knobMarkup() {
  const ticks = Array.from({ length: 11 }, (_, i) =>
    `<path class="kp-tick" d="M0 -14.5 V-17.5" transform="rotate(${(i / 10 - 0.5) * KNOB.sweep})"/>`).join('');
  return `<div class="kp-knob" role="slider" tabindex="0" aria-label="Núm âm lượng của ampli" aria-valuemin="0" aria-valuemax="100">
  <svg viewBox="${-KNOB.hit} ${-KNOB.hit} ${2 * KNOB.hit} ${2 * KNOB.hit}">${ticks}
    <circle r="${KNOB.r}" fill="#c9ced3" stroke="#8b9299" stroke-width="1.5"/><circle r="8" fill="#dfe3e6"/>
    <path class="kp-mark" d="M0 -4 V-10.5" stroke="#1b1b1b" stroke-width="2.5" stroke-linecap="round"/>
  </svg>
</div>`;
}

/** A point at `deg` from vertical and `len` from the pivot, for the tilt guides. */
const polar = (deg, len) => {
  const r = (deg * Math.PI) / 180;
  return [(PIVOT.x + len * Math.sin(r)).toFixed(1), (PIVOT.y - len * Math.cos(r)).toFixed(1)];
};

const CSS = `
.kp { position: relative; width: 100%; height: 100%; max-width: 420px; aspect-ratio: ${W} / ${H}; }
.kp-stage { position: absolute; left: 50%; top: 50%; width: ${W}px; height: ${H}px; user-select: none; text-align: left; }
.kp-stage svg { position: absolute; inset: 0; overflow: visible; font: 9px system-ui, sans-serif; }
.kp-front { pointer-events: none; }
.kp-guide { opacity: 0; transition: opacity .2s; }
.kp-tilting .kp-guide { opacity: 1; }
.kp-board { position: absolute; left: ${BOARD.x}px; top: ${BOARD.y}px; width: ${BOARD.w}px; height: ${BOARD.h}px;
  transform-origin: ${PIVOT.x - BOARD.x}px ${PIVOT.y - BOARD.y}px; background: #3f7a33; border: 1px solid #2c5a24;
  border-radius: 8px; box-sizing: border-box; cursor: grab; touch-action: none; }
.kp-board > * { position: absolute; }
.kp-board span { font-size: 8px; font-weight: 700; color: #fbf8f1; transform: translateX(-50%); white-space: nowrap; }
.kp-idle .kp-board { cursor: default; }
.kp-pins { top: 60px; bottom: 14px; width: 6px; background: radial-gradient(circle, #d9d9d9 1.6px, transparent 2px) 0 0 / 6px 7px; }
.kp-pin { width: 8px; height: 8px; margin: -4px; border-radius: 50%; border: 1px solid #f3d37a; box-sizing: border-box; }
.kp-board > button { padding: 0; margin: 0; min-width: 0; min-height: 0; }
.kp-btn { top: 17px; width: 26px; height: 26px; border: 0; border-radius: 4px; background: #c4c6c8; cursor: pointer; }
.kp-btn::after { content: ""; position: absolute; inset: 4px; border-radius: 50%; background: var(--cap);
  box-shadow: 0 2px 0 rgba(0, 0, 0, .45); transition: transform .05s, box-shadow .05s; }
.kp-btn.down::after { transform: translateY(2px) scale(.94); box-shadow: none; }
.kp-idle .kp-btn { opacity: .45; cursor: default; }
.kp-hw .kp-board, .kp-hw .kp-btn, .kp-hw .kp-plug { cursor: default; }
.kp-hw .kp-btn { opacity: .82; }
.kp-plug { left: 78px; top: -10px; width: 30px; height: 20px; border: 0; border-radius: 3px; background: #c4c6c8;
  box-shadow: inset 0 -8px 0 #9a9ea2; cursor: pointer; transition: transform .15s; z-index: 1; }
.kp-unplugged .kp-plug { transform: translateY(-14px); }
.kp-unplugged .kp-cable { stroke: var(--stone); stroke-dasharray: 3 3; }
.kp-screen { left: 12px; top: 60px; width: 162px; height: 216px; border: 3px solid #d5d8db; border-radius: 3px;
  box-sizing: content-box; margin: -3px; background: var(--ink); }
.kp-screen > #lcd { display: block; width: 100%; height: 100%; border: 0; border-radius: 0; }
.kp-off { position: absolute; inset: 0; background: var(--ink); opacity: 0; pointer-events: none; transition: opacity .1s; }
.kp-dark .kp-off { opacity: 1; }
.kp-knob { position: absolute; left: ${KNOB.x - KNOB.hit}px; top: ${KNOB.y - KNOB.hit}px; width: ${2 * KNOB.hit}px; height: ${2 * KNOB.hit}px;
  border-radius: 50%; cursor: grab; touch-action: none; }
.kp-knob:active { cursor: grabbing; }
.kp-tick { stroke: var(--stone); stroke-width: 1.5; }
.kp-tick.on { stroke: var(--holly); }
.kp-hw .kp-knob { cursor: default; opacity: .82; }
.kp-hw .kp-tick, .kp-hw .kp-vol { opacity: 0; }
.kp-cone { transform-origin: 234px 400px; }
.kp-waves { opacity: 0; transform-origin: 256px 401px; transform: scale(calc(.55 + .45 * var(--kp-level))); }
.kp-sounding .kp-waves { opacity: 1; animation: kp-wave .5s linear infinite; }
.kp-sounding .kp-cone { animation: kp-cone .25s ease-in-out infinite alternate; }
@keyframes kp-cone { to { transform: scale(1.08); } }
@keyframes kp-wave { 50% { opacity: .25; } }
@media (prefers-reduced-motion: reduce) { .kp-sounding .kp-cone, .kp-sounding .kp-waves { animation: none; } }
`;

/** The stage's markup: a back layer (guides, cable, amplifier, speaker), the kit, the wires. */
function markup() {
  // Ticks at 0, ±10, ±20 and ±30 degrees on the arc behind the kit
  const ticks = [-30, -20, -10, 0, 10, 20, 30].map((a) =>
    `<line x1="${polar(a, 163)[0]}" y1="${polar(a, 163)[1]}" x2="${polar(a, 173)[0]}" y2="${polar(a, 173)[1]}"/>`).join('');
  // The speaker's wires: up from their holes, across, down to the cone
  const speaker = SPEAKER_WIRES.map((s) =>
    `M${AMP_PAD_X[s.pad]} ${AMP.padY} V${s.up} H${s.side} V${s.term} H222`).join(' ');
  const pins = WIRES.map((w) => {
    const [x, y] = w.at, left = x < BOARD.w / 2;
    // Both lines stand above the wire and close to the board, so no wire strikes them through
    const at = `left:${left ? -3 : BOARD.w + 2}px;transform:translateX(${left ? -100 : 0}%);color:var(--sand)`;
    return `<i class="kp-pin" style="left:${x}px;top:${y}px;background:${w.colour}"></i>` +
      `<span style="${at};top:${y - 23}px">${w.name}</span><span style="${at};top:${y - 13}px;font-weight:400">${w.pin}</span>`;
  }).join('');
  return `
<svg viewBox="0 0 ${W} ${H}" fill="#c9b9a3">
  <g class="kp-guide" fill="none" stroke="var(--stone)">
    <path d="M${polar(-30, 168)} A168 168 0 0 1 ${polar(30, 168)}"/>${ticks}
    <line x1="${PIVOT.x}" y1="${PIVOT.y}" x2="${PIVOT.x}" y2="4" stroke-dasharray="4 4"/>
    <line class="kp-axis" x1="${PIVOT.x}" y1="${PIVOT.y}" stroke="var(--holly)" stroke-width="2"/>
  </g>
  <path class="kp-cable" fill="none" stroke="#4a78b0" stroke-width="4"/>
  ${ampMarkup()}
  <path d="${speaker}" stroke="#2e9e6b" stroke-width="2" fill="none" stroke-linejoin="round"/>
  <text x="226" y="391" text-anchor="middle" style="font-size:8px">−</text><text x="226" y="420" text-anchor="middle" style="font-size:8px">+</text>
  <g class="kp-cone"><rect x="222" y="390" width="12" height="22" fill="#8d9095"/><path d="M234 390 L254 374 V428 L234 412 Z" fill="#b9bcc0"/></g>
  <path class="kp-waves" d="M261 388 q8 13 0 26 M270 380 q15 21 0 42" stroke="var(--holly)" stroke-width="2" fill="none"/>
  <text x="250" y="366" text-anchor="middle">Loa thụ động</text>
  <text class="kp-vol" x="-4" y="369" style="font-size:8px">Âm lượng <tspan class="kp-vol-now" fill="var(--holly)" style="font-weight:700"></tspan></text>
  <text class="kp-deg" x="6" y="14" style="font-size:14px;font-weight:700" fill="var(--holly)"></text>
  <g role="status" text-anchor="end">
    <text class="kp-wait" x="${W - 2}" y="12" style="font-size:11px;font-weight:700" fill="var(--holly)"></text>
    <text class="kp-wait-why" x="${W - 2}" y="25"></text>
  </g>
</svg>
<div class="kp-board" title="Kéo bo, hoặc giữ ← →, để nghiêng">
  <button type="button" class="kp-plug" aria-label="Cáp USB ST-LINK: cắm hoặc rút"></button>
  <span style="left:93px;top:12px">USB ST-LINK</span>
  <button type="button" class="kp-btn kp-user" style="left:35px;--cap:#1f7fe0" aria-label="Nút USER (PA0): tạm dừng hoặc phát tiếp"></button>
  <span style="left:48px;top:44px">USER</span>
  <button type="button" class="kp-btn kp-reset" style="left:125px;--cap:#1c1c1e" aria-label="Nút RESET (NRST): khởi động lại Board"></button>
  <span style="left:138px;top:44px">RESET</span>
  <i style="left:159px;top:40px;width:12px;height:12px;background:#171717;border-radius:2px"></i>
  <div class="kp-pins" style="left:2px"></div><div class="kp-pins" style="right:2px"></div>
  <div class="kp-screen"><div class="kp-off"></div></div>
  <span style="left:93px;top:281px">STM32F429I-DISC1</span>
  ${pins}
</div>
<svg class="kp-front" viewBox="0 0 ${W} ${H}" fill="none" stroke-width="2.5" stroke-linejoin="round" stroke-linecap="round">
  ${WIRES.map((w) => `<path class="kp-wire" stroke="${w.colour}"/>`).join('')}
</svg>
${knobMarkup()}
`;
}

/**
 * @brief Builds the kit inside `el` and keeps it in step with the Board ảo or hardware mirror.
 * @param {HTMLElement} el the App's #kit box, already holding canvas#lcd
 * @param {?import('./board-mock.js').MockBoard} board the Board ảo, or null
 * @param {{onPlug?: () => void}} [opt] onPlug connects a Board ảo when the plug goes in
 * @returns {{setBoard: (b: ?object, mode?: 'idle' | 'mock' | 'board') => void, setLive: (opts?: {sounding?: boolean}) => void}}
 */
export function mountKitPanel(el, board, { onPlug } = {}) {
  if (!document.getElementById('kp-style')) {
    const style = Object.assign(document.createElement('style'), { id: 'kp-style', textContent: CSS });
    document.head.append(style);
  }
  const wrap = Object.assign(document.createElement('div'), { className: 'kp' });
  const stage = Object.assign(document.createElement('div'), { className: 'kp-stage', innerHTML: markup() });
  stage.setAttribute('role', 'group');
  stage.setAttribute('aria-label', 'Board ảo STM32F429I-DISC1 nối ampli PAM8403 và loa');
  wrap.append(stage);
  const $ = (sel) => stage.querySelector(sel);
  const kit = $('.kp-board'), axis = $('.kp-axis'), cable = $('.kp-cable'), readout = $('.kp-deg');
  const wires = [...stage.querySelectorAll('.kp-wire')];
  const wait = $('.kp-wait'), why = $('.kp-wait-why');
  // The App's canvas becomes the kit's screen: same element, its pixels stay the App's
  $('.kp-screen').prepend(el.querySelector('#lcd'));
  el.replaceChildren(wrap);
  // Scale the fixed stage into whatever the App gives the box
  new ResizeObserver(() => {
    const s = Math.min(wrap.clientWidth / W, wrap.clientHeight / H);
    stage.style.transform = `translate(-50%, -50%) scale(${s})`;
  }).observe(wrap);

  let mode = board ? 'mock' : 'idle';
  let liveSounding = false;
  let deg = 0;          // the kit's physical angle, degrees, clockwise +
  let drag = null;      // {x, from, sign, to} while the pointer holds the kit
  let keyDir = 0;       // -1 or 1 while an arrow key is held
  let pulled = false;   // the user pulled the plug: the kit has no power
  let level = KNOB_START; // the amplifier's knob, 0 (off) to 1
  let last = performance.now();

  /** A push button: down() when it goes in, up() when it comes out, never sooner than MIN_PRESS_MS. */
  function button(node, down, up) {
    let held = false, since = 0, timer = 0;
    const press = () => {
      if (held || !board) return;
      clearTimeout(timer);
      held = true;
      since = performance.now();
      node.classList.add('down');
      down();
    };
    const release = () => {
      if (!held) return;
      held = false;
      node.classList.remove('down');
      timer = setTimeout(up, Math.max(0, MIN_PRESS_MS - (performance.now() - since)));
    };
    node.addEventListener('pointerdown', (e) => { node.setPointerCapture(e.pointerId); press(); });
    for (const type of ['pointerup', 'pointercancel', 'lostpointercapture', 'blur']) node.addEventListener(type, release);
    // Space or Enter held on the focused button is a finger held on it
    node.addEventListener('keydown', (e) => { if (e.key === ' ' || e.key === 'Enter') { e.preventDefault(); if (!e.repeat) press(); } });
    node.addEventListener('keyup', (e) => { if (e.key === ' ' || e.key === 'Enter') { e.preventDefault(); release(); } });
  }
  button($('.kp-user'), () => board?.setButton(true), () => board?.setButton(false));
  // NRST holds the chip while pressed and boots it on release
  button($('.kp-reset'), () => {}, () => board?.reset());

  // The plug: out powers the kit off, in boots it; with no Board ảo it asks the App for one.
  // In real-board mode, the physical USB cable controls power and Link.
  $('.kp-plug').addEventListener('click', () => {
    if (mode === 'board') return;
    pulled = !!board?.plugged;
    if (board) board.setPlugged(!board.plugged);
    else onPlug?.();
  });

  // Drag like a steering wheel: rightwards is clockwise above the pivot, anticlockwise below it
  kit.addEventListener('pointerdown', (e) => {
    if (!board || e.target.closest('button')) return;
    e.preventDefault();
    kit.setPointerCapture(e.pointerId);
    const box = stage.getBoundingClientRect(), s = box.width / W;
    drag = { x: e.clientX, from: deg, sign: e.clientY < box.top + PIVOT.y * s ? 1 : -1, s, to: deg };
  });
  kit.addEventListener('pointermove', (e) => {
    if (drag) drag.to = clamp(drag.from + (drag.sign * (e.clientX - drag.x) * DRAG_DEG_PER_PX) / drag.s);
  });
  for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) kit.addEventListener(type, () => { drag = null; });

  // The amplifier's knob: turn it round its centre, roll the wheel over it, or use the arrow keys.
  // It is not wired to the kit, so it turns with no Board ảo too, and keeps its place.
  const knob = $('.kp-knob'), knobMark = $('.kp-mark'), ticks = [...stage.querySelectorAll('.kp-tick')];
  /** Turns the knob to a level: the dial, its number, and the sound. */
  function setLevel(to) {
    level = Math.round(Math.max(0, Math.min(1, to)) * 1000) / 1000;
    const text = level > 0 ? `${Math.round(level * 100)}%` : 'Tắt';
    knobMark.setAttribute('transform', `rotate(${(level - 0.5) * KNOB.sweep})`);
    ticks.forEach((t, i) => t.classList.toggle('on', level > 0 && i / 10 <= level + 1e-6));
    $('.kp-vol-now').textContent = text;
    knob.setAttribute('aria-valuenow', Math.round(level * 100));
    knob.setAttribute('aria-valuetext', text);
    stage.style.setProperty('--kp-level', level);
    board?.dac.setVolume(knobGain(level));
  }
  let hand = null; // the hand's angle round the knob while it holds it, radians
  /** The pointer's angle round the knob's centre, clockwise from the right. */
  const angleOf = (e) => {
    const box = knob.getBoundingClientRect();
    return Math.atan2(e.clientY - box.top - box.height / 2, e.clientX - box.left - box.width / 2);
  };
  knob.addEventListener('pointerdown', (e) => {
    if (mode === 'board') return; // the real amplifier's knob is on the desk
    knob.setPointerCapture(e.pointerId);
    hand = angleOf(e);
  });
  knob.addEventListener('pointermove', (e) => {
    if (hand === null) return;
    const now = angleOf(e);
    setLevel(turnKnob(level, hand, now));
    hand = now;
  });
  for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) knob.addEventListener(type, () => { hand = null; });
  knob.addEventListener('wheel', (e) => {
    if (mode === 'board' || !e.deltaY) return;
    e.preventDefault();
    setLevel(level - Math.sign(e.deltaY) * 0.05);
  }, { passive: false });
  knob.addEventListener('keydown', (e) => {
    if (mode === 'board' || !KNOB_KEYS[e.key] || e.altKey || e.ctrlKey || e.metaKey) return;
    e.preventDefault();
    setLevel(level + KNOB_KEYS[e.key]);
  });
  setLevel(level);

  // ← → turn the kit, unless the user is typing or picking in a field, or on the volume knob
  window.addEventListener('keydown', (e) => {
    if (!board || !ARROWS[e.key] || e.altKey || e.ctrlKey || e.metaKey || e.target.closest?.('input, select, textarea, [role=slider]')) return;
    e.preventDefault();
    keyDir = ARROWS[e.key];
  });
  window.addEventListener('keyup', (e) => { if (ARROWS[e.key] === keyDir) keyDir = 0; });
  window.addEventListener('blur', () => { keyDir = 0; });

  /** Writes text only when it changes, so a screen reader hears it once. */
  function say(node, text) { if (node.textContent !== text) node.textContent = text; }

  /** Between App and Board: why no PCM flows while the song is paused. */
  function drawWait() {
    const flow = board?.pauseFlow;
    const kb = (bytes) => Math.floor(bytes / 1024);
    say(wait, !flow ? '' : flow.all ? '⏸ Tạm dừng' : '⏸ App chờ Credit');
    say(why, !flow ? '' : flow.all ? 'cả bài đã gửi xong' : `Credit ${kb(flow.credit)} KB · nhận ${kb(flow.received)} KB`);
  }

  /** Draws the kit, its wires and its guides at the current angle and state. */
  function draw() {
    const isMock = mode === 'mock' && !!board;
    const isHw = mode === 'board';
    const pluggedIn = isHw || (isMock && board.plugged);
    kit.style.transform = `rotate(${deg.toFixed(2)}deg)`;
    WIRES.forEach((w, i) => wires[i].setAttribute('d', wirePath(w, deg)));
    const [cx, cy] = turned([93, pluggedIn ? -10 : -24], deg);
    cable.setAttribute('d', `M${PIVOT.x} -6 Q${PIVOT.x} 8 ${cx.toFixed(1)} ${cy.toFixed(1)}`);
    const [ax, ay] = polar(deg, 188);
    axis.setAttribute('x2', ax);
    axis.setAttribute('y2', ay);
    const tilting = Math.abs(deg) >= 0.5 || !!drag || !!keyDir;
    readout.textContent = tilting ? `⊙ z  ${deg > 0 ? '+' : ''}${Math.round(deg)}°` : '';
    kit.title = isMock
      ? 'Kéo bo, hoặc giữ ← →, để nghiêng'
      : isHw
        ? 'Đang nối Board cứng: thao tác nút USER và nghiêng trực tiếp trên kit'
        : 'Kết nối Board cứng hoặc Board ảo để bắt đầu';
    stage.classList.toggle('kp-tilting', tilting);
    stage.classList.toggle('kp-idle', mode === 'idle');
    stage.classList.toggle('kp-hw', isHw);
    stage.classList.toggle('kp-unplugged', !pluggedIn);
    stage.classList.toggle('kp-dark', isMock && (pulled || !board.running));
    stage.classList.toggle('kp-sounding', isMock ? board.sounding && level > 0 : (isHw && liveSounding));
    knob.title = isHw ? 'Đang nối Board cứng: vặn núm trên ampli thật' : 'Vặn núm, lăn chuột, hoặc phím ↑ ↓';
    drawWait();
  }

  /** Each frame: move the kit, tell the Board how far it turned, draw. */
  function frame(now) {
    const dt = Math.max(0, Math.min(100, now - last));
    last = now;
    const before = deg;
    if (drag) deg = drag.to;
    else if (keyDir) deg = clamp(deg + (keyDir * KEY_DEG_PER_S * dt) / 1000);
    else deg = clamp(settle(deg, dt));
    board?.turn((deg - before) * 1000);
    draw();
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);

  return {
    /**
     * @param {?object} next the Board ảo now linked, or null
     * @param {'idle' | 'mock' | 'board'} [nextMode] connection mode
     */
    setBoard(next, nextMode = next ? 'mock' : 'idle') {
      if (next === board && nextMode === mode) return;
      board = next ?? null;
      mode = nextMode;
      liveSounding = false;
      drag = null;
      keyDir = 0;
      hand = null;
      if (board || mode === 'board') pulled = false;
      // The new Board ảo's sound comes through the same amplifier
      board?.dac.setVolume(knobGain(level));
    },
    /** @param {{sounding?: boolean}} [opts] live hardware status */
    setLive({ sounding = false } = {}) {
      liveSounding = !!sounding;
    },
  };
}
