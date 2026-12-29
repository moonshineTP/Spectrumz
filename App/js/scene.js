/**
 * @file scene.js
 * @brief Mirror of Src/core/scene.{h,c}: the four Scenes' constants, the pose of Begin and
 *        Ready, and the Hole's ring arc, in the same integer maths (docs/scenes.md).
 *
 * Every C "/" here is Math.floor where the value cannot be negative and Math.trunc where it
 * can; parity.test.mjs checks the constants, sampled poses, whole-period digests and the ring
 * against App/tests/vectors.txt, which gen_vectors.c prints from the C core.
 */
import { showRig, showDance, THEME } from './show.js';

/** scene_t */
export const SCENE = Object.freeze({ BEGIN: 0, READY: 1, HOLE: 2, DANCE: 3 });
export const SCENE_NAME = ['Begin', 'Ready', 'Hole', 'Dance'];

/** The SCENE_* constants of scene.h, without the prefix; the "consts" vector line locks them. */
export const SCENE_K = Object.freeze({
  HOLE_MIN_MS: 3000, SPIRAL_MS: 600, RELEASE_MS: 400, Z_PERIOD_MS: 3000, Z_FLIGHT_MS: 1500,
  IDLE_BPM: 54, IDLE_METER: 3, IDLE_ZOOM: 2, RIG_NUM: 2, RIG_DEN: 3, IDLE_PERIOD_MS: 30000,
  STAGE_W: 240, RING_R: 48, RING_W: 6, INK_R: 56, RIM_W: 24, RIM_EDGE: 2, SPIRAL_HALF_TURNS: 3,
  CAT_X: 56, CAT_TOP: 20, CAT_FEET: 164, SHADOW_RX: 35, SHADOW_RY: 4, GOLD_Y: 198,
  GLYPH_W: 7, GLYPH_H: 12, ZSLOT_X: 193, ZSLOT_Y: 180, ZSLOT_W: 21, ZSLOT_H: 36,
  Z_FROM_X: 144, Z_FROM_Y: 22, Z_VIA_X: 232, Z_VIA_Y: 70,
});

const K = SCENE_K;
const MS_PER_MIN = 60000;
const Z_ZOOM_TO = 3; // the flying z lands at the wordmark's zoom

/**
 * Du Dương at tMs (< IDLE_PERIOD_MS) on the synthetic 3/4 clock, in zoom-2 pixels (idle_rig).
 * @param {number} tMs milliseconds into the period
 * @returns {ReturnType<typeof showRig>} the rig
 */
function idleRig(tMs) {
  // Beats elapsed = t * BPM / 60,000 exactly: whole beats, and the remainder as the phase
  const q = tMs * K.IDLE_BPM;
  const beat = Math.floor(q / MS_PER_MIN), flip = q % MS_PER_MIN;
  const p = { beat, count: beat, flip, flips: MS_PER_MIN, barBeat: beat % K.IDLE_METER, phaseQ16: Math.floor((flip * 65536) / MS_PER_MIN) };
  const r = showRig(showDance(K.IDLE_METER), p, K.IDLE_METER);
  // Zoom 3 to zoom 2; C truncates toward zero, and | 0 does too without leaving a -0
  const scale = (v) => ((v * K.RIG_NUM) / K.RIG_DEN) | 0;
  r.body.x = scale(r.body.x);
  r.body.y = scale(r.body.y);
  r.body.lean = scale(r.body.lean);
  r.head.x = scale(r.head.x);
  r.head.y = scale(r.head.y);
  return r;
}

/**
 * The flying z at fMs (< Z_PERIOD_MS) into its cycle, on for the closed flight [0, 1500] (flying_z).
 * @param {number} fMs milliseconds into the z cycle
 * @returns {{x: number, y: number, zoomQ6: number, slot: number, on: boolean}} glyph top-left and size
 */
function flyingZ(fMs) {
  // Off between landing and the next take-off
  const z = { x: 0, y: 0, zoomQ6: 0, slot: THEME.HOLLY, on: false };
  if (fMs > K.Z_FLIGHT_MS) return z;
  // Smoothstep ease in Q8: e = 3u^2 - 2u^3, 0 at take-off and 256 on landing; all terms >= 0
  const u = Math.floor((fMs * 256) / K.Z_FLIGHT_MS);
  const e = Math.floor((3 * u * u - Math.floor((2 * u * u * u) / 256)) / 256);
  // Quadratic Bezier in Q16 weights (a + b + c = 65536): head top, out right, down to the slot
  const a = (256 - e) * (256 - e), b = 2 * (256 - e) * e, c = e * e;
  z.x = Math.floor((a * K.Z_FROM_X + b * K.Z_VIA_X + c * K.ZSLOT_X) / 65536);
  z.y = Math.floor((a * K.Z_FROM_Y + b * K.Z_VIA_Y + c * K.ZSLOT_Y) / 65536);
  // It grows from x1 to the wordmark's x3 along the same ease
  z.zoomQ6 = 64 + Math.floor(((Z_ZOOM_TO - 1) * 64 * e) / 256);
  z.on = true;
  return z;
}

/**
 * Where the Begin and Ready elements are, tMs after scene s began (scene_pose).
 * @param {number} s a SCENE value
 * @param {number} tMs milliseconds, a uint32
 * @returns {{rig: ReturnType<typeof showRig>, z: ReturnType<typeof flyingZ>, wordZ: boolean}} the pose
 */
export function scenePose(s, tMs) {
  // Hole and Dance: rest rig, no z, no wordmark
  const pose = { rig: showRig(0, null, 0), z: { x: 0, y: 0, zoomQ6: 0, slot: THEME.HOLLY, on: false }, wordZ: false };
  if (s !== SCENE.BEGIN && s !== SCENE.READY) return pose;
  // Both idle scenes sway; only Begin flies the z, and its wordmark waits for the first landing
  pose.rig = idleRig(tMs % K.IDLE_PERIOD_MS);
  pose.wordZ = s === SCENE.READY || tMs >= K.Z_FLIGHT_MS;
  if (s === SCENE.BEGIN) pose.z = flyingZ(tMs % K.Z_PERIOD_MS);
  return pose;
}

/**
 * The Hole's ring arc, min(t / HOLE_MIN_MS, buffered / cap), in Q0.16 (scene_ring_q16).
 * @param {number} tMs milliseconds since START, a uint32
 * @param {number} buffered bytes in the Playout buffer, a uint32
 * @param {number} cap Playout buffer size; 0 counts as full
 * @returns {number} 0..65535
 */
export function sceneRingQ16(tMs, buffered, cap) {
  // Each term saturates at 65535; buffered * 65536 stays exact in a double below 2^37
  const byTime = tMs >= K.HOLE_MIN_MS ? 65535 : Math.floor((tMs * 65536) / K.HOLE_MIN_MS);
  const byFill = cap === 0 || buffered >= cap ? 65535 : Math.floor((buffered * 65536) / cap);
  // The arc waits for the slower of time and buffer
  return Math.min(byTime, byFill);
}
