/**
 * @file songtag.test.mjs
 * @brief The Song tag: which names share a word, what the LCD can draw, and its 4 bytes in START.
 *
 * Run: node --test "App/tests/*.test.mjs"
 */
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { SONG_WORDS, TAG_MAX, songTag, sanitizeTag } from '../js/songtag.js';
import { START_BYTES, startPayload, startTag } from '../js/link.js';
import { BUILT_IN } from '../js/metronome.js';

test('songTag: which names share a word', () => {
  {
    // SongTag: a song keeps its word as a Source file, a saved .spz and a renamed download
    const same = (...names) => assert.equal(new Set(names.map(songTag)).size, 1, names.join(' | '));
    same('Trang Sach Cu.mp3', 'trang sach cu.spz', 'Trang_Sach_Cu.WAV', ' Trang Sach Cu ');
    // A browser saves '/' as '_'; macOS stores an accent apart from its letter
    same('Nhịp 4/4 · Hào Hứng', 'Nhịp 4_4 · Hào Hứng.spz');
    same('Hào Hứng.mp3'.normalize('NFC'), 'Hào Hứng.mp3'.normalize('NFD'));
  }
  {
    // SongTag: a dot inside a name is not an extension, and accents count
    assert.notEqual(songTag('Bài No. 1'), songTag('Bài No. 2'));
    assert.notEqual(songTag('Mưa.mp3'), songTag('Mùa.mp3'));
  }
  {
    // SongTag: a name with no letter or digit still gets a word
    for (const name of ['', '   ', '???', '.mp3', undefined, null]) assert.equal(songTag(name), 'SONG', String(name));
  }
});

// The songs we show, as of 30-12-2026, and their words. A written list on purpose: a song added
// to Samples/ later may share a word, and that is no reason for this test to fail.
const OUR_SONGS = {
  'metro-2-2-92bpm': 'FOG', 'metro-2-4-112bpm': 'JAM', 'metro-3-4-96bpm': 'SOLO', 'metro-3-8-150bpm': 'HORN',
  'metro-4-4-120bpm': 'REEL', 'metro-5-4-108bpm': 'BEAT', 'metro-6-8-104bpm': 'AIR', 'metro-7-8-168bpm': 'SWAY',
  'casa-bossa-nova': 'RIFF', 'devonshire-waltz-moderato': 'DART', 'frost-waltz': 'SOFT',
  'glee-club-polka': 'MOON', 'samba-isobel': 'VALE', 'starting-out-waltz-allegretto': 'GLEN',
  '01-trang-sach-cu-linh-huong-linux': 'ASH', '02-chu-nhat-hoa-nguoi-la-linh-huong-linux': 'SPIN',
  '03-ben-em-nhung-anh-nho-ai-linh-huong-linux': 'LOOM', '04-quan-nho-dem-mua-linh-huong-linux': 'BOP',
  '05-ca-phe-sang-pho-co-linh-huong-linux': 'ZAP', '06-den-vang-goc-pho-linh-huong-linux': 'DAWN',
  '07-anh-nen-dem-dong-linh-huong-linux': 'OPAL', '08-mo-cua-don-xuan-sang-linh-huong-linux': 'ORB',
  '09-phao-hoa-dem-giao-thua-linh-huong-linux': 'HARP', '10-gio-mua-dong-bac-ve-linh-huong-linux': 'BELL',
  '01-personne-a-part-moi-udigrudi': 'BLUE', '02-en-tu-mente-loon-attic': 'WOOL',
  '03-chantagem-emocional-grupo-sequencial': 'PAW', '04-3376-ft-stuf-smokesempai-3376': 'MIST',
  '05-icarus-part-2-naban': 'JOY', '06-obrazovanie-russian-rednecks': 'ARC',
  'Nhịp 2/4 · Vô Tư': 'FUNK', 'Nhịp 3/4 · Du Dương': 'RAY', 'Nhịp 4/4 · Hào Hứng': 'PURR',
  'Nhịp 5/4 · 3 + 2': 'LILY', 'Nhịp 6/8 · 3 + 3': 'SEA', 'Nhịp 7/8 · 2 + 2 + 3': 'ROSE',
};

test('songTag: our songs have a word each, the same on the kit', () => {
  {
    // SongTag: every song we show has a word of its own
    for (const [name, word] of Object.entries(OUR_SONGS)) assert.equal(songTag(name), word, name);
    assert.equal(new Set(Object.values(OUR_SONGS)).size, 36);
    for (const b of BUILT_IN) assert.ok(OUR_SONGS[b.name], `${b.name} is not in the list`);
  }
  {
    // SongTag: the kit demo shows the words the App gives its built-in songs
    // demo.c: {meter, bpm, "TAG"} for each song, in two builds with the same words
    const demo = readFileSync(new URL('../../Src/port/metronome/demo.c', import.meta.url), 'utf8');
    const songs = [...demo.matchAll(/\{(\d), \d+, "([A-Z]+)"\}/g)].map((m) => [Number(m[1]), m[2]]);
    assert.equal(songs.length, 2 * BUILT_IN.length);
    for (const [meter, tag] of songs) assert.equal(tag, songTag(BUILT_IN.find((b) => b.meter === meter).name), `Meter ${meter}`);
  }
});

test('SONG_WORDS: 128 valid words, all in use', () => {
  {
    // SONG_WORDS: 128 different words of 3 or 4 capitals
    assert.equal(SONG_WORDS.length, 128);
    assert.equal(new Set(SONG_WORDS).size, 128);
    for (const w of SONG_WORDS) assert.match(w, /^[A-Z]{3,4}$/, `invalid word: ${w}`);
  }
  {
    // SongTag: every word is in use and none is common
    const seen = new Map();
    for (let i = 0; i < 12800; i++) { const w = songTag(`bài ${i}`); seen.set(w, (seen.get(w) ?? 0) + 1); }
    // 100 names a word on average
    assert.equal(seen.size, SONG_WORDS.length);
    assert.ok(Math.max(...seen.values()) < 200, 'one word is far too common');
  }
});

test('sanitizeTag keeps what the LCD draws, and START carries the tag in 4 zero-padded bytes', () => {
  {
    // sanitizeTag keeps what the LCD font can draw, at most 4 letters
    assert.equal(sanitizeTag('echo!'), 'ECHO');
    assert.equal(sanitizeTag('abcdef'), 'ABCD');
    assert.equal(sanitizeTag('a-1_b2'), 'A1B2');
    assert.equal(sanitizeTag('mưa'), 'MA');
    assert.equal(sanitizeTag(undefined), '');
  }
  {
    // START carries the Song tag in 4 zero-padded bytes, and stays 20 bytes without one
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
  }
});
