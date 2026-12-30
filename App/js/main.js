/**
 * @file main.js
 * @brief The App's page: wires Convert, Connect, Play and the beat check to the DOM.
 *
 * Every domain rule lives in the other modules; this file only holds UI state, turns
 * events into calls, and draws what the Board reports.
 */

import { decodeMono, toS16, detectTempo, beatGrid, bassAccents, tempoOfMarks } from './convert.js';
import { refuseReference, truthUrls, parseBeats, fMeasure, F_TARGET, TOLERANCE_S } from './check.js';
import { estimateMeter } from './meter.js';
import { SAMPLE_RATE, HEADER_BYTES, buildSpz, parseSpz, toWav, beatsText } from './spz.js';
import { STATE, songStill } from './link.js';
import { SerialTransport, MockTransport } from './transport.js';
import { MockBoard, WorkletDac, MOCK_CAP } from './board-mock.js';
import { LinkSession } from './session.js';
import { BeatLocator } from './beat.js';
import { loadArt, danceName, METER_LABEL } from './show.js';
import { createStall, stallStep } from './input.js';
import { BUILT_IN, metronomeSong } from './metronome.js';
import { SCENE, sceneRingQ16 } from './scene.js';
import { LcdMirror, SceneClock } from './lcd.js';
import { songTag } from './songtag.js';

const $ = (id) => document.getElementById(id);
const STATE_VI = ['chờ', 'nạp đệm', 'đang phát', 'xong', 'tạm dừng'];

/** UI state: one Song, at most one Link, at most one Play. */
const app = {
  song: null,        // {name, sampleRate, pcm, marks, meter, firstDownbeat, tempo, auto, peaks}
  spz: null,         // cached file bytes; null when Meter or Downbeat changed
  session: null,     // LinkSession
  panel: null,       // kit-panel.js handle, once the Virtual Board has mounted
  rebooting: false,  // the Board restarted and has not yet answered the HELLO
  stall: createStall(), // stall_t of the song in Play, stepped per STATUS
  stalled: 0,        // stall_step's answer, 0..255: how far the cat has come down
  stallPos: -1,      // Play position of the previous STATUS
  stallAt: 0,        // when the previous STATUS came, ms
  pausedMsg: false,  // the Play card says the Board paused
  play: null,        // AbortController of the running Play
  map: null,         // Beat map the Board got with this Play
  locator: null,     // BeatLocator over app.map
  lcd: new LcdMirror($('lcd')),
  scene: new SceneClock(performance.now()), // the Board's scene, mirrored 1:1 (docs/scenes.md)
  waveBase: null,    // offscreen canvas: waveform and Beat marks
  lastDraw: '',
};

/** @returns {'board' | 'mock' | null} which Link is live, read from the session */
const linkKind = () => (app.session ? (app.session.board ? 'mock' : 'board') : null);

/* ------------------------------------------------------------ small helpers */

/**
 * Shows a status line under a step.
 * @param {string} id element id
 * @param {string} text message
 * @param {'' | 'ok' | 'err'} [kind] colour
 */
function say(id, text, kind = '') {
  const el = $(id);
  // frame() repeats its messages; an unchanged text must not wake a screen reader. The title keeps
  // the whole text where a line is cut short.
  if (el.textContent !== text) el.textContent = el.title = text;
  el.className = `msg ${kind}`;
}

/**
 * How long a phase took, as CubeIDE's build console prints it: 45s.012ms, or 1m:5s.012ms.
 * @param {number} ms elapsed milliseconds
 * @returns {string}
 */
function took(ms) {
  // Whole minutes, the seconds left, then the milliseconds in three digits
  const m = Math.floor(ms / 60000), s = Math.floor(ms / 1000) % 60, f = String(Math.floor(ms) % 1000).padStart(3, '0');
  return `${m ? `${m}m:` : ''}${s}s.${f}ms`;
}

/**
 * Adds one line to the Link log, laid out like CubeIDE's build console: a phase opens with a
 * timed "**** … ****" banner and ends with a timed finish line; the lines between carry no time.
 * @param {string} text line
 * @param {'' | 'board' | 'err' | 'start' | 'done'} [kind] who said it, or which end of a phase
 */
function log(text, kind = '') {
  const li = document.createElement('li');
  li.className = kind;
  // Only the two ends of a phase carry the wall-clock time
  const at = new Date().toLocaleTimeString('vi-VN', { hour12: false });
  li.textContent = kind === 'start' ? `${at} **** ${text} ****` : kind === 'done' ? `${at} ${text}` : text;
  const ol = $('log');
  ol.append(li);
  // Keep the log short and scrolled to the newest line
  while (ol.children.length > 300) ol.firstChild.remove();
  ol.scrollTop = ol.scrollHeight;
}

/** @param {number} s seconds @returns {string} m:ss.d */
const clock = (s) => `${Math.floor(s / 60)}:${(s % 60).toFixed(1).padStart(4, '0')}`;
/** @param {number} b bytes @returns {string} human size */
const size = (b) => (b >= 1 << 20 ? `${(b / (1 << 20)).toFixed(1)} MB` : `${(b / 1024).toFixed(1)} KB`);
/** @param {number} n integer @returns {string} with thousands separators */
const num = (n) => n.toLocaleString('en-US');

