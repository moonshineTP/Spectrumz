/**
 * @file link.js
 * @brief App side of the Link wire format: CRC, frames and message payloads.
 *
 * Mirrors Src/core/link.{h,c}; the contract is docs/protocol.md. All integers are
 * little-endian. No DOM here, so Node tests import this file as is.
 */

import { sanitizeTag, TAG_MAX } from './songtag.js';

export const SYNC = 0xa5;          // first byte of every frame
export const MAX_PAYLOAD = 1024;   // largest payload a frame may carry
export const OVERHEAD = 6;         // SYNC + TYPE + LEN(2) + CRC(2)
export const BAUD = 921600;        // ST-LINK virtual COM port, 8N1 (ADR 0004)
export const BEATS_PER_FRAME = 256; // Beat marks per BEATS frame
export const START_BYTES = 20;     // START without a Song tag: file bytes 4..23
export const ST_VENDOR_ID = 0x0483; // STMicroelectronics USB vendor ID, for Connect

/** Message types; 0x0_ go App to Board, 0x8_ go Board to App. */
export const MSG = Object.freeze({
  HELLO: 0x01, START: 0x02, BEATS: 0x03, PCM: 0x04, STOP: 0x05,
  HELLO_ACK: 0x81, STATUS: 0x82, LOG: 0x83,
});

/** Board states carried by STATUS. */
export const STATE = Object.freeze({ IDLE: 0, LOADING: 1, PLAYING: 2, DONE: 3, PAUSED: 4 });

/* CRC-16/CCITT-FALSE table: one entry per byte value, poly 0x1021, MSB first. */
const CRC_TABLE = (() => {
  const t = new Uint16Array(256);
  for (let i = 0; i < 256; i++) {
    let c = i << 8;
    for (let b = 0; b < 8; b++) c = c & 0x8000 ? ((c << 1) ^ 0x1021) & 0xffff : (c << 1) & 0xffff;
    t[i] = c;
  }
  return t;
})();

/**
 * CRC-16/CCITT-FALSE, the checksum every frame ends with (same as link_crc16).
 * @param {number} crc running value; start with 0xFFFF
 * @param {Uint8Array} bytes data
 * @param {number} [start] first index
 * @param {number} [end] one past the last index
 * @returns {number} updated CRC
 */
export function crc16(crc, bytes, start = 0, end = bytes.length) {
  // Table step: the top byte of the CRC meets the next data byte
  for (let i = start; i < end; i++) crc = ((crc << 8) ^ CRC_TABLE[((crc >> 8) ^ bytes[i]) & 0xff]) & 0xffff;
  return crc;
}

/**
 * Builds one frame (same layout as link_encode).
 * @param {number} type message type
 * @param {Uint8Array} [payload] at most MAX_PAYLOAD bytes
 * @returns {Uint8Array} SYNC, TYPE, LEN, payload, CRC
 */
export function encodeFrame(type, payload = new Uint8Array(0)) {
  // Reject what the Board would drop as noise
  if (payload.length > MAX_PAYLOAD) throw new RangeError(`payload ${payload.length} > ${MAX_PAYLOAD}`);
  const n = payload.length;
  const out = new Uint8Array(OVERHEAD + n);
  // Header, payload, then CRC over everything after SYNC
  out[0] = SYNC;
  out[1] = type;
  out[2] = n & 0xff;
  out[3] = n >> 8;
  out.set(payload, 4);
  const crc = crc16(0xffff, out, 1, 4 + n);
  out[4 + n] = crc & 0xff;
  out[5 + n] = crc >> 8;
  return out;
}

/* Parser states, in the order the bytes of a frame arrive (as in link.c). */
const S_SYNC = 0, S_TYPE = 1, S_LEN0 = 2, S_LEN1 = 3, S_BODY = 4, S_CRC0 = 5, S_CRC1 = 6;

/** Byte-at-a-time frame parser, the JS twin of link_feed. */
export class FrameParser {
  /**
   * @param {(type: number, payload: Uint8Array) => void} onFrame called once per frame with a good CRC
   */
  constructor(onFrame) {
    this.onFrame = onFrame;
    this.state = S_SYNC;
    this.type = 0;
    this.len = 0;
    this.got = 0;
    this.crcRx = 0;
    this.crcErrors = 0;
    this.payload = new Uint8Array(MAX_PAYLOAD);
  }

  /**
   * Feeds a chunk of received bytes; calls onFrame for each complete frame.
   * @param {Uint8Array} chunk bytes as they came off the Link
   */
  feed(chunk) {
    for (let i = 0; i < chunk.length; i++) this.feedByte(chunk[i]);
  }

