/**
 * @file dac-worklet.js
 * @brief The Board ảo's DAC: an AudioWorklet that pulls from the Playout buffer.
 *
 * Each process() call fills 128 samples, the way each DMA half-transfer callback on the
 * Board refills half of the DAC buffer (ch.5). The ring and the start/Underrun rule live
 * in ring.js, shared with the Node tests.
 */

import { Dac } from './ring.js';

const REPORT_EVERY = 4; // blocks between reports: 4 x 128 / 22,050 Hz = 23 ms

/** Audio thread side of the Board ảo. */
class SpzDac extends AudioWorkletProcessor {
  /**
   * @param {{processorOptions: {cap: number, hold: number}}} options Playout buffer size and
   *        the silent samples after START before sound may start
   */
  constructor(options) {
    super();
    this.dac = new Dac(options.processorOptions.cap, options.processorOptions.hold);
    this.blocks = 0;
    // Main thread commands: arm a song, hand over PCM, or pause and resume
    this.port.onmessage = ({ data }) => {
      if (data.type === 'arm') this.dac.reset(data.total);
      else if (data.type === 'pcm') this.dac.ring.write(data.samples);
      else if (data.type === 'pause') {
        this.dac.paused = data.paused;
        // Report at once, so STATUS carries the Play position where the sound stopped
        this.report();
      }
    };
  }

  /** Sends the Play position and the DAC's flags to the main thread. */
  report() {
    const { ring } = this.dac;
    this.port.postMessage({ rd: ring.rd, sounding: this.dac.sounding, underruns: this.dac.underruns, done: this.dac.done() });
  }

  /**
   * Fills one output block and, every few blocks, reports the Play position.
   * @param {Float32Array[][]} _inputs unused
   * @param {Float32Array[][]} outputs one mono output
   * @returns {boolean} true to keep running
   */
  process(_inputs, outputs) {
    this.dac.render(outputs[0][0]);
    // Report often enough for STATUS every 20 ms
    if (++this.blocks % REPORT_EVERY === 0) this.report();
    return true;
  }
}

registerProcessor('spz-dac', SpzDac);