/**
 * Offers bytes as a file download.
 * @param {BlobPart} data contents
 * @param {string} name file name
 * @param {string} type MIME type
 */
function download(data, name, type) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([data], { type }));
  a.download = name;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

/** @param {string} name file name @returns {string} name without its extension */
const stem = (name) => name.replace(/\.[^.]+$/, '');

/** @param {string} name Theme colour, e.g. 'sand' @returns {string} its CSS value, so style.css stays the one source */
const theme = (name) => getComputedStyle(document.documentElement).getPropertyValue(`--${name}`).trim();

/* ------------------------------------------------------------ capabilities */

/** Speaks up only when the browser lacks something the App needs; silent otherwise. */
function checkSupport() {
  // Without Web Audio there is no Convert and no Board ảo
  if (!('OfflineAudioContext' in window) || !('AudioWorkletNode' in window))
    say('convertMsg', 'Trình duyệt này thiếu Web Audio: hãy mở App bằng Chrome hoặc Edge bản mới.', 'err');
  // Without Web Serial only the Board ảo can play
  if (!SerialTransport.supported()) {
    $('connectBoard').disabled = true;
    say('linkMsg', 'Trình duyệt này không có Web Serial: hãy mở App bằng Chrome hoặc Edge trên máy tính. Board ảo vẫn dùng được.', 'err');
  }
}

/* ------------------------------------------------------------ Convert */

/**
 * Convert: a Source file or a saved Spectrumz file becomes the current Song.
 * @param {File} file what the user dropped
 */
async function loadFile(file) {
  // The Board plays the song it got in START: a new one waits until this Play ends
  if (app.play) { say('convertMsg', 'Đang phát: bấm Dừng trước khi đổi bài.', 'err'); return; }
  const drop = $('drop');
  drop.classList.add('busy');
  try {
    const bytes = new Uint8Array(await file.arrayBuffer());
    const isSpz = bytes.length >= 4 && String.fromCharCode(...bytes.subarray(0, 4)) === 'SPZ1';
    // A Spectrumz file already holds everything; anything else goes through Convert
    const song = isSpz ? await fromSpz(bytes, file.name) : await fromSource(bytes, file.name);
    setSong(song);
    say('convertMsg', isSpz ? 'Đã nạp file Spectrumz.' : `Đã Convert: ${num(song.marks.length - 1)} Beat mark, file Spectrumz ${size(currentSpz().length)}.`, 'ok');
  } catch (e) {
    console.error(e);
    // decodeAudioData rejects with EncodingError on a format Chrome cannot read
    const unreadable = e.name === 'EncodingError' || /decode audio/i.test(e.message);
    say('convertMsg', unreadable ? 'Chrome không đọc được file này. Hãy dùng mp3, wav, flac, ogg hoặc m4a, hoặc một file .spz đã lưu.' : `Không Convert được: ${e.message}`, 'err');
  } finally {
    drop.classList.remove('busy');
  }
}

/**
 * Loads one built-in click track: its Beat map is exact by construction, so nothing is detected.
 * @param {{meter: number, tempo: number, name: string}} spec one of metronome.js BUILT_IN
 */
function loadBuiltIn(spec) {
  // Same rule as a dropped file: the Board plays the song it got in START
  if (app.play) { say('convertMsg', 'Đang phát: bấm Dừng trước khi đổi bài.', 'err'); return; }
  // Tempo, Beat marks and size stand on the song's own line below
  setSong(metronomeSong(spec));
  say('convertMsg', 'Đã nạp bài có sẵn.', 'ok');
}

/**
 * Convert a Source file: decode, find beats, measure accents.
 * @param {Uint8Array} bytes Source file
 * @param {string} name file name
 * @returns {Promise<object>} Song
 */
async function fromSource(bytes, name) {
  // Decode and resample with the Web Audio API
  say('convertMsg', 'Đang giải mã và đổi về 22,050 Hz mono…');
  const mono = await decodeMono(bytes.buffer);
  if (mono.length < SAMPLE_RATE) throw new Error('bài quá ngắn (dưới 1 giây)');
  // Tempo and first beat from the library, then a grid of Beat marks
  say('convertMsg', 'Đang tìm nhịp với web-audio-beat-detector…');
  const t = await detectTempo(mono);
  const marks = beatGrid(t.tempo, t.offset, mono.length);
  // Accents for the Meter estimate; the closing mark lies past the music
  say('convertMsg', 'Đang đo độ nhấn ở mỗi nhịp…');
  const accents = await bassAccents(mono, marks);
  const auto = estimateMeter(accents.subarray(0, marks.length - 1));
  return { name, sampleRate: SAMPLE_RATE, pcm: toS16(mono), marks, tempo: t.tempo, auto, meter: auto.meter, firstDownbeat: auto.firstDownbeat, choice: 'auto' };
}

/**
 * Loads a saved Spectrumz file; its Meter becomes the user's choice.
 * @param {Uint8Array} bytes Spectrumz file
 * @param {string} name file name
 * @returns {Promise<object>} Song
 */
