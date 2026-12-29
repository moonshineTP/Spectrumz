/**
 * @file transport.js
 * @brief Byte pipes under the Link: Web Serial to the Board, or an in-page Board ảo.
 *
 * Both expose the same surface, so LinkSession never knows which one it drives:
 *   write(bytes) → Promise, onData(bytes) callback, onClose() callback, close(), label.
 */

import { BAUD, ST_VENDOR_ID } from './link.js';

/** The ST-LINK virtual COM port through Chrome's Web Serial API (ADR 0004). */
export class SerialTransport {
  /** @returns {boolean} this browser has Web Serial */
  static supported() { return typeof navigator !== 'undefined' && 'serial' in navigator; }

  /**
   * Asks the user to pick an ST port, then opens it at 921,600 baud 8N1. Call from a click.
   * @param {SerialPort} [port] a port granted before; skips the picker
   * @returns {Promise<SerialTransport>}
   */
  static async open(port) {
    // Chrome lists only ST devices, which includes every ST-LINK
    port ??= await navigator.serial.requestPort({ filters: [{ usbVendorId: ST_VENDOR_ID }] });
    await port.open({ baudRate: BAUD, dataBits: 8, stopBits: 1, parity: 'none', flowControl: 'none', bufferSize: 1 << 16 });
    return new SerialTransport(port);
  }

  /** @param {SerialPort} port an open port */
  constructor(port) {
    this.port = port;
    this.onData = null;
    this.onClose = null;
    this.closing = false;
    this.writer = port.writable.getWriter();
    const { usbVendorId, usbProductId } = port.getInfo();
    this.label = `ST-LINK ${hex4(usbVendorId)}:${hex4(usbProductId)}`;
    this.readLoop();
  }

  /** Reads until the port closes; a framing error drops one chunk, not the Link. */
  async readLoop() {
    // A fatal error leaves port.readable null and ends the loop
    while (this.port.readable && !this.closing) {
      this.reader = this.port.readable.getReader();
      try {
        for (;;) {
          const { value, done } = await this.reader.read();
          if (done) break;
          this.onData?.(value);
        }
      } catch (e) {
        if (!this.closing) console.warn('serial read:', e);
      } finally {
        this.reader.releaseLock();
      }
    }
    this.onClose?.();
  }

  /**
   * @param {Uint8Array} bytes frame bytes
   * @returns {Promise<void>} resolves once Chrome has taken the bytes
   */
  write(bytes) { return this.writer.write(bytes); }

  /** Cancels the read loop and closes the port. */
  async close() {
    this.closing = true;
    // Unlock both streams before closing, or close() throws
    try { await this.reader?.cancel(); } catch { /* already closed */ }
    try { this.writer.releaseLock(); } catch { /* already released */ }
    try { await this.port.close(); } catch { /* unplugged */ }
  }
}

/** The Board ảo in this page, with the Link's byte rate simulated. */
export class MockTransport {
  /**
   * @param {import('./board-mock.js').MockBoard} board Board ảo
   * @param {number} [bytesPerSec] simulated Link rate; 921,600 baud 8N1 = 92,160 B/s
   */
  constructor(board, bytesPerSec = BAUD / 10) {
    this.board = board;
    this.bps = bytesPerSec;
    this.busyUntil = 0;
    this.onData = null;
    this.onClose = null;
    this.label = 'Board ảo';
    board.onBytes = (b) => this.onData?.(b);
  }

  /**
   * Hands bytes to the Board ảo, then waits as long as the wire would take.
   * @param {Uint8Array} bytes frame bytes
   * @returns {Promise<void>}
   */
  async write(bytes) {
    this.board.receive(bytes);
    // Book wire time; sleep only when the backlog exceeds a timer tick
    const now = performance.now();
    this.busyUntil = Math.max(this.busyUntil, now) + (bytes.length / this.bps) * 1000;
    const wait = this.busyUntil - now;
    if (wait > 8) await new Promise((r) => setTimeout(r, wait));
  }

  /** Stops the Board ảo. */
  async close() {
    this.board.close();
    this.onClose?.();
  }
}

/** @param {number | undefined} v USB id @returns {string} four hex digits */
function hex4(v) { return (v ?? 0).toString(16).padStart(4, '0'); }
