/**
 * @file stream.test.mjs
 * @brief End to end over the protocol: LinkSession streams a song into the Board ảo.
 *
 * The DAC is a ManualDac stepped faster than real time, so a 3 s song plays in well
 * under a second, while every byte still crosses encodeFrame and FrameParser.
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { MockBoard, ManualDac } from '../js/board-mock.js';
import { MockTransport } from '../js/transport.js';
import { LinkSession } from '../js/session.js';
import { buildSpz } from '../js/spz.js';
import { STATE } from '../js/link.js';

const CAP = 4096;

/**
 * Builds a Board ảo whose DAC plays `rate` samples per STATUS tick.
 * @param {number} rate samples sounded per 2 ms tick
 * @param {{helloEveryMs?: number, silentMs?: number, stallMs?: number}} [live] liveness periods
 *        for both sides and the App's end-of-song stall window
 * @param {number} [hold] silent samples after START before sound; 0 keeps the other tests fast,
 *        and the 3 s wait has tests of its own
 */
function rig(rate, live = {}, hold = 0) {
  const dac = new ManualDac(CAP, hold);
  const board = new MockBoard(dac, { cap: CAP, statusMs: 2, silentMs: live.silentMs });
  // Record what reaches the DAC and step time before each STATUS
  const heard = [];
  const push = dac.push.bind(dac);
  dac.push = (s) => { heard.push(...s); push(s); };
  const tick = board.tick.bind(board);
  board.tick = () => { if (board.state !== STATE.IDLE) dac.advance(rate); tick(); };
  const session = new LinkSession(new MockTransport(board, 1e9), live);
  return { board, dac, session, heard };
}

/** Short liveness periods, so a 3 s rule runs in a fraction of a second. */
const FAST = { helloEveryMs: 40, silentMs: 200 };

/**
 * Waits until a condition holds.
 * @param {() => boolean} f condition
 * @param {number} ms give up after this long
 * @returns {Promise<boolean>} whether it held in time
 */
async function until(f, ms) {
  const t0 = performance.now();
  while (!f()) {
    if (performance.now() - t0 > ms) return false;
    await new Promise((r) => setTimeout(r, 5));
  }
  return true;
}

/** @param {LinkSession} session session whose App side goes quiet: no HELLO, no frame */
function silenceApp(session) {
  session.stopLiveness();
  session.t.write = async () => {};
}

/** @returns {object} a 3 s song with a ramp, so any lost or reordered sample shows */
function song() {
  const pcm = Int16Array.from({ length: 22050 * 3 }, (_, i) => (i * 7) % 65536 - 32768);
  const marks = Uint32Array.from({ length: 7 }, (_, i) => i * 11025);
  return { sampleRate: 22050, meter: 4, firstDownbeat: 0, marks, pcm };
}

test('handshake reports the Board ảo', async () => {
  const { session } = rig(0);
  const info = await session.hello();
  assert.equal(info.ok, true);
  assert.equal(info.bufferBytes, CAP * 2);
  await session.close();
});

test('Play streams every sample in order and finishes with no Underrun', async () => {
  const { session, board, heard } = rig(2048);
  await session.hello();
  const s = song();
  // Credit is never broken: track the highest Credit seen against the bytes sent
  let worst = 0;
  session.onStatus = (st, sent) => { if (st.state !== STATE.IDLE) worst = Math.max(worst, sent - st.credit); };
  const fin = await session.play(buildSpz(s), new AbortController().signal);
  assert.equal(fin.state, STATE.DONE);
  assert.equal(fin.underruns, 0);
  assert.deepEqual(board.marks, [...s.marks]);
  assert.equal(heard.length, s.pcm.length);
  assert.ok(heard.every((v, i) => v === s.pcm[i]));
  assert.ok(worst <= 0, `sent past Credit by ${worst} bytes`);
  await session.close();
});

test('a PCM frame lost on the Link still ends Play, without done', async () => {
  const { session, board } = rig(2048);
  await session.hello();
  // Drop the 10th PCM frame on its way to the Board
  const receive = board.receive.bind(board);
  let pcmFrames = 0;
  board.receive = (b) => { if (b[1] === 0x04 && ++pcmFrames === 10) return; receive(b); };
  const fin = await session.play(buildSpz(song()), new AbortController().signal);
  assert.notEqual(fin.state, STATE.DONE);
  assert.equal(fin.buffered, 0);
  await session.close();
});

test('Stop during the send that uses up the Credit still ends Play', async () => {
  const { session, board } = rig(0); // the DAC never drains, so the Credit stays at one buffer
  await session.hello();
  const ac = new AbortController();
  // Abort while the last PCM frame the Credit allows is on the wire
  const write = session.t.write.bind(session.t);
  let pcmFrames = 0;
  session.t.write = async (b) => { if (b[1] === 0x04 && ++pcmFrames === (CAP * 2) / 1024) ac.abort(); return write(b); };
  const run = session.play(buildSpz(song()), ac.signal);
  // A hang here is the bug: the loop waits on a signal that was aborted before it listened
  const outcome = await Promise.race([run.then(() => 'done', (e) => e.name), new Promise((r) => setTimeout(() => r('hang'), 1500))]);
  assert.equal(outcome, 'AbortError');
  await session.stop();
  await session.close();
});

