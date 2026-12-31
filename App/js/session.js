/**
 * @file session.js
 * @brief Connect and Play over one transport: handshake, START, BEATS, then PCM by Credit.
 *
 * Follows "Play, step by step" in docs/protocol.md. The App never sends PCM past the
 * last Credit, so the Board's Playout buffer can never overflow, and a lost STATUS
 * costs nothing because the next one carries a newer Credit. Liveness follows
 * protocol.md §Liveness: a HELLO after 1 s without a frame, Link lost after 3 s silence.
 */

import { FrameParser, encodeFrame, parseHelloAck, parseStatus, startPayload, MSG, STATE, MAX_PAYLOAD } from './link.js';
import { spzSections } from './spz.js';

const HELLO_TIMEOUT_MS = 500; // per HELLO try at Connect
const HELLO_EVERY_MS = 1000;  // a HELLO after this long without sending any frame
const SILENT_MS = 3000;       // no HELLO_ACK or STATUS for this long = Link lost
const FILL_MS = 200;          // after the last PCM: Board dry and still for this long = samples lost on the Link
const GAP_MS = 100;           // no STATUS for this long (5 periods): the browser or the Link stood still, not the Board
export const STALL_MS = 1500; // Board dry and still for this long, whatever was sent for the lost samples = end

/** One Link to one Board (real or ảo). */
export class LinkSession {
  /**
   * @param {{write(b: Uint8Array): Promise<void>, onData: any, onClose: any, close(): Promise<void>, label: string}} transport
   * @param {{helloEveryMs?: number, silentMs?: number, fillMs?: number, stallMs?: number}} [opt] liveness periods and
   *        the end-of-song windows: before silence is sent, and before giving up; tests shorten them
   */
  constructor(transport, { helloEveryMs = HELLO_EVERY_MS, silentMs = SILENT_MS, fillMs = FILL_MS, stallMs = STALL_MS } = {}) {
    this.t = transport;
    this.info = null;            // HELLO_ACK fields
    this.status = null;          // last STATUS
    this.lastStatusAt = 0;
    this.lastRxAt = 0;           // last HELLO_ACK or STATUS
    this.lastTxAt = 0;           // last frame sent
    this.helloEveryMs = helloEveryMs;
    this.silentMs = silentMs;
    this.fillMs = fillMs;
    this.stallMs = stallMs;
    this.liveTimer = null;
    this.sent = 0;               // PCM bytes sent since START
    this.onStatus = () => {};    // (status, sent) per STATUS
    this.onLog = () => {};       // (text) per LOG
    this.onClose = () => {};     // transport closed
    this.onLost = () => {};      // Board silent for silentMs
    this.waiters = new Set();    // pending waitFrame calls
    this.parser = new FrameParser((type, p) => this.frame(type, p));
    transport.onData = (b) => this.parser.feed(b);
    transport.onClose = () => this.onClose();
  }

  /** @returns {number} frames dropped for a bad CRC */
  get crcErrors() { return this.parser.crcErrors; }

  /** @returns {SerialPort | null} the granted port under a real Link, else null */
  get port() { return this.t.port ?? null; }

  /** @returns {?import('./board-mock.js').MockBoard} the Board ảo under a mock Link, else null */
  get board() { return this.t.board ?? null; }

  /**
   * Routes one Board → App frame.
   * @param {number} type message type
   * @param {Uint8Array} p payload
   */
  frame(type, p) {
    // HELLO_ACK and STATUS prove the Board is alive
    if (type === MSG.HELLO_ACK || type === MSG.STATUS) this.lastRxAt = performance.now();
    // Keep the latest STATUS and tell the UI
    if (type === MSG.STATUS) {
      const s = parseStatus(p);
      if (!s) return;
      this.status = s;
      this.lastStatusAt = this.lastRxAt;
      this.onStatus(s, this.sent);
    } else if (type === MSG.LOG) {
      this.onLog(new TextDecoder().decode(p));
    }
    // Wake whoever waits for this kind of frame
    for (const w of [...this.waiters]) if (w.type === type && w.pred(p)) { this.waiters.delete(w); w.resolve(p); }
  }

