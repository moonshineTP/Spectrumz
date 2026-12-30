/**
 * @file main.js
 * @brief The App's page: wires Convert, Connect, Play and the beat check to the DOM.
 *
 * Every domain rule lives in the other modules; this file only holds UI state, turns
 * events into calls, and draws what the Board reports.
 */

import { decodeMono, toS16, detectTempo, beatGrid, bassAccents, tempoOfMarks } from './convert.js';
import { refuseReference, truthUrls } from './check.js';
import { estimateMeter } from './meter.js';
import { SAMPLE_RATE, buildSpz, parseSpz, toWav, beatsText } from './spz.js';
import { STATE } from './link.js';
import { SerialTransport, MockTransport } from './transport.js';
import { MockBoard, WorkletDac, MOCK_CAP } from './board-mock.js';
import { LinkSession } from './session.js';
import { BeatLocator } from './beat.js';
import { loadArt, danceName, METER_LABEL } from './show.js';
import { SCENE, sceneRingQ16 } from './scene.js';
import { LcdMirror, SceneClock } from './lcd.js';
import { parseBeats, fMeasure, F_TARGET, TOLERANCE_S } from './check.js';

const $ = (id) => document.getElementById(id);
const STATE_VI = ['chờ', 'nạp đệm', 'đang phát', 'xong'];

/** UI state: one Song, at most one Link, at most one Play. */
const app = {
  song: null,        // {name, sampleRate, pcm, marks, meter, firstDownbeat, tempo, auto, peaks}
  spz: null,         // cached file bytes; null when Meter or Downbeat changed
  session: null,     // LinkSession
  serialPort: null,  // the SerialPort in use, for disconnect events
  kind: null,        // 'board' or 'mock' while a Link is live
  play: null,        // AbortController of the running Play
  map: null,         // Beat map the Board got with this Play
  locator: null,     // BeatLocator over app.map
  lcd: new LcdMirror($('lcd')),
  scene: new SceneClock(performance.now()), // the Board's scene, mirrored 1:1 (docs/scenes.md)
  waveBase: null,    // offscreen canvas: waveform and Beat marks
  lastDraw: '',
};

/* ------------------------------------------------------------ small helpers */

/**
 * Shows a status line under a step.
 * @param {string} id element id
 * @param {string} text message
 * @param {'' | 'ok' | 'err'} [kind] colour
 */
function say(id, text, kind = '') {
  const el = $(id);
  el.textContent = text;
  el.className = `msg ${kind}`;
}

/**
 * Adds one line to the Link log.
 * @param {string} text line
 * @param {'' | 'board' | 'err'} [kind] who said it
 */
function log(text, kind = '') {
  const li = document.createElement('li');
  li.className = kind;
  li.textContent = `${new Date().toLocaleTimeString('vi-VN', { hour12: false })}  ${text}`;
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
  app.song = song;
  app.spz = null;
  $('song').hidden = false;
  $('songName').textContent = song.name;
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
  const bytes = 24 + 4 * s.marks.length + 2 * s.pcm.length; // header, marks, PCM
  $('facts').textContent = `${clock(dur)} · ${s.tempo.toFixed(1)} BPM · ${num(s.marks.length - 1)} Beat mark · ${size(bytes)}`;
  // Downbeat shifting only means something with a known Meter
  $('dbVal').textContent = s.meter ? `${s.firstDownbeat + 1}/${s.meter}` : '–';
  $('dbPrev').disabled = $('dbNext').disabled = !s.meter || !!app.play;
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
  const key = `${pos == null ? -1 : px(pos)}:${px(sentSamples)}:${w}`;
  if (key === app.lastDraw) return;
  app.lastDraw = key;
  const g = cv.getContext('2d');
  g.clearRect(0, 0, w, h);
  g.drawImage(app.waveBase, 0, 0);
  // The gap between the two lines is the Playout buffer (ADR 0003)
  if (sentSamples > 0) {
    g.fillStyle = theme('stone');
    g.globalAlpha = 0.25;
    g.fillRect(pos == null ? 0 : px(pos), 0, px(sentSamples) - (pos == null ? 0 : px(pos)), h);
    g.globalAlpha = 1;
    g.fillRect(px(sentSamples), 0, 1.5, h);
  }
  if (pos != null) {
    g.fillStyle = theme('snow');
    g.fillRect(px(pos) - 1, 0, 2.5, h);
  }
}