test('liveness: a quiet App sends HELLO and the Board ảo stays in Ready', async () => {
  const { session, board } = rig(0, FAST);
  // Count the HELLOs that reach the Board
  let hellos = 0;
  const receive = board.receive.bind(board);
  board.receive = (b) => { if (b[1] === 0x01) hellos++; receive(b); };
  let lost = false;
  session.onLost = () => { lost = true; };
  assert.equal(board.scene, 'begin');
  await session.hello();
  assert.equal(board.scene, 'ready');
  // Twice the silence window with no Play: only the liveness HELLOs keep the Link up
  await new Promise((r) => setTimeout(r, 2 * FAST.silentMs));
  assert.ok(hellos >= 4, `only ${hellos} HELLOs`);
  assert.equal(board.scene, 'ready');
  assert.equal(lost, false);
  await session.close();
});

test('liveness: a silent Board makes the App report the Link lost', async () => {
  const { session, board } = rig(0, FAST);
  await session.hello();
  let lostAt = 0;
  session.onLost = () => { lostAt = performance.now(); };
  // The Board stops talking
  const t0 = performance.now();
  board.onBytes = null;
  assert.ok(await until(() => lostAt > 0, 1000), 'onLost never fired');
  assert.ok(lostAt - t0 >= FAST.silentMs - 20, `fired after only ${Math.round(lostAt - t0)} ms`);
  await session.close();
});

test('liveness: a silent App sends a loading Board ảo back to Begin, stream dropped', async () => {
  const { session, board } = rig(0, FAST); // the DAC never drains, so the Board stays loading
  await session.hello();
  const ac = new AbortController();
  const run = session.play(buildSpz(song()), ac.signal).catch((e) => e.name);
  assert.ok(await until(() => board.state === STATE.LOADING && board.received > 0, 1000));
  silenceApp(session);
  assert.ok(await until(() => board.scene === 'begin', 1000), 'Board never went to Begin');
  assert.equal(board.state, STATE.IDLE);
  assert.equal(board.total, 0);
  ac.abort();
  assert.equal(await run, 'AbortError');
  await session.close();
});

test('liveness: a silent App lets a playing Board ảo play out its buffer, then Begin', async () => {
  const { session, board, dac } = rig(256, FAST); // a slow DAC: the buffer outlasts the silence window
  await session.hello();
  const ac = new AbortController();
  const run = session.play(buildSpz(song()), ac.signal).catch((e) => e.name);
  assert.ok(await until(() => board.state === STATE.PLAYING, 1000));
  silenceApp(session);
  const received = board.received;
  // Note the Play position at the moment the Board drops the stream
  let rdAtDrop = -1;
  const arm = dac.arm.bind(dac);
  dac.arm = (t) => { if (t === 0) rdAtDrop = dac.dac.ring.rd; arm(t); };
  assert.ok(await until(() => board.scene === 'begin', 3000), 'Board never went to Begin');
  assert.equal(rdAtDrop, received, 'Board dropped samples it still held');
  ac.abort();
  await run;
  await session.close();
});

test('When sound starts: the stall rule cannot end Play during the wait before sound', async () => {
  // A song shorter than the buffer is sent whole at once, so Play spends the entire wait in its
  // end-of-song check, with the Play position standing at 0 far longer than the stall window
  const { session } = rig(32, { stallMs: 20 }, 1024);
  await session.hello();
  const s = song();
  const short = { ...s, pcm: s.pcm.subarray(0, 3000), marks: Uint32Array.of(0, 1500, 3000) };
  const seen = [];
  session.onStatus = (st) => seen.push({ ...st, at: performance.now() });
  const fin = await session.play(buildSpz(short), new AbortController().signal);
  assert.equal(fin.state, STATE.DONE, 'Play ended on the stall rule, not on done');
  // The wait really happened: loading, PCM buffered, Play position 0, for longer than stallMs
  const waiting = seen.filter((x) => x.state === STATE.LOADING && x.buffered > 0);
  assert.ok(waiting.every((x) => x.playPos === 0));
  const span = waiting[waiting.length - 1].at - waiting[0].at;
  assert.ok(span > 3 * 20, `the wait lasted only ${Math.round(span)} ms`);
  await session.close();
});

test('Stop aborts Play and leaves the Board idle', async () => {
  const { session, board } = rig(64);
  await session.hello();
  const ac = new AbortController();
  const run = session.play(buildSpz(song()), ac.signal);
  await new Promise((r) => setTimeout(r, 40));
  ac.abort();
  await session.stop();
  await assert.rejects(run, { name: 'AbortError' });
  await new Promise((r) => setTimeout(r, 10));
  assert.equal(board.state, STATE.IDLE);
  await session.close();
});