  /**
   * Waits for a frame of one type that passes a test.
   * @param {number} type message type
   * @param {(p: Uint8Array) => boolean} pred test on the payload
   * @param {number} timeoutMs give up after this long
   * @param {AbortSignal} [signal] cancels the wait
   * @returns {Promise<Uint8Array>} the payload
   */
  waitFrame(type, pred, timeoutMs, signal) {
    return new Promise((resolve, reject) => {
      // An 'abort' listener added after the abort never fires, so check first
      if (signal?.aborted) return reject(new DOMException('stopped', 'AbortError'));
      const w = { type, pred, resolve: (p) => { cleanup(); resolve(p); } };
      // Time out, or abort with the caller
      const timer = setTimeout(() => { cleanup(); reject(new Error('timeout')); }, timeoutMs);
      const onAbort = () => { cleanup(); reject(new DOMException('stopped', 'AbortError')); };
      const cleanup = () => { clearTimeout(timer); this.waiters.delete(w); signal?.removeEventListener('abort', onAbort); };
      signal?.addEventListener('abort', onAbort);
      this.waiters.add(w);
    });
  }

  /**
   * Waits for a STATUS that passes a test, failing only if STATUS stops coming.
   * @param {(s: ReturnType<typeof parseStatus>) => boolean} pred test
   * @param {AbortSignal} [signal] cancels the wait
   * @returns {Promise<ReturnType<typeof parseStatus>>}
   */
  async waitStatus(pred, signal) {
    // Retry per silence window; a Board that still talks is still there
    for (;;) {
      try {
        return parseStatus(await this.waitFrame(MSG.STATUS, (p) => pred(parseStatus(p)), this.silentMs, signal));
      } catch (e) {
        if (e.message !== 'timeout') throw e;
        if (performance.now() - this.lastStatusAt >= this.silentMs) throw new Error('mất Link: Board ngừng gửi STATUS');
      }
    }
  }

  /**
   * Sends one frame and notes the time, for the liveness HELLO.
   * @param {number} type message type
   * @param {Uint8Array} [payload] payload
   * @returns {Promise<void>}
   */
  send(type, payload) {
    this.lastTxAt = performance.now();
    return this.t.write(encodeFrame(type, payload));
  }

  /** Starts liveness: a HELLO after helloEveryMs of quiet, onLost after silentMs of silence. */
  startLiveness() {
    this.stopLiveness();
    this.lastRxAt = performance.now();
    // Check a few times per period, so neither deadline slips by much
    const step = Math.max(10, Math.min(this.helloEveryMs, this.silentMs) / 4);
    this.liveTimer = setInterval(() => {
      const now = performance.now();
      // A silent Board: the Link is gone
      if (now - this.lastRxAt >= this.silentMs) { this.stopLiveness(); this.onLost(); return; }
      // A quiet App: one HELLO keeps the Board out of Begin, and its HELLO_ACK proves the Board
      if (now - this.lastTxAt >= this.helloEveryMs) this.send(MSG.HELLO).catch(() => {});
    }, step);
  }

  /** Stops the liveness timer. */
  stopLiveness() {
    clearInterval(this.liveTimer);
    this.liveTimer = null;
  }

  /**
   * Connect: HELLO until HELLO_ACK says "SPZ1".
   * @param {number} [tries] HELLOs to send
   * @returns {Promise<{ok: boolean, version: number, bufferBytes: number, sampleRate: number}>}
   */
  async hello(tries = 3) {
    // A Board still booting may miss the first HELLO
    for (let i = 0; i < tries; i++) {
      const ack = this.waitFrame(MSG.HELLO_ACK, () => true, HELLO_TIMEOUT_MS);
      await this.send(MSG.HELLO);
      try {
        const info = parseHelloAck(await ack);
        if (!info.ok) throw new Error('thiết bị trả lời nhưng không phải Board Spectrumz');
        // Connected: keep the Link alive from here on
        this.info = info;
        this.startLiveness();
        // A page closed or reloaded mid-song says no STOP. If this one comes within the Board's 3 s,
        // its HELLOs would keep that song waiting for PCM for ever, so clear the Board first.
        await this.send(MSG.STOP);
        return info;
      } catch (e) {
        if (e.message !== 'timeout') throw e;
      }
    }
    // A code, so the page can tell a silent program from a broken pipe
    throw Object.assign(new Error('Board không trả lời HELLO'), { code: 'NO_HELLO_ACK' });
  }

