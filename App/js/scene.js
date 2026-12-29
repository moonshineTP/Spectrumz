/**
 * @file scene.js
 * @brief Mirror of Src/core/scene.{h,c}: the four Scenes' constants, the pose of Begin and
 *        Ready, and the Hole's ring arc, in the same integer maths (docs/scenes.md).
 *
 * Every C "/" here is Math.floor where the value cannot be negative and | 0 (truncation,
 * never a -0) where it can; parity.test.mjs checks the constants, sampled poses, whole-period
 * digests and the ring against App/tests/vectors.txt, which gen_vectors.c prints from the C core.
 */
import { showRig, showDance, THEME } from './show.js';

/** scene_t */
export const SCENE = Object.freeze({ BEGIN: 0, READY: 1, HOLE: 2, DANCE: 3 });
export const SCENE_NAME = ['Begin', 'Ready', 'Hole', 'Dance'];

/** The SCENE_* constants of scene.h, without the prefix; the "consts" vector line locks them. */
export const SCENE_K = Object.freeze({
  HOLE_MIN_MS: 3000, SPIRAL_MS: 600, RELEASE_MS: 400,
  Z_PERIOD_MS: 1000, Z_FLIGHT_MS: 2500, Z_COUNT: 3,
  NOD_PERIOD_MS: 3000, NOD_DROOP_MS: 2000, NOD_UP: -2, NOD_DOWN: 4,
  IDLE_BPM: 54, IDLE_METER: 3, IDLE_ZOOM: 2, RIG_NUM: 2, RIG_DEN: 3, IDLE_PERIOD_MS: 30000,
  STAGE_W: 240, RING_R: 48, RING_W: 6, INK_R: 56, RIM_W: 24, RIM_EDGE: 2, SPIRAL_HALF_TURNS: 3,
  TITLE_Y: 64, STATUS_Y: 90, CAT_X: 56, CAT_TOP: 122, CAT_FEET: 266, SHADOW_RX: 35, SHADOW_RY: 4,
  GLYPH_W: 7, GLYPH_H: 12, ZSLOT_X: 193, ZSLOT_Y: 46, ZSLOT_W: 21, ZSLOT_H: 36,
  Z_FROM_X: 146, Z_FROM_Y: 108, Z_VIA_X: 204, Z_VIA_Y: 96,
});

const K = SCENE_K;
const MS_PER_MIN = 60000;
const Z_ZOOM_TO = 3; // a flying z lands at the wordmark's zoom

/**
 * Ready's Du Dương at tMs (< IDLE_PERIOD_MS) on the synthetic 3/4 clock, in zoom-2 pixels (sway_rig).
 * @param {number} tMs milliseconds into the period
 * @returns {ReturnType<typeof showRig>} the rig
 */
function swayRig(tMs) {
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
 * Begin's nod at fMs (< NOD_PERIOD_MS): the body rests, the head sinks slowly, then lifts (nod_rig).
 * @param {number} fMs milliseconds into the nod
 * @returns {ReturnType<typeof showRig>} the rig, only head.y set
 */
function nodRig(fMs) {
  // Progress through the droop, or through the lift after it, in Q8; all terms >= 0
  const droop = fMs < K.NOD_DROOP_MS;
  const part = droop ? fMs : fMs - K.NOD_DROOP_MS, len = droop ? K.NOD_DROOP_MS : K.NOD_PERIOD_MS - K.NOD_DROOP_MS;
  const u = Math.floor((part * 256) / len);
  // Smoothstep 3u^2 - 2u^3 slows the head at both ends; the lift runs it backwards
  const e = Math.floor((3 * u * u - Math.floor((2 * u * u * u) / 256)) / 256);
  const down = droop ? e : 256 - e;
  const r = showRig(0, null, 0);
  r.head.y = K.NOD_UP + Math.floor(((K.NOD_DOWN - K.NOD_UP) * down) / 256);
  return r;
}

/** @returns {{x: number, y: number, zoomQ6: number, slot: number, on: boolean}} a z not in flight */
const restingZ = () => ({ x: 0, y: 0, zoomQ6: 0, slot: THEME.HOLLY, on: false });

/**
 * One flying z, ageMs (0..Z_FLIGHT_MS) after it left the head (flying_z).
 * @param {number} ageMs milliseconds in flight
 * @returns {ReturnType<typeof restingZ>} glyph top-left and size
 */
function flyingZ(ageMs) {
  // Ease in, e = u^2 in Q8: it lingers at the head, then slips quickly into the title
  const u = Math.floor((ageMs * 256) / K.Z_FLIGHT_MS), e = Math.floor((u * u) / 256);
  // Quadratic Bezier in Q16 weights (a + b + c = 65536): head top, out right, up to the slot
  const a = (256 - e) * (256 - e), b = 2 * (256 - e) * e, c = e * e;
  return {
    x: Math.floor((a * K.Z_FROM_X + b * K.Z_VIA_X + c * K.ZSLOT_X) / 65536),
    y: Math.floor((a * K.Z_FROM_Y + b * K.Z_VIA_Y + c * K.ZSLOT_Y) / 65536),
    // It grows from x1 to the wordmark's x3 along the same ease
    zoomQ6: 64 + Math.floor(((Z_ZOOM_TO - 1) * 64 * e) / 256),
    slot: THEME.HOLLY,
    on: true,
  };
}

/**
 * Where the Begin and Ready elements are, tMs after scene s began (scene_pose).
 * @param {number} s a SCENE value
 * @param {number} tMs milliseconds, a uint32
 * @returns {{rig: ReturnType<typeof showRig>, z: ReturnType<typeof restingZ>[], wordZ: boolean}} the pose;
 *          the k-th z since Begin sits in z[k % Z_COUNT]
 */
export function scenePose(s, tMs) {
  // Hole and Dance: rest rig, no z, no wordmark
  const pose = { rig: showRig(0, null, 0), z: Array.from({ length: K.Z_COUNT }, restingZ), wordZ: false };
  // Ready is awake: the sway, and the whole wordmark
  if (s === SCENE.READY) {
    pose.rig = swayRig(tMs % K.IDLE_PERIOD_MS);
    pose.wordZ = true;
  }
  // Begin is asleep: the nod, and the wordmark's z waits for the first landing
  if (s === SCENE.BEGIN) {
    pose.rig = nodRig(tMs % K.NOD_PERIOD_MS);
    pose.wordZ = tMs >= K.Z_FLIGHT_MS;
    // The latest launches, newest first; z number k left the head at k * Z_PERIOD_MS
    const newest = Math.floor(tMs / K.Z_PERIOD_MS);
    for (let back = 0; back < K.Z_COUNT && back <= newest; back++) {
      const k = newest - back, age = tMs - k * K.Z_PERIOD_MS;
      if (age <= K.Z_FLIGHT_MS) pose.z[k % K.Z_COUNT] = flyingZ(age);
    }
  }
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
