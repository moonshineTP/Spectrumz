/**
 * @file board-mock.js
 * @brief Board ảo: the Board's half of docs/protocol.md, run inside the App.
 *
 * It answers HELLO, takes START, BEATS and PCM, grants Credit and sends STATUS every
 * 20 ms, exactly as the firmware must. Sound comes from a pluggable DAC: WorkletDac plays
 * through the speakers; ManualDac lets Node tests step time by hand. So the App's Link
 * code is tested against the protocol before any Board runs it. Liveness follows
 * protocol.md §Liveness: HELLO takes the screen from Begin to Ready, and 3 s without a
 * valid frame sends it back to Begin.
 *
 * It also has the kit's hardware: the USER button (F7: pause and resume), the gyroscope (F8),
 * the black RESET button and the one USB cable, which carries both power and the Link.
 */

import { FrameParser, encodeFrame, MSG, STATE, START_BYTES, helloAckPayload, statusPayload, startTag } from './link.js';
import { creditOf, Dac, HOLD_SAMPLES } from './ring.js';
import { SAMPLE_RATE } from './spz.js';
import * as input from './input.js';

export const MOCK_CAP = 32768;   // Playout buffer, samples: 1.49 s at 22,050 Hz, a power of two
export const MOCK_VERSION = 1;   // firmware version the Board ảo reports
export const STATUS_MS = 20;     // STATUS period (protocol.md)
export const SILENT_MS = 3000;   // no valid frame for this long: back to Begin
export const BOOT_MS = 600;      // after RESET or power-on the firmware says nothing this long

/** DAC in an AudioWorklet: audible, runs on the audio thread. */
export class WorkletDac {
  /**
   * Opens a 22,050 Hz AudioContext and loads the worklet; call from a click.
   * @param {number} cap Playout buffer size in samples
   * @param {number} [hold] silent samples after START before sound may start
   * @returns {Promise<WorkletDac>}
   */
  static async create(cap, hold = HOLD_SAMPLES) {
    // The context runs at the Board's own rate, so one sample sounded = one Play position step
    const ctx = new AudioContext({ sampleRate: SAMPLE_RATE, latencyHint: 'playback' });
    await ctx.audioWorklet.addModule(new URL('./dac-worklet.js', import.meta.url));
    const node = new AudioWorkletNode(ctx, 'spz-dac', { numberOfInputs: 0, outputChannelCount: [1], processorOptions: { cap, hold } });
    const amp = new GainNode(ctx);
    node.connect(amp).connect(ctx.destination);
    return new WorkletDac(ctx, node, amp);
  }

  /**
   * @param {AudioContext} ctx running context
   * @param {AudioWorkletNode} node the DAC node
   * @param {GainNode} amp the amplifier between the DAC and the speaker
   */
  constructor(ctx, node, amp) {
    this.ctx = ctx;
    this.node = node;
    this.amp = amp;
    this.report = { rd: 0, sounding: false, underruns: 0, done: false };
    // The audio thread reports the Play position every ~23 ms
    node.port.onmessage = ({ data }) => { this.report = data; };
  }

  /** @param {number} total samples of the new song; 0 silences the DAC */
  arm(total) {
    this.ctx.resume();
    this.report = { rd: 0, sounding: false, underruns: 0, done: false };
    this.node.port.postMessage({ type: 'arm', total });
  }

  /** @param {Int16Array} samples PCM to append; ownership moves to the audio thread */
  push(samples) { this.node.port.postMessage({ type: 'pcm', samples }, [samples.buffer]); }

  /** @param {boolean} paused true stops reading the Playout buffer */
  pause(paused) { this.node.port.postMessage({ type: 'pause', paused }); }

  /** @param {number} gain the amplifier's, 0 to 1; it glides there in some 50 ms, without a click */
  setVolume(gain) { this.amp.gain.setTargetAtTime(gain, this.ctx.currentTime, 0.015); }

  /** Releases the audio device. */
  close() { this.ctx.close(); }
}

/** DAC driven by hand, for tests: advance(n) sounds n samples at once. */
export class ManualDac {
  /**
   * @param {number} cap Playout buffer size in samples
   * @param {number} [hold] silent samples after START before sound may start
   */
  constructor(cap, hold = HOLD_SAMPLES) {
    this.dac = new Dac(cap, hold);
    this.block = new Float32Array(128);
  }

  /** @returns {{rd: number, sounding: boolean, underruns: number, done: boolean}} latest state */
  get report() {
    const d = this.dac;
    return { rd: d.ring.rd, sounding: d.sounding, underruns: d.underruns, done: d.done() };
  }

  /** @param {number} total samples of the new song */
  arm(total) { this.dac.reset(total); }

  /** @param {Int16Array} samples PCM to append */
  push(samples) { this.dac.ring.write(samples); }

  /** @param {boolean} paused true stops reading the Playout buffer */
  pause(paused) { this.dac.paused = paused; }

  /** Nobody listens to a test. */
  setVolume() {}

  /** @param {number} n samples of time to play, in 128-sample blocks */
  advance(n) { for (let i = 0; i < n; i += 128) this.dac.render(this.block); }