/* ------------------------------------------------------------ Connect */

/**
 * Connect: opens a transport, runs the handshake, shows what the Board said.
 * @param {'board' | 'mock'} kind real Board over Web Serial, or the Board ảo
 */
async function connect(kind) {
  // The live Link's own button does nothing; the other one switches Links
  if (app.session && app.kind === kind) return;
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
    session.onClose = () => { if (app.session === session) lostLink('Link đã đóng.'); };
    session.onLost = () => { if (app.session === session) lostLink('Mất kết nối Board: 3 s không nhận được HELLO_ACK hay STATUS.'); };
    say('linkMsg', `Đang bắt tay với ${transport.label}…`);
    const info = await session.hello();
    // The new Link answers: only now let the old one go, then adopt the new
    await disconnect(true);
    app.session = session;
    app.serialPort = transport.port ?? null;
    showBoardInfo(info);
    log(`Connect: ${transport.label}, firmware v${info.version}, Playout buffer ${size(info.bufferBytes)}`);
    if (info.sampleRate !== SAMPLE_RATE) say('linkMsg', `Board báo ${info.sampleRate} Hz, App gửi ${SAMPLE_RATE} Hz: nhạc sẽ sai tốc độ.`, 'err');
    else say('linkMsg', `Đã Connect: ${transport.label}.`, 'ok');
    showLink(kind);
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
 * @param {'board' | 'mock' | null} kind live Link, or null
 */
function showLink(kind) {
  app.kind = kind;
  for (const [k, seg] of [['board', $('segBoard')], ['mock', $('segMock')]]) {
    const live = k === kind;
    seg.classList.toggle('live', live);
    seg.querySelector('.cut').hidden = !live;
    seg.firstElementChild.setAttribute('aria-pressed', String(live));
  }
  $('connectBoard').classList.toggle('primary', kind === null);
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
 * Closes the Link, if any.
 * @param {boolean} [quiet] leave the status line alone
 */
async function disconnect(quiet = false) {
  const s = app.session;
  app.session = null;
  app.serialPort = null;
  app.play?.abort();
  if (s) {
    // Leave the Board idle before letting go of the cable
    try { await s.stop(); } catch { /* already gone */ }
    await s.close();
    log('Đã ngắt Link.');
  }
  showLink(null);
  $('boardInfo').hidden = true;
  resetStats();
  if (!quiet) say('linkMsg', 'Đã ngắt Link.');
  updatePlayButtons();
}

/**
 * The Link died under us (cable pulled, port closed).
 * @param {string} why message for the user
 */
function lostLink(why) {
  const s = app.session;
  app.session = null;
  app.serialPort = null;
  app.play?.abort();
  // Release the port too, or the next Connect finds it still open
  s?.close().catch(() => {});
  showLink(null);
  $('boardInfo').hidden = true;
  resetStats();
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

/** Clears the Play stats, so a closed Link leaves nothing stale on screen. */
function resetStats() {
  for (const id of ['stState', 'stPos', 'stBuf', 'stCredit', 'stSent', 'stUnder', 'stCrc']) $(id).textContent = '–';
  $('stBufBar').style.width = '0%';
}

/** Play: streams the current Spectrumz file and waits until the Board is done. */
async function play() {
  const s = app.song, session = app.session;
  const ac = new AbortController();
  app.play = ac;
  // The LCD copy follows the Beat map the Board received with this Play
  app.map = { marks: s.marks, sampleRate: s.sampleRate, meter: s.meter, firstDownbeat: s.firstDownbeat };
  app.locator = new BeatLocator(app.map);
  // Nạp: the Board enters the Hole at START
  app.scene.go(SCENE.HOLE, performance.now());
  updatePlayButtons();
  say('playMsg', 'Đang gửi START và Beat map, rồi nạp Playout buffer…');
  app.playMsgLoading = true;
  log(`Play: ${s.name}, Meter ${s.meter || 'không rõ'}, ${num(s.marks.length)} Beat mark`);
  try {
    const fin = await session.play(currentSpz(), ac.signal);
    // A Board that never says done is missing samples: a PCM frame died on the Link
    if (fin.state === STATE.DONE) say('playMsg', `Xong bài · ${fin.underruns} Underrun.`, fin.underruns ? 'err' : 'ok');
    else say('playMsg', 'Đã gửi hết PCM nhưng Board không báo xong: có thể một frame PCM bị mất trên Link.', 'err');
    log(`Play kết thúc ở trạng thái ${STATE_VI[fin.state] ?? fin.state}, ${fin.underruns} Underrun`);
  } catch (e) {
    const stopped = e.name === 'AbortError';
    say('playMsg', stopped ? 'Đã dừng.' : `Play lỗi: ${e.message}`, stopped ? '' : 'err');
    if (!stopped) log(`Play lỗi: ${e.message}`, 'err');
  } finally {
    app.play = null;
    // STOP or done: back to Ready while the Link lives
    app.scene.go(app.session ? SCENE.READY : SCENE.BEGIN, performance.now());
    updatePlayButtons();
  }
}

/** Stop: cancels the stream and tells the Board to go idle. */
async function stop() {
  app.play?.abort();
  try { await app.session?.stop(); } catch (e) { log(`STOP lỗi: ${e.message}`, 'err'); }
}

/* ------------------------------------------------------------ live view */

/**
 * Per animation frame: stats, the waveform cursors, and the LCD copy.
 * @param {number} now rAF timestamp, ms
 */
function frame(now) {
  requestAnimationFrame(frame);
  const session = app.session, st = session?.status;
  // Play position counts only while the Board is sounding this song
  const live = !!(app.play && st && st.state === STATE.PLAYING);
  if (live && app.playMsgLoading) { app.playMsgLoading = false; say('playMsg', 'Board đang phát; mèo nhảy theo Play position Board báo về.'); }
  const pos = live ? st.playPos : null;
  const p = pos != null && app.locator ? app.locator.locate(pos) : null;
  // The Hole releases into Dance at max(START + 3 s, state playing); its arc follows the last STATUS
  app.scene.release(live, now);
  const arcQ16 = sceneRingQ16(Math.floor(now - app.scene.since), st?.buffered ?? 0, session?.info?.bufferBytes ?? 0);
  app.lcd.draw(app.scene, now, { p, meter: app.play ? app.map.meter : app.song?.meter ?? 4, arcQ16 });
  drawWave(pos, app.play && session ? session.sent / 2 : 0);
  // Stats from the last STATUS
  if (!st || !session) return;
  const rate = session.info?.sampleRate || SAMPLE_RATE, cap = session.info?.bufferBytes || 1;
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

/**
 * Scores the current Beat map against the reference file the user picked.
 * @param {File} file reference
 */
async function checkBeats(file) {
  const s = app.song;
  showCheck(await file.text(), s);
}

/* ------------------------------------------------------------ wiring */

/** Hooks every control, loads the art, and starts the frame loop. */
function init() {
  // Chrome reports plugging only for ports already granted, so a first-time user needs the picker
  if (SerialTransport.supported()) say('linkMsg', 'Lần đầu: bấm Kết nối Board, rồi chọn “STM32 STLink” trong hộp chọn cổng của Chrome.');
  checkSupport();
  // Source file: picker and drag and drop
  $('file').addEventListener('change', (e) => e.target.files[0] && loadFile(e.target.files[0]));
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
  $('refFile').addEventListener('change', (e) => e.target.files[0] && checkBeats(e.target.files[0]));
  // Cable events for ports this page was granted
  if (SerialTransport.supported()) {
    navigator.serial.addEventListener('disconnect', (e) => { if (e.target === app.serialPort) lostLink('Board đã rút cáp: Link mất.'); });
    navigator.serial.addEventListener('connect', () => { if (!app.session) say('linkMsg', 'Một Board vừa cắm vào: bấm Kết nối Board.'); });
  }
  // Redraw the waveform whenever its box changes: window resize, or the one-screen layout handing it more height
  new ResizeObserver(() => drawWaveBase()).observe($('wave'));
  // The cat comes from Src/art/damdam.h, the same file the firmware compiles
  loadArt()
    .then((art) => app.lcd.setArt(art))
    .catch((e) => { $('lcdCap').textContent = `Không tải được hình Dam Dam (${e.message}).`; });
  requestAnimationFrame(frame);
}

init();
