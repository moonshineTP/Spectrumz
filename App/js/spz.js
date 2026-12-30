/**
 * @file spz.js
 * @brief The Spectrumz file: build, parse, and the two exports for the PC simulator.
 *
 * Layout (docs/protocol.md): magic "SPZ1", a 20-byte header that is also the START
 * payload, the Beat marks, then s16le mono PCM. The file is the stream with its frames
 * removed, so the session streams these bytes as they are.
 */

export const SAMPLE_RATE = 22050; // Hz, the only rate the Board plays
export const HEADER_BYTES = 24;   // magic + START payload

/**
 * @typedef {object} Song
 * @property {number} sampleRate Hz
 * @property {number} meter M = 2 to 7 beats per bar; 0 when unknown
 * @property {number} firstDownbeat index into marks of the first Downbeat
 * @property {Uint32Array} marks Beat marks, ascending sample indices
 * @property {Int16Array} pcm mono samples
 */

/**
 * Builds the Spectrumz file bytes of one Song.
 * @param {Song} s song
 * @returns {Uint8Array} the whole file
 */
export function buildSpz(s) {
  const n = s.marks.length;
  const out = new Uint8Array(HEADER_BYTES + 4 * n + 2 * s.pcm.length);
  const v = new DataView(out.buffer);
  // Magic and header, field for field as protocol.md lists them
  out.set([0x53, 0x50, 0x5a, 0x31]);
  v.setUint32(4, s.sampleRate, true);
  v.setUint8(8, 16);
  v.setUint8(9, s.meter);
  v.setUint16(10, 0, true);
  v.setUint32(12, s.pcm.length, true);
  v.setUint32(16, n, true);
  v.setUint32(20, s.firstDownbeat, true);
  // Beat marks, then PCM, both little-endian
  for (let i = 0; i < n; i++) v.setUint32(HEADER_BYTES + 4 * i, s.marks[i], true);
  const pcmAt = HEADER_BYTES + 4 * n;
  for (let i = 0; i < s.pcm.length; i++) v.setInt16(pcmAt + 2 * i, s.pcm[i], true);
  return out;
}

/**
 * Parses a Spectrumz file; throws on anything the Board would reject.
 * @param {Uint8Array} bytes file contents
 * @returns {Song}
 */
export function parseSpz(bytes) {
  // Magic and size checks first
  if (bytes.length < HEADER_BYTES || String.fromCharCode(...bytes.subarray(0, 4)) !== 'SPZ1')
    throw new Error('không phải file Spectrumz (thiếu magic SPZ1)');
  const v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const sampleRate = v.getUint32(4, true), bits = v.getUint8(8), meter = v.getUint8(9);
  const total = v.getUint32(12, true), n = v.getUint32(16, true), firstDownbeat = v.getUint32(20, true);
  if (bits !== 16) throw new Error(`bits = ${bits}, Board chỉ nhận 16`);
  if (bytes.length !== HEADER_BYTES + 4 * n + 2 * total) throw new Error('kích thước file không khớp header');
  // Copy marks and PCM out of the little-endian body
  const marks = new Uint32Array(n);
  for (let i = 0; i < n; i++) marks[i] = v.getUint32(HEADER_BYTES + 4 * i, true);
  const pcm = new Int16Array(total);
  const pcmAt = HEADER_BYTES + 4 * n;
  for (let i = 0; i < total; i++) pcm[i] = v.getInt16(pcmAt + 2 * i, true);
  return { sampleRate, meter, firstDownbeat, marks, pcm };
}

/**
 * Byte ranges of one file, in stream order: START payload, Beat marks, PCM.
 * @param {Uint8Array} spz Spectrumz file
 * @returns {{start: Uint8Array, beats: Uint8Array, pcm: Uint8Array}}
 */
export function spzSections(spz) {
  const n = new DataView(spz.buffer, spz.byteOffset, spz.byteLength).getUint32(16, true);
  // START carries file bytes 4..23; the marks and the PCM follow back to back
  return {
    start: spz.subarray(4, HEADER_BYTES),
    beats: spz.subarray(HEADER_BYTES, HEADER_BYTES + 4 * n),
    pcm: spz.subarray(HEADER_BYTES + 4 * n),
  };
}

/**
 * 16-bit mono WAV of the PCM, for `damdam --wav`.
 * @param {Int16Array} pcm samples
 * @param {number} rate Hz
 * @returns {Uint8Array} RIFF file
 */
export function toWav(pcm, rate) {
  const data = pcm.length * 2;
  const out = new Uint8Array(44 + data);
  const v = new DataView(out.buffer);
  const tag = (at, s) => { for (let i = 0; i < 4; i++) out[at + i] = s.charCodeAt(i); };
  // RIFF header and the fmt chunk: PCM, mono, 16-bit
  tag(0, 'RIFF'); v.setUint32(4, 36 + data, true); tag(8, 'WAVE');
  tag(12, 'fmt '); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 1, true);
  v.setUint32(24, rate, true); v.setUint32(28, rate * 2, true); v.setUint16(32, 2, true); v.setUint16(34, 16, true);
  // data chunk
  tag(36, 'data'); v.setUint32(40, data, true);
  for (let i = 0; i < pcm.length; i++) v.setInt16(44 + 2 * i, pcm[i], true);
  return out;
}

/**
 * Beat marks as text, one sample index per line, for `damdam --beats`.
 * @param {Uint32Array} marks Beat marks
 * @returns {string}
 */
export function beatsText(marks) {
  return Array.from(marks).join('\n') + '\n';
}