async function fromSpz(bytes, name) {
  const s = parseSpz(bytes);
  if (s.sampleRate !== SAMPLE_RATE) throw new Error(`file ghi ${s.sampleRate} Hz, Board phát ${SAMPLE_RATE} Hz`);
  // Accents again from the PCM, so "Tự động" still works on a saved file
  const mono = Float32Array.from(s.pcm, (v) => v / 32768);
  const accents = await bassAccents(mono, s.marks);
  const auto = estimateMeter(accents.subarray(0, Math.max(0, s.marks.length - 1)));
  return { ...s, name, tempo: tempoOfMarks(s.marks, s.sampleRate), auto, choice: String(s.meter) };
}

/**
 * Makes a Song current and refreshes everything that shows it.
 * @param {object} song Song
 */
function setSong(song) {
  song.tag = songTag(song.name);
  app.song = song;
  app.spz = null;
  $('song').hidden = false;
  $('songName').textContent = $('songName').title = song.name;
  $('songTag').textContent = song.tag;
  $('songTag').hidden = false;
  $('meter').value = song.choice;
  resetCheck(song);
  showMeter();
  updatePlayButtons();
}

/** @returns {Uint8Array} the Spectrumz file of the current Song, rebuilt only after a change */
function currentSpz() {
  app.spz ??= buildSpz(app.song);
  return app.spz;
}

/** Shows Meter, Downbeat and the facts line after any change to them. */
function showMeter() {
  const s = app.song;
  const dur = s.pcm.length / s.sampleRate;
  const bytes = HEADER_BYTES + 4 * s.marks.length + 2 * s.pcm.length; // header, marks, PCM
  $('facts').textContent = `${clock(dur)} · ${s.tempo.toFixed(1)} BPM · ${num(s.marks.length - 1)} Beat mark · ${size(bytes)}`;
  $('dbVal').textContent = s.meter ? `${s.firstDownbeat + 1}/${s.meter}` : '–';
  const auto = s.auto.meter ? `ước lượng: ${METER_LABEL[s.auto.meter] ?? s.auto.meter}, Downbeat ${s.auto.firstDownbeat + 1}` : 'ước lượng: không rõ Meter';
  // 6/8 and 12/8 are counted the way they are danced: fast 6/8 in two, 12/8 in four
  $('meterHint').textContent = `${s.choice === 'auto' ? auto : `${auto} (đang chọn tay)`} · 6/8 nhanh đếm 2, 12/8 đếm 4`;
  $('danceName').textContent = `Dance: ${danceName(s.meter)}${s.meter ? '' : ' (không nhấn Downbeat)'}`;
  drawWaveBase();
}

/** Applies the Meter select: "auto" takes the estimate, a number overrides it. */
function onMeterChange() {
  const s = app.song, c = $('meter').value;
  s.choice = c;
  // Auto copies the estimate; a manual Meter keeps the Downbeat inside the bar
  if (c === 'auto') { s.meter = s.auto.meter; s.firstDownbeat = s.auto.firstDownbeat; }
  else { s.meter = Number(c); s.firstDownbeat = s.meter ? s.firstDownbeat % s.meter : 0; }
  app.spz = null;
  showMeter();
  updatePlayButtons();
}

/**
 * Moves the first Downbeat by one beat; this makes the Meter a manual choice.
 * @param {number} d -1 or +1
 */
function shiftDownbeat(d) {
  const s = app.song;
  if (!s.meter) return;
  s.firstDownbeat = (s.firstDownbeat + d + s.meter) % s.meter;
  s.choice = String(s.meter);
  $('meter').value = s.choice;
  app.spz = null;
  showMeter();
  updatePlayButtons();
}

/* ------------------------------------------------------------ waveform */

/** Draws the static layer: waveform peaks, Beat marks, Downbeats. */
function drawWaveBase() {
  const s = app.song, cv = $('wave');
  if (!s) return;
  const dpr = window.devicePixelRatio || 1;
  // The CSS box sets the size: fixed 120 px when the page scrolls, the spare card height in the one-screen layout
  const w = Math.max(1, Math.round(cv.clientWidth * dpr)), h = Math.max(1, Math.round((cv.clientHeight || 120) * dpr));
  cv.width = w;
  cv.height = h;
  const base = (app.waveBase ??= document.createElement('canvas'));
  base.width = w;
  base.height = h;
  const g = base.getContext('2d');
  g.clearRect(0, 0, w, h);
  // Beat marks first, so the waveform sits on top; Downbeats taller and in Holly
  const total = s.pcm.length;
  const ash = theme('ash'), holly = theme('holly');
  for (let i = 0; i < s.marks.length; i++) {
    if (s.marks[i] >= total) break;
    const x = Math.round((s.marks[i] / total) * w) + 0.5;
    const down = s.meter && (i - s.firstDownbeat) % s.meter === 0 && i >= s.firstDownbeat;
    g.fillStyle = down ? holly : ash;
    g.fillRect(x, down ? 0 : h * 0.15, 1 * dpr, down ? h : h * 0.7);
  }
  // Peaks: min and max of each pixel column
  const step = total / w, mid = h / 2;
  g.fillStyle = theme('sand');
  for (let x = 0; x < w; x++) {
    let lo = 0, hi = 0;
    const a = Math.floor(x * step), b = Math.min(total, Math.floor((x + 1) * step));
    for (let i = a; i < b; i += 4) { const v = s.pcm[i]; if (v < lo) lo = v; else if (v > hi) hi = v; }
    g.fillRect(x, mid - (hi / 32768) * mid * 0.9, 1, Math.max(1, ((hi - lo) / 32768) * mid * 0.9));
  }
  app.lastDraw = '';
}

