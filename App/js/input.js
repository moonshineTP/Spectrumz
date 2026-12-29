/**
 * @file input.js
 * @brief Src/core/input.c in JS, bit for bit: tilt from the gyroscope, presses from USER, and a
 *        song that stands still.
 *
 * The Board ảo runs the kit's input rules here, so its cat leans, and a press pauses or resumes
 * the song, exactly as on the kit; the LCD mirror follows a stall by the same clock. C "/"
 * truncates towards 0; the udeg products stay below 2^53, so plain
 * numbers are exact there and bit operators touch only int32 values. Results are never -0.
 * parity.test.mjs checks every function against the C core through gen_vectors.c.
 */

export const TILT_MAX_MDEG = 30000;       // the angle never goes past 30 degrees
export const TILT_DEAD_MDPS = 2000;       // turn rates below 2 degrees a second are noise
export const TILT_TAU_MS = 3000;          // the angle leaks to 1/e in 3 s
export const TILT_PANIC_ON_MDEG = 20000;  // the startled face appears here ...
export const TILT_PANIC_OFF_MDEG = 15000; // ... and stays until here
export const BUTTON_STABLE_MS = 20;       // a level counts once it has held this long
export const STALL_MS = 1200;             // a shorter gap in the song is nothing special
export const STALL_FALL_MS = 200;         // the last part of it, where the cat comes down
export const STALL_DONE = 255;            // stall_step's answer once the cat is down and glares

const UDEG_PER_MDEG = 1000;
const TILT_DT_CAP_MS = 100;  // a longer gap is a stall, not a turn
const LEAN_STEP_MDEG = 5000; // spacing of LEAN_Q8
const TILT_MAX_UDEG = TILT_MAX_MDEG * UDEG_PER_MDEG;
/** 72 * tan(angle) in Q8 px at 0, 5, ..., 30 degrees, as in input.c. */
export const LEAN_Q8 = Object.freeze([0, 1613, 3250, 4939, 6709, 8595, 10642]);

/**
 * A level kit: tilt_t from all zeros.
 * @returns {{udeg: number, panic: boolean}} angle in millionths of a degree, startled face
 */
export function createTilt() {
  return { udeg: 0, panic: false };
}

/**
 * The angle in thousandths of a degree: tilt_mdeg.
 * @param {{udeg: number}} t tilt
 * @returns {number} -TILT_MAX_MDEG..TILT_MAX_MDEG
 */
export function tiltMdeg(t) {
  // udeg is an int32, so | 0 is C's truncating division and never gives -0
  return (t.udeg / UDEG_PER_MDEG) | 0;
}

/**
 * Adds one gyroscope reading: tilt_step.
 * @param {{udeg: number, panic: boolean}} t tilt, updated in place
 * @param {number} rateMdps turn rate, thousandths of a degree a second, + clockwise (int32)
 * @param {number} dtMs time since the previous reading (uint32); at most 100 ms counts
 */
export function tiltStep(t, rateMdps, dtMs) {
  const rate = rateMdps | 0;
  const dt = Math.min(dtMs >>> 0, TILT_DT_CAP_MS);
  let a = t.udeg;
  // Integrate the turn; inside the dead zone the kit stands still (exactly 2000 turns)
  if (rate >= TILT_DEAD_MDPS || rate <= -TILT_DEAD_MDPS) a += rate * dt;
  // Leak towards 0, rounded up so the angle really gets there; size * dt < 2^53, exact
  const size = Math.abs(a);
  const leak = Math.floor((size * dt + TILT_TAU_MS - 1) / TILT_TAU_MS);
  a = a < 0 ? a + leak : a - leak;
  // Never past the largest angle
  t.udeg = a > TILT_MAX_UDEG ? TILT_MAX_UDEG : a < -TILT_MAX_UDEG ? -TILT_MAX_UDEG : a;
  // The startled face comes on at one angle and goes off at a smaller one, both inclusive
  const m = Math.abs(tiltMdeg(t));
  if (m >= TILT_PANIC_ON_MDEG) t.panic = true;
  else if (m <= TILT_PANIC_OFF_MDEG) t.panic = false;
}

