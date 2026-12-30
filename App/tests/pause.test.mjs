/**
 * @file pause.test.mjs
 * @brief Pause (protocol.md §Pause, F7) on the Board ảo: random pauses lose and repeat nothing.
 *
 * The property is checked on what the DAC sounds, not on what reaches it: every sample of the
 * song comes out exactly once and in order, however often and however long the Board pauses.
 */

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { MockBoard, ManualDac } from '../js/board-mock.js';
import { MockTransport } from '../js/transport.js';
import { LinkSession } from '../js/session.js';
import { buildSpz, spzSections } from '../js/spz.js';
import { STATE, MSG, songStill } from '../js/link.js';
import { createStall, stallStep, STALL_MS, STALL_DONE } from '../js/input.js';

const CAP = 4096;

/** @returns {() => number} seeded random numbers in [0, 1), so a failing run repeats */
function random(seed) {
  return () => {
    seed = (seed + 0x6d2b79f5) | 0;
    let t = Math.imul(seed ^ (seed >>> 15), 1 | seed);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/** @returns {object} a 1.5 s song with a ramp, so any lost or repeated sample shows */
function song() {
  const pcm = Int16Array.from({ length: 33075 }, (_, i) => (i * 7) % 65536 - 32768);
  const marks = Uint32Array.from({ length: 4 }, (_, i) => i * 11025);
  return { sampleRate: 22050, meter: 4, firstDownbeat: 0, marks, pcm };
}

/**
 * Builds a Board ảo that records every sample its DAC sounds, and closes it with the test.
 * @param {import('node:test').TestContext} t the test, for its after hook
 * @param {(board: MockBoard) => void} user the person at the USER button, called once per tick
 * @param {object} [live] liveness periods for both sides
 */
function rig(t, user, live = {}) {
  const dac = new ManualDac(CAP, 0);
  const board = new MockBoard(dac, { cap: CAP, statusMs: 2, silentMs: live.silentMs });
  const sounded = [];
  let noisy = 0; // blocks that made sound while paused
  const render = dac.dac.render.bind(dac.dac);
  dac.dac.render = (out) => {
    const n = render(out);
    for (let i = 0; i < n; i++) sounded.push(out[i] * 32768);
    if (board.state === STATE.PAUSED && (n || out.some((v) => v !== 0))) noisy++;
    return n;
  };
  const tick = board.tick.bind(board);
  board.tick = () => {
    user(board);
    // The DMA keeps running through a pause, so time steps in every state but idle
    if (board.state !== STATE.IDLE) dac.advance(512);
    tick();
  };
  const session = new LinkSession(new MockTransport(board, 1e9), live);
  t.after(() => session.close());
  return { board, session, sounded, noisy: () => noisy };
}

for (const seed of [1, 2, 3, 4, 5]) {
  test(`random pauses (seed ${seed}): every sample sounds exactly once, in order`, async (t) => {
    const rand = random(seed);
    let left = 0, pauses = 0;
    // Pause at a random tick, for a random number of ticks
    const { session, sounded, noisy } = rig(t, (board) => {
      if (board.state === STATE.PAUSED) {
        if (--left <= 0) board.setPaused(false);
      } else if (board.state === STATE.PLAYING && rand() < 0.15) {
        left = 1 + Math.floor(rand() * 12);
        board.setPaused(true);
        pauses++;
      }
    });
    // Play position and Credit stand still for as long as each pause lasts
    let held = null, moved = 0;
    session.onStatus = (st) => {
      if (st.state !== STATE.PAUSED) { held = null; return; }
      held ??= st;
      if (st.playPos !== held.playPos || st.credit !== held.credit) moved++;
    };
    await session.hello();
    const s = song();
    const fin = await session.play(buildSpz(s), new AbortController().signal);
    assert.ok(pauses >= 5, `only ${pauses} pauses: the test proves little`);
    assert.equal(fin.state, STATE.DONE);
    assert.equal(fin.underruns, 0);
    assert.equal(sounded.length, s.pcm.length);
    assert.equal(sounded.findIndex((v, i) => v !== s.pcm[i]), -1);
    assert.equal(noisy(), 0);
    assert.equal(moved, 0);
  });
}

test('a long pause with the whole song sent does not end Play', async (t) => {
  let until = 0, paused = false;
  // Pause once, after the last PCM, for longer than the App's end-of-song stall window
  const { session, sounded } = rig(t, (board) => {
    if (!paused && board.state === STATE.PLAYING && board.received === board.total) {
      paused = true;
      until = performance.now() + 300;
      board.setPaused(true);
    } else if (board.state === STATE.PAUSED && performance.now() >= until) board.setPaused(false);
  }, { stallMs: 80 });
  await session.hello();
  const s = song();
  const fin = await session.play(buildSpz(s), new AbortController().signal);
  assert.ok(paused);
  assert.equal(fin.state, STATE.DONE);
  assert.equal(sounded.length, s.pcm.length);
});

/** @returns {MockBoard} a Board ảo with no timer, its button and clock driven by the test */
function still() {
  const board = new MockBoard(new ManualDac(CAP, 0), { cap: CAP, statusMs: 0 });
  board.state = STATE.PLAYING;
  return board;
}

/**
 * Holds the raw USER level for a while, in 1 ms steps.
 * @param {MockBoard} board Board ảo
 * @param {boolean} down raw level
 * @param {number} ms how long
 */
function drive(board, down, ms) {
  board.setButton(down);
  for (let i = 0; i < ms; i++) board.stepInputs(1);
}

test('USER: 20 presses, bounce and all, make exactly 10 pauses and 10 resumes', () => {
  const board = still();
  const seen = [];
  for (let i = 0; i < 20; i++) {
    // Four bounces on the way down, four on the way up
    for (let b = 0; b < 4; b++) { drive(board, true, 3); drive(board, false, 3); }
    drive(board, true, 60);
    for (let b = 0; b < 4; b++) { drive(board, false, 3); drive(board, true, 3); }
    drive(board, false, 60);
    seen.push(board.state);
  }
  assert.deepEqual(seen, Array.from({ length: 20 }, (_, i) => (i % 2 ? STATE.PLAYING : STATE.PAUSED)));
  assert.equal(board.dac.dac.paused, false);
});

test('USER does nothing outside a playing or paused song; RESET forgets a pause', () => {
  const board = still();
  // Idle, loading and done ignore the button
  for (const state of [STATE.IDLE, STATE.LOADING, STATE.DONE]) {
    board.state = state;
    drive(board, true, 60);
    drive(board, false, 60);
    assert.equal(board.state, state);
    assert.equal(board.dac.dac.paused, false);
  }
  board.state = STATE.PLAYING;
  board.setPaused(true);
  board.reset();
  assert.equal(board.state, STATE.IDLE);
  assert.equal(board.dac.dac.paused, false);
});

test('PCM within the granted Credit is still accepted while paused', () => {
  const board = still();
  board.handle(MSG.START, spzSections(buildSpz(song())).start);
  board.state = STATE.PLAYING;
  board.setPaused(true);
  // A frame that was on the wire when the Board paused
  board.handle(MSG.PCM, new Uint8Array(512));
  assert.equal(board.received, 256);
  assert.equal(board.dac.dac.ring.buffered(), 256);
});

test('the App falling silent during a pause drops the song and shows Begin', async (t) => {
  const FAST = { helloEveryMs: 40, silentMs: 200 };
  const { board, session } = rig(t, (b) => {
    if (b.state === STATE.PLAYING) b.setPaused(true);
  }, FAST);
  await session.hello();
  const ac = new AbortController();
  const run = session.play(buildSpz(song()), ac.signal).catch((e) => e);
  // Wait for the pause, then cut everything the App sends
  while (board.state !== STATE.PAUSED) await new Promise((r) => setTimeout(r, 5));
  session.stopLiveness();
  session.t.write = async () => {};
  await new Promise((r) => setTimeout(r, FAST.silentMs + 100));
  assert.equal(board.state, STATE.IDLE);
  assert.equal(board.scene, 'begin');
  assert.equal(board.dac.dac.paused, false);
  ac.abort();
  await run;
});

test('songStill: only a song that has started to sound can stand still', () => {
  const at = (state, playPos, last) => songStill({ state, playPos }, last);
  assert.equal(at(STATE.PLAYING, 512, 0), false);
  assert.equal(at(STATE.PLAYING, 512, 512), true, 'an Underrun');
  assert.equal(at(STATE.PLAYING, 0, -1), false, 'the first STATUS of a song');
  // The Board may still count a few samples after USER; a pause stands still whatever it reports
  assert.equal(at(STATE.PAUSED, 512, 0), true);
  for (const s of [STATE.IDLE, STATE.LOADING, STATE.DONE]) assert.equal(at(s, 0, 0), false, `state ${s}`);
});

test('a healthy song on the Board ảo never brings the cat down, a silent one does', () => {
  // STATUS every 20 ms from a DAC that reports its position every 4 x 128 samples (dac-worklet.js)
  const stall = createStall(), played = (ms) => Math.floor((ms * 22.05) / 512) * 512;
  let last = -1, repeats = 0;
  for (let ms = 0; ms < 60000; ms += 20) {
    const st = { state: STATE.PLAYING, playPos: played(ms) }, still = songStill(st, last);
    repeats += still;
    assert.equal(stallStep(stall, still, 20), 0, `at ${ms} ms`);
    last = st.playPos;
  }
  assert.ok(repeats > 100, 'the case this test is about never came up');
  // The position moves once more and then stops for good: glaring 1.2 s later
  last = played(60000) + 512;
  assert.equal(stallStep(stall, songStill({ state: STATE.PLAYING, playPos: last }, 0), 20), 0);
  let glare = 0;
  for (let ms = 20; !glare && ms <= 3000; ms += 20) if (stallStep(stall, songStill({ state: STATE.PLAYING, playPos: last }, last), 20) === STALL_DONE) glare = ms;
  // stallStep counts from the first STATUS that stands still, one period after the last sample
  assert.equal(glare, STALL_MS + 20);
});