/**
 * Redraws the waveform with the Play position and the send position on top.
 * @param {number | null} pos Play position in samples
 * @param {number} sentSamples PCM samples sent so far
 */
function drawWave(pos, sentSamples) {
  const s = app.song, cv = $('wave');
  if (!s || !app.waveBase) return;
  // Skip when nothing moved by a pixel
  const w = cv.width, h = cv.height, total = s.pcm.length;
  const px = (n) => Math.round((n / total) * w);
  const at = pos == null ? -1 : px(pos), sent = px(sentSamples);
  const key = `${at}:${sent}:${w}`;
  if (key === app.lastDraw) return;
  app.lastDraw = key;
  const g = cv.getContext('2d');
  g.clearRect(0, 0, w, h);
  g.drawImage(app.waveBase, 0, 0);
  // The gap between the two lines is the Playout buffer (ADR 0003)
  if (sentSamples > 0) {
    const from = pos == null ? 0 : at;
    g.fillStyle = theme('stone');
    g.globalAlpha = 0.25;
    g.fillRect(from, 0, sent - from, h);
    g.globalAlpha = 1;
    g.fillRect(sent, 0, 1.5, h);
  }
  if (pos != null) {
    g.fillStyle = theme('snow');
    g.fillRect(at - 1, 0, 2.5, h);
  }
}

/* ------------------------------------------------------------ Connect */

/**
 * Connect: opens a transport, runs the handshake, shows what the Board said.
 * @param {'board' | 'mock'} kind real Board over Web Serial, or the Board ảo
 */
async function connect(kind) {
  // The live Link's own button does nothing; the other one switches Links
  if (app.session && linkKind() === kind) return;
  $('connectBoard').disabled = $('connectMock').disabled = true;
  let transport = null;
  try {
    // Open the new pipe first: a closed picker or a silent Board leaves the live Link, and its
    // song, alone. A granted ST port opens without the picker.
    if (kind === 'board') {
      const granted = (await navigator.serial.getPorts()).filter((p) => p.getInfo().usbVendorId === 0x0483);
      say('linkMsg', 'Đang mở cổng COM ảo của ST-LINK…');
      transport = await SerialTransport.open(granted.length === 1 ? granted[0] : undefined);
    } else {
      transport = new MockTransport(new MockBoard(await WorkletDac.create(MOCK_CAP)));
    }
    // Handshake, then hook the reports to the UI
    const session = new LinkSession(transport);
    session.onLog = (t) => log(t, 'board');
    session.onStatus = trackStall;
    session.onClose = () => { if (app.session === session) lostLink('Link đã đóng.'); };
    session.onLost = () => { if (app.session === session) lostLink('Mất kết nối Board: 3 s không nhận được HELLO_ACK hay STATUS.'); };
    say('linkMsg', `Đang bắt tay với ${transport.label}…`);
    const info = await session.hello();
    // The new Link answers: only now let the old one go, then adopt the new
    await disconnect(true);
    app.session = session;
    // RESET or USB cable pull on the Virtual Board panel
    const b = session.board;
    if (b) {
      b.onReset = () => { if (app.session?.board === b) boardRestarted('Board ảo vừa RESET: bài đang phát và độ nghiêng bị xoá.'); };
      b.onPlugChange = (plugged) => {
        if (app.session?.board !== b) return;
        if (!plugged) {
          app.play?.abort();
          app.scene.go(SCENE.BEGIN, performance.now());
          say('linkMsg', 'Đã rút cáp USB Board ảo: mất nguồn (Begin).', 'err');
          log('Rút cáp USB Board ảo', 'err');
        } else {
          boardRestarted('Đã cắm cáp USB Board ảo: khởi động vào Begin rồi nối lại Ready.');
        }
      };
    }
    showBoardInfo(info);
    log(`Connect ${transport.label} · firmware v${info.version} · Playout buffer ${size(info.bufferBytes)}`, 'start');
    if (info.sampleRate !== SAMPLE_RATE) say('linkMsg', `Board báo ${info.sampleRate} Hz, App gửi ${SAMPLE_RATE} Hz: nhạc sẽ sai tốc độ.`, 'err');
    else say('linkMsg', `Đã Connect: ${transport.label}.`, 'ok');
    showLink();
  } catch (e) {
    // The user closing the picker is not an error worth red text
    const cancelled = e.name === 'NotFoundError';
    // A Board that opens but stays silent runs a program without the Link (firmware not yet flashed)
    const silent = e.code === 'NO_HELLO_ACK' && kind === 'board';
    const kept = app.session ? ' Link đang dùng vẫn giữ nguyên.' : '';
    const why = cancelled ? 'Chưa chọn cổng nào.'
      : silent ? 'Board đã cắm và mở được cổng, nhưng không trả lời HELLO: chương trình đang chạy trên Board chưa hỗ trợ Link Spectrumz.'
      : `Không Connect được: ${e.message}.`;
    say('linkMsg', why + kept, cancelled ? '' : 'err');
    if (!cancelled) log(`Connect lỗi: ${e.message}`, 'err');
    await transport?.close();
  } finally {
    $('connectBoard').disabled = !SerialTransport.supported();
    $('connectMock').disabled = false;
    updatePlayButtons();
  }
}

