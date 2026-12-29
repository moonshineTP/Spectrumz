/**
 * @file kit-panel.js
 * @brief The Board ảo on screen: the DISC1 wired as docs/assets/spectrumz-schematic.svg, with
 * the App's LCD mirror as its screen.
 *
 * It only shows and pokes; every rule lives in board-mock.js. USER sends its raw level, RESET
 * calls reset(), the plug is the one USB cable (power and Link), and turning the kit (drag it,
 * or hold ← →) sends the angle turned since the last frame, as a gyroscope would feel it. Let go
 * and the kit comes back upright, which the gyroscope feels too.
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

// The schematic's three wires: header pin (board coordinates), side rail, drop height and
// amplifier terminal (stage coordinates). The rails and drops are chosen so no two wires cross
const WIRES = [
  { name: '5V <0.1A', pin: 'P1-2', at: [5, 76], rail: 36, drop: 344, to: 86, term: '5V', colour: '#e0484f' },
  { name: 'GND', pin: 'P2-64', at: [181, 272], rail: 264, drop: 340, to: 114, term: 'GND', colour: '#907e6d' },
  { name: 'PA5', pin: 'P2-21', at: [181, 150], rail: 276, drop: 350, to: 142, term: 'L_IN', colour: '#f08c12' },
];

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
.kp-cone { transform-origin: 234px 400px; }
.kp-waves { opacity: 0; }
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
  const terminals = WIRES.map((w) =>
    `<circle cx="${w.to}" cy="368" r="3.5" fill="#f3d37a"/><text x="${w.to}" y="382" text-anchor="middle" fill="#fbf8f1">${w.term}</text>`).join('');
  const pins = WIRES.map((w) => {
    const [x, y] = w.at, left = x < BOARD.w / 2;
    return `<i class="kp-pin" style="left:${x}px;top:${y}px;background:${w.colour}"></i>` +
      `<span style="left:${left ? -18 : BOARD.w + 16}px;top:${y - 11}px;color:var(--sand)">${w.name}</span>` +
      `<span style="left:${left ? -18 : BOARD.w + 16}px;top:${y - 1}px;color:var(--sand);font-weight:400">${w.pin}</span>`;
  }).join('');
  return `
<svg viewBox="0 0 ${W} ${H}" fill="#c9b9a3">
  <g class="kp-guide" fill="none" stroke="var(--stone)">
    <path d="M${polar(-30, 168)} A168 168 0 0 1 ${polar(30, 168)}"/>${ticks}
    <line x1="${PIVOT.x}" y1="${PIVOT.y}" x2="${PIVOT.x}" y2="4" stroke-dasharray="4 4"/>
    <line class="kp-axis" x1="${PIVOT.x}" y1="${PIVOT.y}" stroke="var(--holly)" stroke-width="2"/>
  </g>
  <path class="kp-cable" fill="none" stroke="#4a78b0" stroke-width="4"/>
  <rect x="70" y="368" width="100" height="52" rx="5" fill="#24527a"/>
  <text x="120" y="408" text-anchor="middle" fill="#fbf8f1">Mạch khuếch đại</text>
  <path d="M170 394 H222 M170 408 H222" stroke="#2e9e6b" stroke-width="2" fill="none"/>
  <text x="196" y="390" text-anchor="middle">OUT+</text><text x="196" y="419" text-anchor="middle">OUT−</text>
  <g class="kp-cone"><rect x="222" y="390" width="12" height="22" fill="#8d9095"/><path d="M234 390 L254 374 V428 L234 412 Z" fill="#b9bcc0"/></g>
  <path class="kp-waves" d="M261 388 q8 13 0 26 M270 380 q15 21 0 42" stroke="var(--holly)" stroke-width="2" fill="none"/>
  <text x="240" y="368" text-anchor="middle">Loa thụ động</text>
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
  ${terminals.replaceAll('<text ', '<text stroke="none" ')}
</svg>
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
  stage.setAttribute('aria-label', 'Board ảo STM32F429I-DISC1 nối mạch khuếch đại và loa');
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

  // ← → turn the kit, unless the user is typing or picking in a field
  window.addEventListener('keydown', (e) => {
    if (!board || !ARROWS[e.key] || e.altKey || e.ctrlKey || e.metaKey || e.target.closest?.('input, select, textarea')) return;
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
    WIRES.forEach((w, i) => {
      const [x, y] = turned(w.at, deg);
      wires[i].setAttribute('d', `M${x.toFixed(1)} ${y.toFixed(1)} L${w.rail} ${y.toFixed(1)} V${w.drop} H${w.to} V368`);
    });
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
    stage.classList.toggle('kp-sounding', isMock ? !!board.sounding : (isHw && liveSounding));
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
      if (board || mode === 'board') pulled = false;
    },
    /** @param {{sounding?: boolean}} [opts] live hardware status */
    setLive({ sounding = false } = {}) {
      liveSounding = !!sounding;
    },
  };
}
