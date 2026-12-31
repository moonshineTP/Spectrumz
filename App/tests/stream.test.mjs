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
import { STATE, MSG, FrameParser, encodeFrame, helloAckPayload, statusPayload } from '../js/link.js';

const CAP = 4096;

/**
 * Builds a Board ảo whose DAC plays `rate` samples per STATUS tick, and closes it when the test
 * ends, pass or fail, so no interval outlives a failed assertion and keeps Node running.
 * @param {import('node:test').TestContext} t the test, for its after hook
 * @param {number} rate samples sounded per 2 ms tick, in whole 128-sample blocks as the
 *        AudioWorklet pulls them: 32 still sounds one block of 128
 * @param {{helloEveryMs?: number, silentMs?: number, stallMs?: number}} [live] liveness periods
 *        for both sides and the App's end-of-song stall window
 * @param {number} [hold] silent samples after START before sound; 0 keeps the other tests fast,
 *        and the 3 s wait has tests of its own
 */
function rig(t, rate, live = {}, hold = 0) {
  const dac = new ManualDac(CAP, hold);
  const board = new MockBoard(dac, { cap: CAP, statusMs: 2, silentMs: live.silentMs });
  // Record what reaches the DAC and step time before each STATUS
  const heard = [];
  const push = dac.push.bind(dac);
  dac.push = (s) => { heard.push(...s); push(s); };
  const tick = board.tick.bind(board);
  board.tick = () => { if (board.state !== STATE.IDLE) dac.advance(rate); tick(); };
  const session = new LinkSession(new MockTransport(board, 1e9), live);
  // Both timers, the App's liveness and the Board ảo's STATUS, stop here even when an assert throws
  t.after(() => session.close());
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

test('handshake, then Play streams every sample in order with no Underrun', async (t) => {
  {
    // Handshake reports the Board ảo
    const { session } = rig(t, 0);
    const info = await session.hello();
    assert.equal(info.ok, true);
    assert.equal(info.bufferBytes, CAP * 2);
  }
  {
    // Play streams every sample in order and finishes with no Underrun
    const { session, board, heard } = rig(t, 2048);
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
  }
});

/** Drops PCM frames on their way to the Board: lose(k) decides for the k-th, counted from 1. */
function dropPcm(board, lose) {
  const receive = board.receive.bind(board);
  let k = 0;
  board.receive = (b) => { if (b[1] === MSG.PCM && lose(++k)) return; receive(b); };
}

test('PCM lost on the Link is made up with silence; a pause or a late frame is no loss, and a Board that gets no silence ends Play', async (t) => {
  {
    // PCM frames lost on the Link: silence makes them up, so the song still ends in done
    for (const [name, lose, lost] of [['one frame', (k) => k === 10, 512], ['three frames', (k) => k > 9 && k < 13, 1536], ['the last frame', (k) => k === 130, 102]]) {
      const { session, board, heard } = rig(t, 2048, { fillMs: 30 });
      await session.hello();
      dropPcm(board, lose);
      const s = song(), fin = await session.play(buildSpz(s), new AbortController().signal);
      assert.equal(fin.state, STATE.DONE, name);
      assert.equal(fin.lost, lost, name);
      // Exactly the missing samples were sent, and they are silence at the end
      assert.equal(heard.length, s.pcm.length, name);
      assert.ok(heard.slice(-lost).every((v) => v === 0), name);
      await session.close();
    }
  }
  {
    // Silence lost on the Link as well is sent again, once per loss
    const { session, board, heard } = rig(t, 2048, { fillMs: 30 });
    await session.hello();
    // Frame 10 is music, 131 and 132 are the silence sent for it: only the third try arrives
    let sent = 0;
    dropPcm(board, (k) => { sent = k; return k === 10 || k === 131 || k === 132; });
    const s = song(), fin = await session.play(buildSpz(s), new AbortController().signal);
    assert.deepEqual([fin.state, fin.lost, heard.length, sent], [STATE.DONE, 512, s.pcm.length, 133]);
    await session.close();
  }
  {
    // No silence is sent while USER pauses the song, however long
    const { session, board } = rig(t, 2048, { fillMs: 30, stallMs: 150 });
    await session.hello();
    let sent = 0;
    dropPcm(board, (k) => { sent = k; return k === 10; });
    // USER pauses the moment the last PCM is in; the pause outlasts both windows
    const done = session.play(buildSpz(song()), new AbortController().signal);
    assert.ok(await until(() => sent === 130 && board.state === STATE.PLAYING, 5000));
    board.setPaused(true);
    assert.ok(await until(() => board.state === STATE.PAUSED, 1000));
    await new Promise((r) => setTimeout(r, 300));
    assert.deepEqual([sent, board.state], [130, STATE.PAUSED]);
    // The song goes on, and only then do the missing samples show
    board.setPaused(false);
    const fin = await done;
    assert.deepEqual([fin.state, fin.lost, sent], [STATE.DONE, 512, 131]);
    await session.close();
  }
  {
    // PCM that a stalled browser delivers late is not taken for lost
    const { session, board, heard } = rig(t, 2048, { fillMs: 130 });
    await session.hello();
    // The last six frames wait on the way, and the Board runs dry
    const receive = board.receive.bind(board), late = [];
    let k = 0, open = false;
    board.receive = (b) => { if (b[1] === MSG.PCM && ++k >= 125 && !open) late.push(b); else receive(b); };
    // STATUS passes until the App has seen that dry Board, then stops: the browser stands still
    const toApp = board.onBytes;
    let dry = false, frozen = false;
    board.onBytes = (b) => { if (!frozen) toApp(b); };
    session.onStatus = (s) => { dry ||= k === 130 && s.state === STATE.PLAYING && s.buffered === 0; };
    const s = song(), done = session.play(buildSpz(s), new AbortController().signal);
    assert.ok(await until(() => dry, 5000));
    frozen = true;
    await new Promise((r) => setTimeout(r, 250));
    // It wakes up: STATUS first, still from the dry Board, and the late frames a moment after
    frozen = false;
    await new Promise((r) => setTimeout(r, 20));
    open = true;
    late.forEach(receive);
    const fin = await done;
    assert.deepEqual([fin.state, fin.lost, k], [STATE.DONE, 0, 130]);
    assert.ok(heard.every((v, i) => v === s.pcm[i]), 'the song is whole');
    await session.close();
  }
  {
    // A Board that never gets the silence ends Play without done, and is sent to Ready
    const { session, board } = rig(t, 2048, { fillMs: 30, stallMs: 150 });
    await session.hello();
    // The last frames die, and so does all the silence sent for them
    dropPcm(board, (k) => k >= 125);
    const fin = await session.play(buildSpz(song()), new AbortController().signal);
    assert.notEqual(fin.state, STATE.DONE);
    assert.ok(await until(() => board.state === STATE.IDLE, 1000), 'STOP reached the Board');
    await session.close();
  }
});

test('liveness: HELLOs keep the Link, a silent App drops the stream, a silent Board is lost', async (t) => {
  {
    // Liveness: a quiet App sends HELLO and the Board ảo stays in Ready
    const { session, board } = rig(t, 0, FAST);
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
  }
  {
    // Liveness: a silent Board makes the App report the Link lost
    const { session, board } = rig(t, 0, FAST);
    await session.hello();
    let lostAt = 0;
    session.onLost = () => { lostAt = performance.now(); };
    // The Board stops talking
    const t0 = performance.now();
    board.onBytes = null;
    assert.ok(await until(() => lostAt > 0, 1000), 'onLost never fired');
    assert.ok(lostAt - t0 >= FAST.silentMs - 20, `fired after only ${Math.round(lostAt - t0)} ms`);
  }
  {
    // Liveness: a silent App sends a loading Board ảo back to Begin, stream dropped
    const { session, board } = rig(t, 0, FAST); // the DAC never drains, so the Board stays loading
    await session.hello();
    const ac = new AbortController();
    const run = session.play(buildSpz(song()), ac.signal).catch((e) => e.code ?? e.name);
    assert.ok(await until(() => board.state === STATE.LOADING && board.received > 0, 1000));
    silenceApp(session);
    assert.ok(await until(() => board.scene === 'begin', 1000), 'Board never went to Begin');
    assert.equal(board.state, STATE.IDLE);
    assert.equal(board.total, 0);
    // The App still hears STATUS: an idle Board under its Play ends the Play, no abort needed
    assert.equal(await run, 'BOARD_RESTART');
  }
  {
    // Liveness: a silent App lets a playing Board ảo play out its buffer, then Begin
    // One block per tick: a full buffer lasts CAP / 128 = 32 ticks, at least 64 ms, which outlasts
    // a 40 ms silence window at any timer granularity; HELLOs every 10 ms keep the Link up before
    const { session, board, dac } = rig(t, 128, { helloEveryMs: 10, silentMs: 40 });
    await session.hello();
    const ac = new AbortController();
    const run = session.play(buildSpz(song()), ac.signal).catch((e) => e.name);
    assert.ok(await until(() => board.state === STATE.PLAYING, 1000));
    silenceApp(session);
    const received = board.received;
    // Count the ticks the Board spends past the silence window yet still playing what it holds
    let heldWhileSilent = 0;
    const tick = board.tick;
    board.tick = () => {
      if (performance.now() - board.lastRxAt >= board.silentMs && board.state === STATE.PLAYING && board.received > dac.report.rd) heldWhileSilent++;
      tick();
    };
    // Note the Play position at the moment the Board drops the stream
    let rdAtDrop = -1;
    const arm = dac.arm.bind(dac);
    dac.arm = (total) => { if (total === 0) rdAtDrop = dac.dac.ring.rd; arm(total); };
    assert.ok(await until(() => board.scene === 'begin', 3000), 'Board never went to Begin');
    assert.ok(heldWhileSilent > 0, 'the buffer ran dry before the silence window: nothing to play out');
    assert.equal(rdAtDrop, received, 'Board dropped samples it still held');
    ac.abort();
    await run;
  }
});

test('When sound starts: the stall rule cannot end Play during the wait before sound', async (t) => {
  // A song shorter than the buffer is sent whole at once, so Play spends the entire wait in its
  // end-of-song check, with the Play position standing at 0 far longer than the stall window.
  // The wait is counted in ticks, one 128-sample block each: 64 ticks, at least 2 ms apart, so
  // about 128 ms where timers are fine (Linux) and 1 s at Windows' 15.6 ms timer tick
  const STALL_MS = 20, BLOCK = 128, TICKS = 64;
  const { session } = rig(t, BLOCK, { stallMs: STALL_MS }, TICKS * BLOCK);
  await session.hello();
  const s = song();
  const short = { ...s, pcm: s.pcm.subarray(0, 3000), marks: Uint32Array.of(0, 1500, 3000) };
  const seen = [];
  session.onStatus = (st) => seen.push({ ...st, at: performance.now() });
  const fin = await session.play(buildSpz(short), new AbortController().signal);
  assert.equal(fin.state, STATE.DONE, 'Play ended on the stall rule, not on done');
  // The wait really happened: loading, PCM buffered, Play position 0, through nearly every tick
  const waiting = seen.filter((x) => x.state === STATE.LOADING && x.buffered > 0);
  assert.ok(waiting.every((x) => x.playPos === 0));
  assert.ok(waiting.length >= TICKS - 4, `only ${waiting.length} STATUS reports in the wait`);
  // And it outlasted the stall window with room to spare (>= 2x even at 1 ms timer granularity)
  const span = waiting[waiting.length - 1].at - waiting[0].at;
  assert.ok(span > 2 * STALL_MS, `the wait lasted only ${Math.round(span)} ms`);
});

test('Stop ends Play, even while the last Credit is being used', async (t) => {
  {
    // Stop during the send that uses up the Credit still ends Play
    const { session, board } = rig(t, 0); // the DAC never drains, so the Credit stays at one buffer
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
  }
  {
    // Stop aborts Play and leaves the Board idle
    const { session, board } = rig(t, 64);
    await session.hello();
    const ac = new AbortController();
    const run = session.play(buildSpz(song()), ac.signal);
    await new Promise((r) => setTimeout(r, 40));
    ac.abort();
    await session.stop();
    await assert.rejects(run, { name: 'AbortError' });
    await new Promise((r) => setTimeout(r, 10));
    assert.equal(board.state, STATE.IDLE);
  }
});

test('Connect clears a song left behind by a page that closed or reloaded mid-Play', async (t) => {
  const { session: gone, board } = rig(t, 64, FAST);
  await gone.hello();
  gone.play(buildSpz(song()), new AbortController().signal).catch(() => {});
  assert.ok(await until(() => board.state === STATE.PLAYING, 1000), 'the song sounds');
  // The page dies: no STOP, no HELLO, and not one byte more
  gone.stopLiveness();
  gone.t.write = () => new Promise(() => {});
  // A new page connects before the Board gives the old one up; its HELLOs keep the Link alive
  const session = new LinkSession(new MockTransport(board, 1e9), FAST);
  t.after(() => session.close());
  await session.hello();
  assert.ok(await until(() => board.state === STATE.IDLE, 100), `the Board is still in state ${board.state}`);
  // Ready for a song of its own, and it stays there
  await new Promise((r) => setTimeout(r, 2 * FAST.silentMs));
  assert.equal(board.scene, 'ready');
  assert.equal((await session.play(buildSpz(song()), new AbortController().signal)).state, STATE.DONE);
});

/* ---------------------------------------------------------------- scripted Board: exact STATUS order */

/**
 * A Board whose STATUS frames the test writes by hand, so the order of states is exact. It
 * answers HELLO, notes START and counts PCM bytes; `status()` sends one STATUS. `pcm` is the
 * byte count received so far; `stopped` and `started` flip at STOP and START.
 */
class ScriptBoard {
  constructor() {
    this.onBytes = null;
    this.stopped = false;
    this.started = false;
    this.pcm = 0;
    this.parser = new FrameParser((type, p) => {
      // HELLO is answered at once; START and PCM only change what the test can read
      if (type === MSG.HELLO) this.onBytes?.(encodeFrame(MSG.HELLO_ACK, helloAckPayload({ version: 1, bufferBytes: 1 << 20, sampleRate: 22050 })));
      else if (type === MSG.STOP) this.stopped = true;
      else if (type === MSG.START) this.started = true;
      else if (type === MSG.PCM) this.pcm += p.length;
    });
  }

  /** @param {Uint8Array} bytes App → Board bytes */
  receive(bytes) { this.parser.feed(bytes); }

  /** @param {object} s STATUS fields; the rest default to 0 */
  status(s) { this.onBytes?.(encodeFrame(MSG.STATUS, statusPayload({ underruns: 0, playPos: 0, credit: 0, buffered: 0, ...s }))); }

  /** Nothing to release. */
  close() {}
}

/**
 * A session over a ScriptBoard, closed when the test ends.
 * @param {import('node:test').TestContext} t the test
 * @returns {{session: LinkSession, board: ScriptBoard}}
 */
function scripted(t) {
  const board = new ScriptBoard();
  const session = new LinkSession(new MockTransport(board, 1e9), { helloEveryMs: 1000, silentMs: 3000, stallMs: 100 });
  t.after(() => session.close());
  return { session, board };
}

/** @returns {Promise<void>} one macrotask, so frames sent since are handled */
const tick = (ms = 0) => new Promise((r) => setTimeout(r, ms));

/** @returns {Uint8Array} a Spectrumz file of 2,000 samples: all of it fits one Credit */
const shortSpz = () => buildSpz({ sampleRate: 22050, meter: 4, firstDownbeat: 0, marks: Uint32Array.of(0, 1000, 2000), pcm: new Int16Array(2000) });

/** Answers the STOP that opens every Play with IDLE, once the App waits for it. */
async function answerStop(board) {
  assert.ok(await until(() => board.stopped, 1000), 'no STOP');
  await tick(5);
  board.status({ state: STATE.IDLE });
}

/**
 * Gets a scripted Play past STOP and START with all PCM sent: IDLE for the STOP, then one
 * LOADING STATUS whose Credit covers the whole song.
 */
async function sendAll(board, bytes) {
  await answerStop(board);
  assert.ok(await until(() => board.started, 1000), 'no START');
  // START and BEATS are out; give the App a moment to start waiting for Credit
  await tick(5);
  board.status({ state: STATE.LOADING, credit: bytes });
  assert.ok(await until(() => board.pcm >= bytes, 1000), 'PCM not all sent');
}

test('a late IDLE around START is not a restart', async (t) => {
  {
    // An IDLE STATUS still in flight when START leaves is not a restart
    const { session, board, heard } = rig(t, 2048);
    await session.hello();
    // The Board sends one more IDLE STATUS just before it handles START, as the wire may deliver it
    const handle = board.handle.bind(board);
    let stale = 0;
    board.handle = (type, p) => { if (type === MSG.START) { board.tick(); stale++; } handle(type, p); };
    const s = song();
    const fin = await session.play(buildSpz(s), new AbortController().signal);
    assert.equal(stale, 1);
    assert.equal(fin.state, STATE.DONE);
    assert.equal(heard.length, s.pcm.length);
  }
  {
    // An IDLE still in flight after START, seen by the Credit wait, is not a restart
    const { session, board } = scripted(t);
    await session.hello();
    const run = session.play(shortSpz(), new AbortController().signal).then((s) => s.state, (e) => e.code ?? e.name);
    await answerStop(board);
    assert.ok(await until(() => board.started, 1000));
    // The App now waits for Credit: a late IDLE from before START reaches that wait
    await tick(5);
    board.status({ state: STATE.IDLE });
    await tick();
    board.status({ state: STATE.LOADING, credit: 4000 });
    assert.ok(await until(() => board.pcm >= 4000, 1000));
    board.status({ state: STATE.PLAYING, credit: 4000, playPos: 1000, buffered: 2000 });
    board.status({ state: STATE.DONE, credit: 4000, playPos: 2000 });
    assert.equal(await run, STATE.DONE);
  }
});

test('a Board that restarts ends Play as BOARD_RESTART, before or after the last PCM', async (t) => {
  {
    // A Board that restarts mid-Play ends Play as BOARD_RESTART, and one HELLO brings it back
    const { session, board } = rig(t, 0); // never drains: the Board stays loading until it restarts
    await session.hello();
    const run = session.play(buildSpz(song()), new AbortController().signal).catch((e) => e.code ?? e.name);
    assert.ok(await until(() => board.state === STATE.LOADING && board.received > 0, 1000));
    // What RESET does to the Board ảo: song gone, silent DAC, Begin until a HELLO
    board.dac.arm(0);
    Object.assign(board, { state: STATE.IDLE, total: 0, received: 0, scene: 'begin' });
    assert.equal(await run, 'BOARD_RESTART');
    // The App says HELLO at once instead of waiting for liveness, and the Board is Ready again
    await session.rehello();
    assert.equal(board.scene, 'ready');
  }
  {
    // A Board that goes idle after the last PCM ends Play as BOARD_RESTART
    const { session, board } = scripted(t);
    await session.hello();
    const run = session.play(shortSpz(), new AbortController().signal).then((s) => s.state, (e) => e.code ?? e.name);
    await sendAll(board, 4000);
    // Everything is sent; the App waits for done when the Board restarts
    await tick();
    board.status({ state: STATE.PLAYING, credit: 4000, playPos: 500, buffered: 3000 });
    await tick();
    board.status({ state: STATE.IDLE });
    assert.equal(await run, 'BOARD_RESTART');
  }
});

test('a pause with an empty buffer does not end Play, however long it lasts', async (t) => {
  const { session, board } = scripted(t);
  await session.hello();
  const run = session.play(shortSpz(), new AbortController().signal).then((s) => s.state, (e) => e.code ?? e.name);
  await sendAll(board, 4000);
  await tick();
  // Paused with nothing left in the buffer, for 3x the 100 ms stall window
  for (let i = 0; i < 15; i++) {
    board.status({ state: STATE.PAUSED, credit: 4000, playPos: 1500, buffered: 0 });
    await tick(20);
  }
  board.status({ state: STATE.PLAYING, credit: 4000, playPos: 1600, buffered: 0 });
  board.status({ state: STATE.DONE, credit: 4000, playPos: 2000 });
  assert.equal(await run, STATE.DONE);
});

test('the Board gets the Song tag with START, and plays a START without one just the same', async (t) => {
  for (const tag of ['JAZZ', undefined]) {
    const { session, board } = rig(t, 2048);
    await session.hello();
    const logs = [];
    session.onLog = (text) => logs.push(text);
    const fin = await session.play(buildSpz(song()), new AbortController().signal, { tag });
    assert.equal(fin.state, STATE.DONE);
    assert.equal(board.tag, tag ?? '');
    assert.equal(logs.some((l) => l.includes('START [JAZZ]')), !!tag);
    // STOP clears the song, and its tag with it
    await session.stop();
    await session.waitStatus((x) => x.state === STATE.IDLE);
    assert.equal(board.tag, '');
  }
});