/**
 * Shows which Link is live: its button turns Holly with "Ngắt Link" fused to it. With no
 * Link, "Kết nối Board" is the call to action, so at most one Link button is Holly.
 */
function showLink() {
  const kind = linkKind();
  for (const [k, seg] of [['board', $('segBoard')], ['mock', $('segMock')]]) {
    const live = k === kind;
    seg.classList.toggle('live', live);
    seg.querySelector('.cut').hidden = !live;
    seg.firstElementChild.setAttribute('aria-pressed', String(live));
  }
  $('connectBoard').classList.toggle('primary', kind === null);
  // Tilt and USER act only on the Board ảo; a real Board keeps cable plugged and mirrors live state
  app.panel?.setBoard(app.session?.board ?? null, kind ?? 'idle');
  const pill = $('modePill');
  pill.textContent = kind === 'board' ? 'Board cứng' : kind === 'mock' ? 'Board ảo' : 'Chờ kết nối';
  pill.classList.toggle('live', kind !== null);
  // A live Link is Ready (HELLO_ACK); none is Begin
  app.scene.go(kind ? SCENE.READY : SCENE.BEGIN, performance.now());
}

/**
 * Lists the HELLO_ACK fields; the Link's name is already in the status line above.
 * @param {{version: number, bufferBytes: number, sampleRate: number}} info HELLO_ACK
 */
function showBoardInfo(info) {
  const dl = $('boardInfo');
  const rows = [
    ['Firmware', `v${info.version}`],
    ['Playout buffer', `${size(info.bufferBytes)} · ${(info.bufferBytes / 2 / info.sampleRate).toFixed(2)} s`],
    ['Tần số mẫu', `${num(info.sampleRate)} Hz`],
  ];
  // One <div> per pair, so a pair wraps to the next line whole
  dl.replaceChildren(...rows.map(([k, v]) => {
    const pair = document.createElement('div'), dt = document.createElement('dt'), dd = document.createElement('dd');
    dt.textContent = k;
    dd.textContent = v;
    pair.append(dt, dd);
    return pair;
  }));
  dl.hidden = false;
}

/**
 * Drops the page's references to the Link and stops Play.
 * @returns {LinkSession | null} the session that was live, if any
 */
function detachLink() {
  const s = app.session;
  app.session = null;
  app.play?.abort();
  return s;
}

/** Clears the Link's view: kit panel, board facts and Play stats. */
function clearLinkView() {
  showLink();
  $('boardInfo').hidden = true;
  for (const id of ['stState', 'stPos', 'stBuf', 'stCredit', 'stSent', 'stUnder', 'stCrc']) $(id).textContent = '–';
  $('stBufBar').style.width = '0%';
}

/**
 * Closes the Link, if any.
 * @param {boolean} [quiet] leave the status line alone
 */
async function disconnect(quiet = false) {
  const s = detachLink();
  if (s) {
    // Leave the Board idle before letting go of the cable
    try { await s.stop(); } catch { /* already gone */ }
    await s.close();
    log('Link closed.', 'done');
  }
  clearLinkView();
  if (!quiet) say('linkMsg', 'Đã ngắt Link.');
  updatePlayButtons();
}

/**
 * The Link died under us (cable pulled, port closed).
 * @param {string} why message for the user
 */
function lostLink(why) {
  const s = detachLink();
  // Release the port too, or the next Connect finds it still open
  s?.close().catch(() => {});
  clearLinkView();
  say('linkMsg', why, 'err');
  log(why, 'err');
  updatePlayButtons();
}

/* ------------------------------------------------------------ Play */

/** Enables Play and Stop to match the Song, the Link and the running Play. */
function updatePlayButtons() {
  $('playBtn').disabled = !(app.song && app.session) || !!app.play;
  $('stopBtn').disabled = !app.play;
  // The Board dances the Meter and Downbeat it got in START, so both wait for the next Play
  const playing = !!app.play;
  $('meter').disabled = playing;
  $('dbPrev').disabled = $('dbNext').disabled = playing || !app.song?.meter;
  $('meter').title = playing ? 'Đổi được sau khi dừng: Board đang nhảy theo Meter đã gửi.' : '';
}

/**
 * The Board restarted under a live Link (RESET, power): drop the Play, show Begin, and say HELLO
 * at once so it comes back to Ready. A Board that stays silent is caught by liveness.
 * @param {string} why message for the Play card and the log
 */