  /** Nothing to release. */
  close() {}
}

/** The Board's protocol logic around one DAC. */
export class MockBoard {
  /**
   * @param {WorkletDac | ManualDac} dac where the PCM goes
   * @param {{cap?: number, statusMs?: number, silentMs?: number}} [opt] buffer size, STATUS
   *        period and the silence that sends the screen back to Begin
   */
  constructor(dac, { cap = MOCK_CAP, statusMs = STATUS_MS, silentMs = SILENT_MS } = {}) {
    this.dac = dac;
    this.cap = cap;
    this.silentMs = silentMs;
    this.onBytes = null; // Board → App bytes; the transport sets it
    this.parser = new FrameParser((type, p) => this.handle(type, p));
    this.scene = 'begin'; // screen: 'begin' until a HELLO, then 'ready'
    this.lastRxAt = performance.now();
    this.state = STATE.IDLE;
    this.total = 0;
    this.received = 0;
    this.marks = [];
    this.doneLogged = false;
    this.meter = 0;
    this.tag = '';         // Song tag of the last START, '' for none
    this.plugged = true;   // the USB cable: power and Link
    this.bootUntil = 0;    // the firmware runs from this time on
    this.buttonRaw = false; // USER, as the pin reads it
    this.turned = 0;       // mdeg the kit turned since the last tick
    this.tilt = null;
    this.button = null;
    this.lastTickAt = performance.now();
    this.onReset = null;      // the App's hook: the Board just restarted
    this.onPlugChange = null; // the App's hook: the USB plug was pulled or inserted
    this.timer = statusMs > 0 ? setInterval(() => this.tick(), statusMs) : null;
  }

  /**
   * Sends one frame to the App.
   * @param {number} type message type
   * @param {Uint8Array} [payload] payload
   */
  send(type, payload) { if (this.running) this.onBytes?.(encodeFrame(type, payload)); }

  /** @param {string} text LOG message, ASCII */
  log(text) { this.send(MSG.LOG, new TextEncoder().encode(text)); }

  /** @param {Uint8Array} bytes App → Board bytes off the Link */
  receive(bytes) { if (this.running) this.parser.feed(bytes); }

  /** @returns {boolean} true while the kit has power and its firmware has booted */
  get running() { return this.plugged && performance.now() >= this.bootUntil; }

  /** @returns {boolean} true while the DAC really drives the speaker */
  get sounding() {
    const r = this.dac.report;
    return this.running && this.state === STATE.PLAYING && r.sounding && !r.done;
  }

  /**
   * While paused, what holds the App back: a Credit that stands still.
   * @returns {?{credit: number, received: number, all: boolean}} both counts in bytes; all is true
   *          once the whole song has arrived, so the App has nothing left to wait for
   */
  get pauseFlow() {
    if (!this.running || this.state !== STATE.PAUSED) return null;
    const credit = creditOf(this.dac.report.rd, this.cap, this.total);
    return { credit, received: this.received * 2, all: this.received >= this.total };
  }

  /** @param {boolean} down raw level of the USER button, bounce and all */
  setButton(down) { this.buttonRaw = down; }

  /** @param {number} mdeg how far the kit just turned, thousandths of a degree, clockwise + */
  turn(mdeg) { this.turned += mdeg; }

  /**
   * What the kit's inputs do to the Dance, as show_in_t; null outside Dance, where they are
   * ignored. A paused song is still in Dance, so the lean stays.
   * @returns {?{lean: number, panic: boolean}}
   */
  showIn() {
    if (!this.running || (this.state !== STATE.PLAYING && this.state !== STATE.PAUSED)) return null;
    const lean = this.tilt ? input.tiltLean(this.tilt) : 0;
    return { lean, panic: this.tilt?.panic ?? false };
  }

  /**
   * F7: stops or restarts the sound of a song, as only the Board may (protocol.md §Pause).
   * @param {boolean} paused true pauses a playing song, false resumes a paused one
   */
  setPaused(paused) {
    // Any other state has nothing to pause or resume
    if (!this.running || this.state !== (paused ? STATE.PLAYING : STATE.PAUSED)) return;
    this.state = paused ? STATE.PAUSED : STATE.PLAYING;
    this.dac.pause(paused);
    this.log(paused ? 'USER: paused' : 'USER: resumed');
  }

  /** Forgets everything a restarted firmware forgets, and shows Begin. */
  restart() {
    this.dac.arm(0);
    this.state = STATE.IDLE;
    this.scene = 'begin';
    this.total = this.received = this.meter = this.turned = 0;
    this.tag = '';
    this.marks = [];
    this.doneLogged = false;
    this.tilt = this.button = null;
    // A half-received frame is lost with the rest
    this.parser = new FrameParser((type, p) => this.handle(type, p));
  }

  /** The black RESET button (NRST): the song is gone and the firmware boots again. */
  reset() {
    if (!this.plugged) return;
    this.restart();
    this.bootUntil = performance.now() + BOOT_MS;
    this.onReset?.();
  }