/**
 * Sideways shift of the neck, 72 * tan(angle) px, cut towards 0: tilt_lean.
 * @param {{udeg: number}} t tilt
 * @returns {number} px at SHOW_ZOOM, + is right; 41 at 30 degrees
 */
export function tiltLean(t) {
  // Work on the size of the angle, so left and right mirror exactly
  const m = tiltMdeg(t), abs = Math.abs(m);
  const i = (abs / LEAN_STEP_MDEG) | 0, part = abs % LEAN_STEP_MDEG;
  // Straight line between two table entries; the last entry has nothing after it
  let q8 = LEAN_Q8[i];
  if (part) q8 += (((LEAN_Q8[i + 1] - LEAN_Q8[i]) * part) / LEAN_STEP_MDEG) | 0;
  // Shift the size, then put the sign back: rounds towards 0 both ways; | 0 turns -0 into 0
  return (m < 0 ? -(q8 >> 8) : q8 >> 8) | 0;
}

/**
 * A released button: button_t from all zeros.
 * @returns {{down: boolean, held: number}} accepted level, ms the raw level has disagreed
 */
export function createButton() {
  return { down: false, held: 0 };
}

/**
 * Feeds the raw button level: button_step.
 * @param {{down: boolean, held: number}} b button, updated in place
 * @param {boolean} rawDown raw level, true = pressed
 * @param {number} dtMs time since the previous reading (uint32), not capped
 * @returns {boolean} true exactly once per press, after BUTTON_STABLE_MS of the pressed level
 */
export function buttonStep(b, rawDown, dtMs) {
  const raw = !!rawDown;
  // The raw level agrees with the accepted one: any bounce so far is forgotten
  if (raw === b.down) {
    b.held = 0;
    return false;
  }
  // First sight of the other level: start counting at 1, whatever dt says
  if (b.held === 0) {
    b.held = 1;
    return false;
  }
  // uint32 sum, as in C; the level must hold longer than BUTTON_STABLE_MS
  b.held = (b.held + (dtMs >>> 0)) >>> 0;
  if (b.held <= BUTTON_STABLE_MS) return false;
  // Held long enough: accept it, and report only the way down
  b.down = raw;
  b.held = 0;
  return raw;
}

/**
 * A song that runs: stall_t from all zeros.
 * @returns {{stalled: boolean, ms: number}} stalled at the last call, ms since the first stalled call
 */
export function createStall() {
  return { stalled: false, ms: 0 };
}

/**
 * Follows whether the song stands still, for whatever reason, a pause or no data: stall_step.
 * @param {{stalled: boolean, ms: number}} s stall, updated in place
 * @param {boolean} stalled no sample sounds now, although the song has not ended
 * @param {number} dtMs time since the previous call (uint32)
 * @returns {number} 0 until STALL_MS - STALL_FALL_MS, then 1..254 while the cat comes down,
 *          STALL_DONE from STALL_MS on
 */
export function stallStep(s, stalled, dtMs) {
  const now = !!stalled;
  // The song runs, or has only just stopped: count from 0, for what came before still sounded
  if (!now || !s.stalled) {
    s.stalled = now;
    s.ms = 0;
    return 0;
  }
  // Count up to the limit and no further, so a long pause cannot overflow
  const left = STALL_MS - s.ms, dt = dtMs >>> 0;
  s.ms += dt < left ? dt : left;
  // The last STALL_FALL_MS ramp 1..STALL_DONE; ms - start >= 0 there, so | 0 is C's division
  const start = STALL_MS - STALL_FALL_MS;
  return s.ms < start ? 0 : 1 + ((((s.ms - start) * (STALL_DONE - 1)) / STALL_FALL_MS) | 0);
}