async function boardRestarted(why) {
  const session = app.session;
  if (!session || app.rebooting) return;
  app.rebooting = true;
  app.play?.abort();
  app.scene.go(SCENE.BEGIN, performance.now());
  say('playMsg', why, 'err');
  log(why, 'err');
  try {
    await session.rehello();
    // Back to Ready only if this Link still stands and no new Play took the screen
    if (app.session === session && !app.play) app.scene.go(SCENE.READY, performance.now());
  } catch { /* no HELLO_ACK: liveness reports the Link lost */ }
  finally { app.rebooting = false; }
}

/** Play: streams the current Spectrumz file and waits until the Board is done. */
async function play() {
  const s = app.song, session = app.session;
  const ac = new AbortController();
  app.play = ac;
  // The LCD copy follows the Beat map and the Song tag the Board received with this Play
  app.map = { marks: s.marks, sampleRate: s.sampleRate, meter: s.meter, firstDownbeat: s.firstDownbeat, tag: s.tag };
  app.locator = new BeatLocator(app.map);
  resetStall();
  // Nạp: the Board enters the Hole at START
  app.scene.go(SCENE.HOLE, performance.now());
  updatePlayButtons();
  say('playMsg', `Đang gửi bài [${s.tag}] tới Board…`);
  app.playMsgLoading = true;
  // The Play phase opens with a banner and its finish line says how long it took. The CRC count
  // runs for the whole Link, so this Play's share starts from here.
  const t0 = performance.now(), crc0 = session.crcErrors;
  log(`Play ${s.name} [${s.tag}] · Meter ${s.meter || 'không rõ'} · ${num(s.marks.length)} Beat mark`, 'start');
  let finishedNormally = false;
  try {
    const fin = await session.play(currentSpz(), ac.signal, { tag: s.tag });
    // A Board that never says done is missing samples: a PCM frame died on the Link
    if (fin.state === STATE.DONE) {
      finishedNormally = true;
      say('playMsg', `Xong bài [${s.tag}] · ${fin.underruns} Underrun · Dam Dam nghỉ rồi quay lại Ready.`, fin.underruns ? 'err' : 'ok');
    } else {
      const why = 'Đã gửi hết PCM nhưng Board không báo xong: có thể một frame PCM bị mất trên Link.';
      say('playMsg', why, 'err');
      log(why, 'err');
    }
    // Finished or Failed, the counts that matter, and the time, as CubeIDE ends a build
    const state = finishedNormally ? '' : `, Board ở trạng thái ${STATE_VI[fin.state] ?? fin.state}`;
    log(`Play ${finishedNormally ? 'Finished' : 'Failed'}. ${fin.underruns} Underrun, ${session.crcErrors - crc0} lỗi CRC${state}. (took ${took(performance.now() - t0)})`, 'done');
  } catch (e) {
    const stopped = e.name === 'AbortError';
    // A real kit restarted mid-Play: it reported IDLE without our STOP
    if (e.code === 'BOARD_RESTART') boardRestarted('Board vừa khởi động lại giữa bài (RESET hoặc mất điện): bài đã dừng.');
    // boardRestarted already said why it aborted this Play
    else if (!app.rebooting) {
      say('playMsg', stopped ? 'Đã dừng.' : `Play lỗi: ${e.message}`, stopped ? '' : 'err');
      if (!stopped) log(`Play lỗi: ${e.message}`, 'err');
    }
    // A stopped or broken Play still closes its phase
    log(`Play ${stopped ? 'Stopped' : 'Failed'}. (took ${took(performance.now() - t0)})`, 'done');
  } finally {
    app.play = null;
    resetStall();
    // Done: walk through Outro (sleep -> loading -> Ready); STOP: straight back to Ready
    const linked = app.session && !app.rebooting;
    app.scene.go(!linked ? SCENE.BEGIN : finishedNormally ? SCENE.OUTRO : SCENE.READY, performance.now());
    updatePlayButtons();
  }
}

/** Stop: cancels the stream and tells the Board to go idle. */
async function stop() {
  app.play?.abort();
  try { await app.session?.stop(); } catch (e) { log(`STOP lỗi: ${e.message}`, 'err'); }
}

/* ------------------------------------------------------------ live view */

/** A song that runs: clears the stall clock and the pause note. */
function resetStall() {
  app.stall = createStall();
  app.stalled = 0;
  app.stallPos = -1;
  app.stallAt = 0;
  app.pausedMsg = false;
}

/**
 * Per STATUS: the song stands still when the Board paused it, or when the Play position did not
 * move since the last STATUS although the song plays. stall_step turns that into the glare the
 * kit shows after STALL_MS, give or take one STATUS period.
 * @param {{state: number, playPos: number}} st the STATUS just received
 */
function trackStall(st) {
  const now = performance.now();
  const dt = app.stallAt ? Math.round(now - app.stallAt) : 0;
  app.stallAt = now;
  const still = !!app.play && songStill(st, app.stallPos);
  app.stallPos = st.playPos;
  app.stalled = stallStep(app.stall, still, dt);
}

/**
 * Per animation frame: stats, the waveform cursors, and the LCD copy.
 * @param {number} now rAF timestamp, ms
 */