  /**
   * Play: streams one Spectrumz file and resolves once the Board reports done.
   * @param {Uint8Array} spz Spectrumz file
   * @param {AbortSignal} signal abort to stop early (the caller sends STOP)
   * @param {{tag?: string}} [opt] Song tag for the Board's loading screen
   * @returns {Promise<ReturnType<typeof parseStatus> & {lost: number}>} the final STATUS, and how many
   *          samples died on the Link and were made up with silence
   */
  async play(spz, signal, { tag = '' } = {}) {
    const { start, beats, pcm } = spzSections(spz);
    // This song's states; a pause (USER on the Board) is one of them: Credit stands still with it
    const fresh = (s) => s.state === STATE.LOADING || s.state === STATE.PLAYING || s.state === STATE.PAUSED;
    // After START the Board goes idle on its own only when it restarted (RESET, power). An
    // IDLE already in flight when START left is not that: it counts once this song was seen.
    let seen = false;
    const restarted = (x) => { if (fresh(x)) seen = true; return seen && x.state === STATE.IDLE; };
    const restartError = () => Object.assign(new Error('Board vừa khởi động lại'), { code: 'BOARD_RESTART' });
    // Clear the Board first, so no STATUS of an older song is read as this one's Credit
    await this.send(MSG.STOP);
    await this.waitStatus((s) => s.state === STATE.IDLE, signal);
    // START, then every Beat mark, before any PCM (ADR 0003)
    this.sent = 0;
    await this.send(MSG.START, startPayload(start, tag));
    for (let i = 0; i < beats.length; i += MAX_PAYLOAD) await this.send(MSG.BEATS, beats.subarray(i, i + MAX_PAYLOAD));
    // PCM, never past the last Credit
    while (this.sent < pcm.length) {
      const s = await this.waitStatus((x) => restarted(x) || (fresh(x) && x.credit > this.sent), signal);
      if (s.state === STATE.IDLE) throw restartError();
      while (this.sent < Math.min(s.credit, pcm.length)) {
        signal.throwIfAborted();
        const n = Math.min(MAX_PAYLOAD, s.credit - this.sent, pcm.length - this.sent) & ~1;
        await this.send(MSG.PCM, pcm.subarray(this.sent, this.sent + n));
        this.sent += n;
      }
    }
    // Everything sent: the Board sounds out what it holds. A PCM frame lost on the wire leaves it
    // short of total_samples: it would never say done, and the cat would glare instead of going to
    // sleep. An empty buffer and a Play position that stands still tell exactly how many samples are
    // missing, so silence takes their place and the Board ends the song itself. During the 3 s wait
    // before sound the buffer holds PCM, so neither rule can fire there, and a pause restarts both
    // windows: a Board that chose to stand still has lost nothing. A hole in the STATUS stream
    // restarts the short one: after a stalled browser the last PCM may still be on its way.
    const total = pcm.length / 2;
    let lastPos = -1, since = performance.now(), dryFrom = since, statusAt = since, lost = 0;
    for (;;) {
      const s = await this.waitStatus((x) => {
        if (restarted(x)) return true;
        const now = performance.now(), hole = now - statusAt > GAP_MS;
        statusAt = now;
        if (x.playPos !== lastPos || x.state === STATE.PAUSED) { lastPos = x.playPos; since = dryFrom = now; }
        if (hole || x.buffered > 0) dryFrom = now;
        return x.state === STATE.DONE || (x.buffered === 0 && (now - dryFrom > this.fillMs || now - since > this.stallMs));
      }, signal);
      if (s.state === STATE.IDLE) throw restartError();
      if (s.state === STATE.DONE) return { ...s, lost };
      // Silence did not help for stallMs: end the song here, and take the Board to Ready as well
      if (performance.now() - since > this.stallMs) { await this.stop(); return { ...s, lost }; }
      // The bytes sent pass the Credit count here on purpose: the Board never got the lost ones, and
      // the last PCM left within the Credit, so all that is missing fits the empty buffer. The Board
      // keeps no more than total samples, so filling twice adds nothing.
      // Each round moves the Play position or meets the 1.5 s above, so the rounds end
      lost = Math.max(lost, total - s.playPos);
      await this.fill(total - s.playPos, signal);
      dryFrom = performance.now();
    }
  }

  /**
   * Sends silence in place of samples the Board never got.
   * @param {number} n samples
   * @param {AbortSignal} signal abort to stop early
   */
  async fill(n, signal) {
    for (let bytes = n * 2; bytes > 0; bytes -= MAX_PAYLOAD) {
      signal.throwIfAborted();
      await this.send(MSG.PCM, new Uint8Array(Math.min(MAX_PAYLOAD, bytes)));
    }
  }

  /**
   * After a Board restart: one HELLO now, not at the next liveness tick, and wait for its answer.
   * @param {number} [timeoutMs] time the Board may take to boot and answer
   * @returns {Promise<void>} resolves on HELLO_ACK; rejects with 'timeout'
   */
  async rehello(timeoutMs = this.silentMs) {
    const ack = this.waitFrame(MSG.HELLO_ACK, () => true, timeoutMs);
    await this.send(MSG.HELLO);
    await ack;
  }

  /** Stop: tells the Board to go idle. @returns {Promise<void>} */
  stop() { return this.send(MSG.STOP); }

  /** Stops liveness and closes the transport. @returns {Promise<void>} */
  close() {
    this.stopLiveness();
    return this.t.close();
  }
}
