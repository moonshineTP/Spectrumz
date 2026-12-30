/**
 * @file core.test.mjs
 * @brief Unit tests of the App's pure modules: Link frames, Spectrumz file, ring, grid, check.
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { crc16, encodeFrame, FrameParser, MSG, parseStatus, statusPayload, parseHelloAck, helloAckPayload } from '../js/link.js';
import { buildSpz, parseSpz, spzSections, toWav, HEADER_BYTES } from '../js/spz.js';
import { PlayoutRing, Dac, creditOf, HOLD_SAMPLES } from '../js/ring.js';
import { beatGrid, tempoOfMarks } from '../js/convert.js';
import { fMeasure, parseBeats } from '../js/check.js';
import { foldMeans } from '../js/meter.js';

/** @returns {Array<[number, Uint8Array]>} frames parsed out of bytes */
function parseAll(bytes) {
  const out = [];
  const p = new FrameParser((t, pl) => out.push([t, pl]));
  p.feed(bytes);
  return { frames: out, parser: p };
}

test('Link frames and codecs: CRC, noise, false SYNC, size limit, STATUS and HELLO_ACK', () => {
  {
    // CRC-16/CCITT-FALSE check value, same as test_link.c
    assert.equal(crc16(0xffff, new TextEncoder().encode('123456789')), 0x29b1);
  }
  {
    // Frame round trip, bad CRC dropped, noise skipped
    const payload = Uint8Array.from({ length: 300 }, (_, i) => i & 0xff);
    const f = encodeFrame(MSG.PCM, payload);
    assert.equal(f.length, 306);
    // Noise with a false SYNC and an impossible LEN, a good frame, a corrupted copy, an empty frame
    const bad = f.slice();
    bad[10] ^= 1;
    const stream = new Uint8Array([0x00, 0xa5, 0x01, 0xff, 0xff, ...f, ...bad, ...encodeFrame(MSG.HELLO)]);
    const { frames, parser } = parseAll(stream);
    assert.equal(frames.length, 2);
    assert.deepEqual([...frames[0][1]], [...payload]);
    assert.equal(frames[1][0], MSG.HELLO);
    assert.equal(parser.crcErrors, 2);
  }
  {
    // A false SYNC right before a frame costs that frame, as in link.c
    // A5 FF FF reads the real SYNC as LEN's high byte; the parser recovers at the next frame
    const f = encodeFrame(MSG.STOP);
    const { frames } = parseAll(new Uint8Array([0xa5, 0xff, 0xff, ...f, ...f]));
    assert.equal(frames.length, 1);
  }
  {
    // Payload over 1,024 bytes is refused
    assert.throws(() => encodeFrame(MSG.PCM, new Uint8Array(1025)));
  }
  {
    // STATUS and HELLO_ACK codecs round trip
    const s = { state: 2, underruns: 3, playPos: 123456, credit: 789012, buffered: 4096 };
    assert.deepEqual(parseStatus(statusPayload(s)), s);
    const a = parseHelloAck(helloAckPayload({ version: 7, bufferBytes: 65536, sampleRate: 22050 }));
    assert.deepEqual(a, { ok: true, version: 7, bufferBytes: 65536, sampleRate: 22050 });
  }
});

test('Spectrumz file and WAV round trip; START payload is file bytes 4 to 23', () => {
  {
    // Spectrumz file round trip; START payload is file bytes 4 to 23
    const song = { sampleRate: 22050, meter: 3, firstDownbeat: 1, marks: Uint32Array.of(10, 20, 30), pcm: Int16Array.of(-32768, -1, 0, 1, 32767) };
    const bytes = buildSpz(song);
    assert.equal(bytes.length, HEADER_BYTES + 12 + 10);
    assert.deepEqual(parseSpz(bytes), song);
    const sec = spzSections(bytes);
    assert.equal(sec.start.length, 20);
    assert.deepEqual([...sec.start], [...bytes.subarray(4, 24)]);
    assert.equal(sec.beats.length, 12);
    assert.equal(sec.pcm.length, 10);
    assert.throws(() => parseSpz(bytes.subarray(0, bytes.length - 1)));
  }
  {
    // WAV header describes 22,050 Hz mono 16-bit
    const w = new DataView(toWav(new Int16Array(100), 22050).buffer);
    assert.equal(w.getUint32(24, true), 22050);
    assert.equal(w.getUint16(22, true), 1);
    assert.equal(w.getUint16(34, true), 16);
    assert.equal(w.getUint32(40, true), 200);
  }
});

