/**
 * @file stream.test.mjs
 * @brief End to end over the protocol: LinkSession streams a song into the Board ảo.
 *
 * The DAC is a ManualDac stepped faster than real time, so a 3 s song plays in well
 * under a second, while every byte still crosses encodeFrame and FrameParser.
 * Run: node --test App/tests/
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
 */
function rig(rate) {
  const dac = new ManualDac(CAP);
  const board = new MockBoard(dac, { cap: CAP, statusMs: 2 });
  // Record what reaches the DAC and step time before each STATUS
  const heard = [];
  const push = dac.push.bind(dac);
  dac.push = (s) => { heard.push(...s); push(s); };
  const tick = board.tick.bind(board);
  board.tick = () => { if (board.state !== STATE.IDLE) dac.advance(rate); tick(); };
  const session = new LinkSession(new MockTransport(board, 1e9));
  return { board, dac, session, heard };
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
