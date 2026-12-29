/**
 * @file songtag.test.mjs
 * @brief The Song tag: which names share a word, what the LCD can draw, and its 4 bytes in START.
 *
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { SONG_WORDS, TAG_MAX, songTag, sanitizeTag } from '../js/songtag.js';
import { START_BYTES, startPayload, startTag } from '../js/link.js';
import { BUILT_IN } from '../js/metronome.js';

test('SONG_WORDS: 128 different words of 3 or 4 capitals', () => {
  assert.equal(SONG_WORDS.length, 128);
  assert.equal(new Set(SONG_WORDS).size, 128);
  for (const w of SONG_WORDS) assert.match(w, /^[A-Z]{3,4}$/, `invalid word: ${w}`);
});

test('songTag: a song keeps its word as a Source file, a saved .spz and a renamed download', () => {
  const same = (...names) => assert.equal(new Set(names.map(songTag)).size, 1, names.join(' | '));
  same('Trang Sach Cu.mp3', 'trang sach cu.spz', 'Trang_Sach_Cu.WAV', ' Trang Sach Cu ');
  // A browser saves '/' as '_'; macOS stores an accent apart from its letter
  same('Nhịp 4/4 · Hào Hứng', 'Nhịp 4_4 · Hào Hứng.spz');
  same('Hào Hứng.mp3'.normalize('NFC'), 'Hào Hứng.mp3'.normalize('NFD'));
});

test('songTag: a dot inside a name is not an extension, and accents count', () => {
  assert.notEqual(songTag('Bài No. 1'), songTag('Bài No. 2'));
  assert.notEqual(songTag('Mưa.mp3'), songTag('Mùa.mp3'));
});

test('songTag: a name with no letter or digit still gets a word', () => {
  for (const name of ['', '   ', '???', '.mp3', undefined, null]) assert.equal(songTag(name), 'SONG', String(name));
});

test('songTag: the six built-in songs have six different words', () => {
  assert.equal(new Set(BUILT_IN.map((b) => songTag(b.name))).size, BUILT_IN.length);
});

test('songTag: every word is in use and none is common', () => {
  const seen = new Map();
  for (let i = 0; i < 12800; i++) { const w = songTag(`bài ${i}`); seen.set(w, (seen.get(w) ?? 0) + 1); }
  // 100 names a word on average
  assert.equal(seen.size, SONG_WORDS.length);
  assert.ok(Math.max(...seen.values()) < 200, 'one word is far too common');
});

test('sanitizeTag keeps what the LCD font can draw, at most 4 letters', () => {
  assert.equal(sanitizeTag('echo!'), 'ECHO');
  assert.equal(sanitizeTag('abcdef'), 'ABCD');
  assert.equal(sanitizeTag('a-1_b2'), 'A1B2');
  assert.equal(sanitizeTag('mưa'), 'MA');
  assert.equal(sanitizeTag(undefined), '');
});

test('START carries the Song tag in 4 zero-padded bytes, and stays 20 bytes without one', () => {
  const start = Uint8Array.from({ length: START_BYTES }, (_, i) => i + 1);
  // No tag: the very same 20 bytes as before the tag existed
  assert.deepEqual(startPayload(start), start);
  assert.deepEqual(startPayload(start, '!!'), start);
  assert.equal(startTag(start), '');
  // A tag never touches the first 20 bytes
  for (const tag of ['OWL', 'JAZZ']) {
    const p = startPayload(start, tag);
    assert.equal(p.length, START_BYTES + TAG_MAX);
    assert.deepEqual(p.subarray(0, START_BYTES), start);
    assert.equal(startTag(p), tag);
  }
  assert.equal(startPayload(start, 'OWL')[START_BYTES + 3], 0);
  // A START cut inside the tag has none; line noise in it cannot reach the LCD font
  assert.equal(startTag(startPayload(start, 'JAZZ').subarray(0, 23)), '');
  assert.equal(startTag(Uint8Array.from([...start, 0xff, 0x41, 0x00, 0x7f])), 'A');
});