test('ring: Credit, clamp to free space, wraparound', () => {
  const r = new PlayoutRing(8);
  r.start(20);
  assert.equal(r.credit(), 16);
  assert.equal(r.write(new Int16Array(10)), 8); // only 8 fit
  const out = new Float32Array(5);
  assert.equal(r.readFloat(out, 5), 5);
  assert.equal(r.credit(), 26);
  assert.equal(creditOf(18, 8, 20), 40); // never past the song
});

test('DAC waits for a full buffer, then counts one Underrun per gap', () => {
  const d = new Dac(256, 0); // no wait after START here; the wait has its own tests
  d.reset(1000);
  const block = new Float32Array(128);
  d.ring.write(new Int16Array(200));
  assert.equal(d.render(block), 0); // not full yet: silent
  d.ring.write(new Int16Array(56));
  assert.equal(d.render(block), 128);
  assert.equal(d.render(block), 128);
  d.render(block); d.render(block); // starved twice in a row
  assert.equal(d.underruns, 1);
});

/**
 * Renders silent blocks until the DAC sounds.
 * @param {Dac} d armed DAC
 * @param {() => void} [each] called before every block, e.g. to feed PCM
 * @returns {number} silent samples played before the first sounding block
 */
function silenceBeforeSound(d, each = () => {}) {
  const block = new Float32Array(128);
  let silent = 0;
  for (;;) {
    each();
    if (d.render(block) > 0) return silent;
    silent += block.length;
    if (silent > 10 * HOLD_SAMPLES) throw new Error('never sounded');
  }
}

test('When sound starts: wait 3 s, then a fast fill waits and a slow fill sounds when full', () => {
  {
    // A fast fill still waits 3 s (66,150 silent samples) after START
    const d = new Dac(256);
    d.reset(100000);
    d.ring.write(new Int16Array(256)); // full at once
    const silent = silenceBeforeSound(d);
    // The first sounding block is the first one that starts at or after the 3 s mark
    assert.ok(silent >= HOLD_SAMPLES && silent < HOLD_SAMPLES + 128, `sounded after ${silent} silent samples`);
    assert.equal(d.ring.rd, 128);
  }
  {
    // A slow fill sounds the moment it is full, after the 3 s
    const d = new Dac(1024);
    d.reset(100000);
    d.ring.write(new Int16Array(500)); // half full at START
    // The rest arrives only 10 blocks after the 3 s mark
    const fullAt = HOLD_SAMPLES + 10 * 128;
    let clock = 0; // samples played so far
    const silent = silenceBeforeSound(d, () => {
      if (clock >= fullAt && d.ring.buffered() < 1024) d.ring.write(new Int16Array(524));
      clock += 128;
    });
    // Not at the 3 s mark (still half full), but in the very block where it becomes full
    assert.ok(silent >= fullAt && silent < fullAt + 128, `sounded after ${silent} silent samples`);
  }
});

test('beat grid: closing mark at or past the end, no drift', () => {
  const total = 22050 * 60;
  const m = beatGrid(120, 0.25, total);
  assert.equal(m[0], Math.round(0.25 * 22050));
  assert.ok(m[m.length - 1] >= total && m[m.length - 2] < total);
  // 120 BPM: every gap is 11,025 samples, give or take rounding
  for (let i = 1; i < m.length; i++) assert.ok(Math.abs(m[i] - m[i - 1] - 11025) <= 1);
  assert.ok(Math.abs(tempoOfMarks(m, 22050) - 120) < 0.05);
  // An offset later than one period still starts the grid at the earliest beat
  assert.ok(beatGrid(120, 1.6, total)[0] < 11025);
});

test('beat check: F-measure and reference units', () => {
  {
    // F-measure: perfect, shifted inside and outside ±70 ms
    const ref = [1, 1.5, 2, 2.5, 3];
    assert.equal(fMeasure(ref, ref).f, 1);
    assert.equal(fMeasure(ref.map((t) => t + 0.06), ref).f, 1);
    assert.equal(fMeasure(ref.map((t) => t + 0.08), ref).f, 0);
    const half = fMeasure([1, 2, 3], ref);
    assert.equal(half.hits, 3);
    assert.equal(half.precision, 1);
    assert.equal(half.recall, 0.6);
  }
  {
    // Reference beats: seconds or sample indices
    assert.equal(parseBeats('0.5\n1.0 1\n', 22050).unit, 'giây');
    const s = parseBeats('11025\n22050\n', 22050);
    assert.equal(s.unit, 'mẫu');
    assert.deepEqual(s.times, [0.5, 1]);
  }
});

test('foldMeans groups accents by place in the bar', () => {
  assert.deepEqual(foldMeans(Float32Array.of(4, 1, 1, 4, 1, 1), 3), [4, 1, 1]);
});