function frame(now) {
  requestAnimationFrame(frame);
  const session = app.session, st = session?.status;
  const rate = session?.info?.sampleRate || SAMPLE_RATE, cap = session?.info?.bufferBytes || 1;
  // Play position counts once the Board sounds this song; a pause holds it where it stands
  const playState = app.play ? st?.state : null;
  const paused = playState === STATE.PAUSED;
  const live = paused || playState === STATE.PLAYING;
  // Loading: the Playout buffer fills first, then the rest of the 3 s after START runs out
  if (app.playMsgLoading && playState === STATE.LOADING) {
    const ready = st.buffered >= cap || session.sent >= app.song.pcm.length * 2;
    const pct = Math.min(99, Math.floor((100 * st.buffered) / cap));
    say('playMsg', ready ? `Bài [${app.map.tag}] đã nạp đủ đệm, chờ mở màn.` : `Đang nạp bài [${app.map.tag}] vào đệm: ${pct}%.`);
  }
  if (live && app.playMsgLoading) { app.playMsgLoading = false; say('playMsg', 'Board đang phát; mèo nhảy theo Play position Board báo về.'); }
  // The Board starts and ends a pause (USER on the kit); the App only reports it, and Dừng still works
  if (paused !== app.pausedMsg) {
    app.pausedMsg = paused;
    const note = paused ? 'Board tạm dừng: bấm USER trên Board để phát tiếp, hoặc Dừng để bỏ bài.' : 'Board phát tiếp; mèo nhảy theo Play position Board báo về.';
    say('playMsg', note);
    // The log keeps the whole sentence, which the one-line status row may cut
    log(note);
  }
  const pos = live ? st.playPos : null;
  const p = pos != null && app.locator ? app.locator.locate(pos) : null;
  // The Hole releases into Dance at max(START + 3 s, state playing); its arc follows the last STATUS
  app.scene.release(live, now);
  const arcQ16 = sceneRingQ16(Math.floor(now - app.scene.since), st?.buffered ?? 0, session?.info?.bufferBytes ?? 0);
  // app.map, not app.song: the user may pick another song while the outro still runs
  const meter = app.play || app.scene.scene === SCENE.OUTRO ? app.map.meter : app.song?.meter ?? 4;
  // Tilt exists only on the Board ảo (null outside Dance); the stall comes from STATUS, so a
  // real Board's mirror glares too
  const tilt = app.session?.board?.showIn?.() ?? null;
  const input = { lean: tilt?.lean ?? 0, panic: !!tilt?.panic, stall: app.stalled };
  app.lcd.draw(app.scene, now, { p, meter, arcQ16, input, tag: app.map?.tag });
  app.panel?.setLive({ sounding: live && !paused });
  const stepKey = app.scene.step(now);
  for (const li of $('sceneSteps').children) li.classList.toggle('on', li.dataset.s === stepKey);
  drawWave(pos, app.play && session ? session.sent / 2 : 0);
  // Stats from the last STATUS
  if (!st || !session) return;
  $('stState').textContent = STATE_VI[st.state] ?? st.state;
  $('stPos').textContent = `${clock(st.playPos / rate)} · ${num(st.playPos)}`;
  $('stBuf').textContent = `${size(st.buffered)} · ${(st.buffered / 2 / rate).toFixed(2)} s`;
  $('stBufBar').style.width = `${Math.min(100, (100 * st.buffered) / cap)}%`;
  $('stCredit').textContent = num(st.credit);
  $('stSent').textContent = num(session.sent);
  $('stUnder').textContent = String(st.underruns);
  $('stCrc').textContent = String(session.crcErrors);
}

/* ------------------------------------------------------------ beat check */

/**
 * Clears the check for a new Song. A level 1 sample is scored at once against its truth.
 * @param {object} song Song
 */
async function resetCheck(song) {
  $('refFile').disabled = false;
  $('refFile').value = '';
  $('checkHint').textContent = 'mỗi dòng một mốc, theo giây hoặc chỉ số mẫu';
  $('checkOut').replaceChildren();
  for (const url of truthUrls(song.name)) {
    // Offline or not there: try the next place, else the picker still works
    const text = await fetch(url).then((r) => (r.ok ? r.text() : null)).catch(() => null);
    if (text === null) continue;
    // Too late if another Song was loaded or a file was picked meanwhile
    if (app.song !== song || $('refFile').value) return;
    showCheck(text, song, `Đáp án ${url.split('/').pop()} (tìm theo tên file): `);
    $('checkBox').open = true;
    return;
  }
}

/**
 * Scores a Song's Beat map against a reference, or says why the file cannot be one.
 * @param {string} text reference file contents
 * @param {object} song Song
 * @param {string} [source] where the reference came from, when the user did not pick it
 */