  /**
   * Feeds one byte.
   * @param {number} b byte value
   */
  feedByte(b) {
    switch (this.state) {
      // Header: wait for SYNC, then TYPE and a little-endian LEN
      case S_SYNC: if (b === SYNC) this.state = S_TYPE; return;
      case S_TYPE: this.type = b; this.state = S_LEN0; return;
      case S_LEN0: this.len = b; this.state = S_LEN1; return;
      case S_LEN1:
        this.len |= b << 8;
        this.got = 0;
        // An impossible length means we locked onto noise: resync
        if (this.len > MAX_PAYLOAD) { this.crcErrors++; this.state = S_SYNC; return; }
        this.state = this.len ? S_BODY : S_CRC0;
        return;
      // Payload bytes
      case S_BODY:
        this.payload[this.got++] = b;
        if (this.got === this.len) this.state = S_CRC0;
        return;
      // Trailer: hand the frame over only if the CRC matches
      case S_CRC0: this.crcRx = b; this.state = S_CRC1; return;
      case S_CRC1: {
        this.crcRx |= b << 8;
        this.state = S_SYNC;
        const head = new Uint8Array([this.type, this.len & 0xff, this.len >> 8]);
        const crc = crc16(crc16(0xffff, head), this.payload, 0, this.len);
        if (crc === this.crcRx) this.onFrame(this.type, this.payload.slice(0, this.len));
        else this.crcErrors++;
        return;
      }
      default: this.state = S_SYNC;
    }
  }
}

/**
 * Decodes HELLO_ACK: magic, firmware version, Playout buffer size, sample rate.
 * @param {Uint8Array} p payload
 * @returns {{ok: boolean, version: number, bufferBytes: number, sampleRate: number}}
 */
export function parseHelloAck(p) {
  // A short payload or a wrong magic is not a Spectrumz Board
  if (p.length < 14) return { ok: false, version: 0, bufferBytes: 0, sampleRate: 0 };
  const v = new DataView(p.buffer, p.byteOffset, p.byteLength);
  const magic = String.fromCharCode(p[0], p[1], p[2], p[3]);
  return { ok: magic === 'SPZ1', version: v.getUint16(4, true), bufferBytes: v.getUint32(6, true), sampleRate: v.getUint32(10, true) };
}

/**
 * START's payload: file bytes 4..23, then the Song tag in TAG_MAX bytes of ASCII, zero padded.
 * @param {Uint8Array} start file bytes 4..23 (spzSections)
 * @param {string} [tag] Song tag; none leaves the 20 bytes as they are
 * @returns {Uint8Array} 20 or 24 bytes
 */
export function startPayload(start, tag = '') {
  const clean = sanitizeTag(tag);
  if (!clean) return start;
  const p = new Uint8Array(START_BYTES + TAG_MAX);
  p.set(start);
  for (let i = 0; i < clean.length; i++) p[START_BYTES + i] = clean.charCodeAt(i);
  return p;
}

/**
 * The Song tag of a START payload (used by the Board ảo).
 * @param {Uint8Array} p START payload
 * @returns {string} clean tag, '' when START carries none
 */
export function startTag(p) {
  return p.length < START_BYTES + TAG_MAX ? '' : sanitizeTag(String.fromCharCode(...p.subarray(START_BYTES, START_BYTES + TAG_MAX)));
}

/**
 * Encodes HELLO_ACK (used by the Board ảo).
 * @param {{version: number, bufferBytes: number, sampleRate: number}} a fields
 * @returns {Uint8Array} 14-byte payload
 */
export function helloAckPayload({ version, bufferBytes, sampleRate }) {
  // Magic first, then the three numbers
  const p = new Uint8Array(14);
  const v = new DataView(p.buffer);
  p.set([0x53, 0x50, 0x5a, 0x31]); // "SPZ1"
  v.setUint16(4, version, true);
  v.setUint32(6, bufferBytes, true);
  v.setUint32(10, sampleRate, true);
  return p;
}

/**
 * Decodes STATUS.
 * @param {Uint8Array} p payload
 * @returns {{state: number, underruns: number, playPos: number, credit: number, buffered: number} | null}
 */
export function parseStatus(p) {
  // u8 state, u8 reserved, u16 Underruns, u32 Play position, u32 Credit, u32 bytes buffered
  if (p.length < 16) return null;
  const v = new DataView(p.buffer, p.byteOffset, p.byteLength);
  return { state: p[0], underruns: v.getUint16(2, true), playPos: v.getUint32(4, true), credit: v.getUint32(8, true), buffered: v.getUint32(12, true) };
}

/**
 * Encodes STATUS (used by the Board ảo).
 * @param {{state: number, underruns: number, playPos: number, credit: number, buffered: number}} s fields
 * @returns {Uint8Array} 16-byte payload
 */
export function statusPayload({ state, underruns, playPos, credit, buffered }) {
  // Same field order as parseStatus
  const p = new Uint8Array(16);
  const v = new DataView(p.buffer);
  p[0] = state;
  v.setUint16(2, Math.min(underruns, 0xffff), true);
  v.setUint32(4, playPos, true);
  v.setUint32(8, credit, true);
  v.setUint32(12, buffered, true);
  return p;
}

/**
 * Whether the song stands still at this STATUS: the Board paused it, or says it plays while the
 * Play position has not moved since the last STATUS. Feed the answer to stallStep. A healthy song
 * may stand still for one STATUS now and then: the Board ảo's DAC reports every 23 ms, STATUS
 * comes every 20 ms, and stallStep forgives anything shorter than a second.
 * @param {{state: number, playPos: number}} st the STATUS just received
 * @param {number} lastPos Play position of the STATUS before it, -1 for none
 * @returns {boolean} false while nothing has started to sound
 */
export function songStill(st, lastPos) {
  return st.state === STATE.PAUSED || (st.state === STATE.PLAYING && st.playPos === lastPos);
}
