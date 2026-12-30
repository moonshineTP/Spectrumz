/**
 * @file ring.js
 * @brief The Playout buffer and Credit, the JS twin of the ring in Src/core/link.c.
 *
 * The Board ảo uses it inside its AudioWorklet (the DAC) and Node tests use it directly,
 * so this file imports nothing and touches no DOM.
 */

/** Silent DAC samples after START before sound may start: 3 s at 22,050 Hz, so the Hole
 *  always lasts at least 3 s (protocol.md "When sound starts", HOLE_MIN_MS). */
export const HOLD_SAMPLES = (3000 * 22050) / 1000; // SCENE_HOLE_MIN_MS x 22,050 Hz = 66,150; parity.test.mjs locks it to scene.h

/**
 * Credit: total PCM bytes, counted from START, the Board can hold right now.
 * @param {number} rd samples read (sounded) since START
 * @param {number} cap ring size in samples
 * @param {number} total samples announced by START
 * @returns {number} bytes the App may send up to; never past the song's end
 */
export function creditOf(rd, cap, total) {
  // Everything read so far plus a full buffer, clamped to the song
  return Math.min((rd + cap) * 2, total * 2);
}

/** Ring of s16 samples; wr and rd count samples since START, so wr - rd is the fill. */
export class PlayoutRing {
  /**
   * @param {number} cap size in samples; must be a power of two
   */
  constructor(cap) {
    // The mask trick below needs a power of two, as in link_init
    if (cap & (cap - 1)) throw new RangeError('cap must be a power of two');
    this.cap = cap;
    this.mask = cap - 1;
    this.buf = new Int16Array(cap);
    this.start(0);
  }

  /**
   * Empties the ring for a new song (link_stream_start).
   * @param {number} total song length in samples
   */
  start(total) {
    this.wr = 0;
    this.rd = 0;
    this.total = total;
  }

  /**
   * Stores samples (link_pcm_write).
   * @param {Int16Array} src samples
   * @returns {number} samples stored; fewer only if the App broke its Credit
   */
  write(src) {
    // Clamp to free space and to what is left of the song
    const n = Math.min(src.length, this.cap - (this.wr - this.rd), this.total - this.wr);
    for (let i = 0; i < n; i++) this.buf[(this.wr + i) & this.mask] = src[i];
    this.wr += n;
    return n;
  }

  /**
   * Takes up to n samples out (link_pcm_read), as float for Web Audio.
   * @param {Float32Array} dst destination, scaled to [-1, 1)
   * @param {number} n samples wanted
   * @returns {number} samples copied; fewer than n means an Underrun or the end
   */
  readFloat(dst, n) {
    // Take what is buffered, up to n
    const m = Math.min(n, this.wr - this.rd);
    for (let i = 0; i < m; i++) dst[i] = this.buf[(this.rd + i) & this.mask] / 32768;
    this.rd += m;
    return m;
  }

  /** @returns {number} samples waiting (link_buffered) */
  buffered() { return this.wr - this.rd; }

  /** @returns {number} Credit in bytes (link_credit) */
  credit() { return creditOf(this.rd, this.cap, this.total); }

  /** @returns {boolean} every sample of the song has arrived (link_received_all) */
  receivedAll() { return this.wr >= this.total; }
}

/**
 * The DAC side of a Board: decides when sound starts, counts Underruns, reports done.
 * Shared by the AudioWorklet and the Node tests, so both follow one rule.
 */
export class Dac {
  /**
   * @param {number} cap Playout buffer size in samples
   * @param {number} [hold] silent samples after START before sound may start
   */
  constructor(cap, hold = HOLD_SAMPLES) {
    this.ring = new PlayoutRing(cap);
    this.hold = hold;
    this.reset(0);
  }

  /**
   * Arms a new song: silent until protocol.md "When sound starts" allows it.
   * @param {number} total samples announced by START
   */
  reset(total) {
    this.ring.start(total);
    this.sounding = false;
    this.starved = false;
    this.underruns = 0;
    this.waited = 0; // silent samples played since START
    this.paused = false;
  }

  /**
   * Fills one block of output, like one DMA half-transfer callback on the Board.
   * @param {Float32Array} out block to fill; silence where no sample is due
   * @returns {number} samples sounded in this block
   */
  render(out) {
    // Paused: silence, and the read index stands still, so the song resumes on the same sample
    if (this.paused) {
      out.fill(0);
      return 0;
    }
    const r = this.ring;
    // Sound starts once the buffer is full or the whole song has arrived, and never before
    // `hold` silent samples have played: the wait runs on the music's own clock
    const ready = r.buffered() >= r.cap || (r.receivedAll() && r.total > 0);
    if (!this.sounding && ready && this.waited >= this.hold) this.sounding = true;
    if (!this.sounding) {
      out.fill(0);
      if (r.total > 0) this.waited += out.length;
      return 0;
    }
    // Take what is there; a short read mid-song is one Underrun episode
    const got = r.readFloat(out, out.length);
    out.fill(0, got);
    const starved = got < out.length && r.rd < r.total;
    if (starved && !this.starved) this.underruns++;
    this.starved = starved;
    return got;
  }

  /** @returns {boolean} every sample of the song has sounded */
  done() { return this.ring.total > 0 && this.ring.rd >= this.ring.total; }
}