function showCheck(text, song, source = '') {
  const refused = refuseReference(text, song.marks, song.sampleRate);
  if (refused) {
    const why = document.createElement('p');
    why.className = 'msg err';
    why.textContent = refused;
    $('checkOut').replaceChildren(why);
    return;
  }
  const ref = parseBeats(text, song.sampleRate);
  // Only marks inside the music count; the closing mark is bookkeeping
  const est = Array.from(song.marks).filter((m) => m < song.pcm.length).map((m) => m / song.sampleRate);
  const r = fMeasure(est, ref.times);
  const pass = r.f >= F_TARGET;
  const badge = document.createElement('span');
  badge.className = `verdict ${pass ? 'pass' : 'fail'}`;
  badge.textContent = `F = ${r.f.toFixed(3)} · ${pass ? 'đạt' : 'chưa đạt'}`;
  const txt = document.createElement('span');
  txt.textContent = `${source}precision ${r.precision.toFixed(3)}, recall ${r.recall.toFixed(3)}; ${r.hits} khớp trên ${est.length} Beat mark và ${ref.times.length} nhịp đáp án (đọc theo ${ref.unit}), cửa sổ ±${TOLERANCE_S * 1000} ms.`;
  // A short window shows one line of it; the whole text stays on hover
  txt.title = txt.textContent;
  $('checkOut').replaceChildren(badge, txt);
}

/* ------------------------------------------------------------ wiring */

/** Hooks every control, loads the art, and starts the frame loop. */
function init() {
  // Chrome reports plugging only for ports already granted, so a first-time user needs the picker
  if (SerialTransport.supported()) say('linkMsg', 'Lần đầu: bấm Kết nối Board, rồi chọn “STM32 STLink” trong hộp chọn cổng của Chrome.');
  checkSupport();
  // Source file: picker and drag and drop
  $('file').addEventListener('change', (e) => e.target.files[0] && loadFile(e.target.files[0]));
  // One button per built-in song: its Meter, then its Dance in a span style.css hides once a song is loaded
  $('builtin').append(...BUILT_IN.map((spec) => {
    const [label, dance] = spec.name.replace(/^Nhịp /, '').split(' · ');
    const b = Object.assign(document.createElement('button'), { type: 'button', textContent: label, title: spec.name });
    b.append(Object.assign(document.createElement('span'), { textContent: ` · ${dance}` }));
    b.addEventListener('click', () => loadBuiltIn(spec));
    return b;
  }));
  const drop = $('drop');
  drop.addEventListener('dragover', (e) => { e.preventDefault(); drop.classList.add('over'); });
  drop.addEventListener('dragleave', () => drop.classList.remove('over'));
  drop.addEventListener('drop', (e) => {
    e.preventDefault();
    drop.classList.remove('over');
    if (e.dataTransfer.files[0]) loadFile(e.dataTransfer.files[0]);
  });
  // Meter, Downbeat and the exports
  $('meter').addEventListener('change', onMeterChange);
  $('dbPrev').addEventListener('click', () => shiftDownbeat(-1));
  $('dbNext').addEventListener('click', () => shiftDownbeat(1));
  $('dlSpz').addEventListener('click', () => download(currentSpz(), `${stem(app.song.name)}.spz`, 'application/octet-stream'));
  $('dlSim').addEventListener('click', () => {
    const s = app.song;
    download(toWav(s.pcm, s.sampleRate), `${stem(s.name)}.wav`, 'audio/wav');
    // The same Beat map the Board gets, closing mark included
    download(beatsText(s.marks), `${stem(s.name)}.beats.txt`, 'text/plain');
  });
  // Link and Play
  $('connectBoard').addEventListener('click', () => connect('board'));
  $('connectMock').addEventListener('click', () => connect('mock'));
  document.querySelectorAll('.seg .cut').forEach((b) => b.addEventListener('click', () => disconnect()));
  $('playBtn').addEventListener('click', play);
  $('stopBtn').addEventListener('click', stop);
  $('refFile').addEventListener('change', async (e) => {
    const file = e.target.files[0];
    if (!file) return;
    const song = app.song;
    showCheck(await file.text(), song);
  });
  // Cable events for ports this page was granted
  if (SerialTransport.supported()) {
    navigator.serial.addEventListener('disconnect', (e) => { if (e.target === app.session?.port) lostLink('Board đã rút cáp: Link mất.'); });
    navigator.serial.addEventListener('connect', () => { if (!app.session) say('linkMsg', 'Một Board vừa cắm vào: bấm Kết nối Board.'); });
  }
  // Redraw the waveform whenever its box changes: window resize, or the one-screen layout handing it more height
  new ResizeObserver(() => drawWaveBase()).observe($('wave'));
  // The cat comes from Src/art/damdam.h, the same file the firmware compiles
  loadArt()
    .then((art) => app.lcd.setArt(art))
    .catch((e) => { $('lcdCap').textContent = `Không tải được hình Dam Dam (${e.message}).`; });
  // The Virtual Board takes over #kit once kit-panel.js exists; until then the plain bezel stays.
  // A Board ảo or real Board connected before the import lands is handed over at mount.
  import('./kit-panel.js')
    .then(({ mountKitPanel }) => {
      const board = app.session?.board ?? null, kind = linkKind();
      app.panel = mountKitPanel($('kit'), board, { onPlug: () => connect('mock') });
      app.panel.setBoard(board, kind ?? 'idle');
    })
    .catch((e) => console.info(`Virtual Board chưa có, giữ khung LCD tạm (${e.message})`));
  requestAnimationFrame(frame);
}

init();