  /** @param {boolean} plugged the USB cable: pulling it powers the kit off, plugging it boots */
  setPlugged(plugged) {
    if (plugged === this.plugged) return;
    this.plugged = plugged;
    this.restart();
    this.bootUntil = plugged ? performance.now() + BOOT_MS : 0;
    this.onPlugChange?.(plugged);
  }

  /**
   * Acts on one frame, like the Link thread on the Board.
   * @param {number} type message type
   * @param {Uint8Array} p payload
   */
  handle(type, p) {
    const v = new DataView(p.buffer, p.byteOffset, p.byteLength);
    // Any valid frame proves the App is still there
    this.lastRxAt = performance.now();
    switch (type) {
      // Handshake: prove this is a Spectrumz Board; it only ever moves Begin to Ready
      case MSG.HELLO:
        if (this.scene === 'begin') { this.scene = 'ready'; this.log('Ready'); }
        this.send(MSG.HELLO_ACK, helloAckPayload({ version: MOCK_VERSION, bufferBytes: this.cap * 2, sampleRate: SAMPLE_RATE }));
        return;
      // A new song: empty the buffer and wait for marks and PCM
      case MSG.START: {
        if (p.length < START_BYTES) return this.log('START too short');
        this.total = v.getUint32(8, true);
        this.meter = p[5];
        this.tag = startTag(p);
        this.marks = [];
        this.received = 0;
        this.doneLogged = false;
        this.dac.arm(this.total);
        this.state = STATE.LOADING;
        this.log(`START${this.tag ? ` [${this.tag}]` : ''} ${v.getUint32(0, true)} Hz, ${this.total} samples, ${v.getUint32(12, true)} beats, M=${this.meter}`);
        return;
      }
      // Beat marks, appended in order
      case MSG.BEATS:
        for (let i = 0; i + 4 <= p.length; i += 4) this.marks.push(v.getUint32(i, true));
        return;
      // PCM into the Playout buffer; an odd last byte is ignored, as in link_pcm_write
      case MSG.PCM: {
        // Paused included: PCM within the Credit already granted still has its place
        if (this.state === STATE.IDLE || this.state === STATE.DONE) return;
        const n = p.length >> 1;
        const s = new Int16Array(n);
        for (let i = 0; i < n; i++) s[i] = v.getInt16(2 * i, true);
        this.received += n;
        this.dac.push(s);
        return;
      }
      // Stop: silence and go idle
      case MSG.STOP:
        this.dac.arm(0);
        this.state = STATE.IDLE;
        this.total = 0;
        this.received = 0;
        this.tag = '';
        this.log('STOP');
        return;
      default:
        this.log(`unknown type 0x${type.toString(16)}`);
    }
  }

  /** Every STATUS_MS: update the state from the DAC and send STATUS. */
  tick() {
    const now = performance.now();
    const dt = now - this.lastTickAt;
    this.lastTickAt = now;
    // Off or booting: no firmware, so no inputs and no STATUS
    if (!this.running) { this.turned = 0; return; }
    this.stepInputs(dt);
    const r = this.dac.report;
    // The DAC decides when sound starts and when the song has sounded out
    if (this.state === STATE.LOADING && r.sounding) this.state = STATE.PLAYING;
    if (this.state === STATE.PLAYING && r.done) {
      this.state = STATE.DONE;
      if (!this.doneLogged) { this.doneLogged = true; this.log(`done, ${r.underruns} underruns`); }
    }
    // A silent App: drop any stream and show Begin, but play out what is buffered first
    const silent = performance.now() - this.lastRxAt >= this.silentMs;
    if (silent && this.scene !== 'begin' && (this.state !== STATE.PLAYING || this.received <= r.rd)) {
      this.dac.arm(0);
      this.state = STATE.IDLE;
      this.total = 0;
      this.received = 0;
      this.scene = 'begin';
      this.log('Link silent: Begin');
    }
    // Credit and fill follow the ring; idle grants nothing
    const live = this.state !== STATE.IDLE;
    this.send(MSG.STATUS, statusPayload({
      state: this.state,
      underruns: r.underruns,
      playPos: live ? r.rd : 0,
      credit: live ? creditOf(r.rd, this.cap, this.total) : 0,
      buffered: live ? Math.max(0, this.received - r.rd) * 2 : 0,
    }));
  }

  /**
   * The kit's inputs for dt milliseconds, as the firmware reads them.
   * @param {number} dt time since the previous step, ms
   */
  stepInputs(dt) {
    if (dt <= 0) return;
    this.tilt ??= input.createTilt();
    this.button ??= input.createButton();
    // A gyroscope reports the mean turn rate since its last sample: mdeg over ms, in mdps
    input.tiltStep(this.tilt, Math.round((this.turned * 1000) / dt), Math.round(dt));
    this.turned = 0;
    // F7: one debounced press toggles pause and resume
    if (input.buttonStep(this.button, this.buttonRaw, Math.round(dt))) this.setPaused(this.state === STATE.PLAYING);
  }

  /** Stops the STATUS timer and releases the DAC. */
  close() {
    if (this.timer) clearInterval(this.timer);
    this.dac.close();
  }
}
