/**
 * @file songtag.js
 * @brief The Song tag: a word of 3 or 4 letters made from a song's name, shown while it loads.
 *
 * The same name always gives the same word. It is a label and not an ID: with 128 words two
 * songs may share one. No DOM here, so Node tests import this file as is.
 */

export const TAG_MAX = 4;     // letters of a tag, and the bytes START keeps for it
const NO_NAME = 'SONG';       // a name with no letter or digit in it
// FNV-1a's own start, moved by 118: the first start that gives every song of Samples/ and every
// built-in song, 36 names on 30-12-2026, a word of its own. Other songs may still share one.
const HASH_START = 0x811c9dc5 + 118;
const EXTENSION = /\.(mp3|wav|flac|ogg|m4a|aac|opus|webm|spz)$/i;

/** The words, 128 of them. */
export const SONG_WORDS = Object.freeze([
  'ECHO', 'LYNX', 'WAVE', 'JAZZ', 'PURR', 'MOSS', 'FERN', 'KITE',
  'GLOW', 'BASS', 'STAR', 'MOON', 'LARK', 'VIBE', 'BEAT', 'TUNE',
  'SOUL', 'MINT', 'SAGE', 'WREN', 'DOVE', 'FAWN', 'COVE', 'DUNE',
  'MIST', 'HAZE', 'DAWN', 'DUSK', 'GALE', 'RAIN', 'SNOW', 'LEAF',
  'PINE', 'PLUM', 'PEAR', 'LIME', 'DRUM', 'FOLK', 'ROCK', 'FUNK',
  'BLUE', 'GOLD', 'JADE', 'RUBY', 'OPAL', 'ONYX', 'SILK', 'WOOL',
  'CLAY', 'SAND', 'PEAT', 'KELP', 'REED', 'ROSE', 'LILY', 'IRIS',
  'YARN', 'LOOM', 'BELL', 'GONG', 'HARP', 'LUTE', 'FIFE', 'HORN',
  'PIPE', 'SOLO', 'DUET', 'TRIO', 'ARIA', 'HYMN', 'REEL', 'RIFF',
  'STEP', 'SWAY', 'SPIN', 'LEAP', 'DASH', 'DART', 'SOAR', 'TIDE',
  'SURF', 'FOAM', 'REEF', 'ISLE', 'PEAK', 'VALE', 'GLEN', 'DALE',
  'MEAD', 'NOON', 'DEW', 'FOG', 'SUN', 'SKY', 'SEA', 'ORB',
  'GEM', 'ARC', 'RAY', 'HUM', 'JAM', 'POP', 'BOP', 'ZAP',
  'ZIP', 'FOX', 'OWL', 'CAT', 'PAW', 'NAP', 'ZOO', 'OAK',
  'ELM', 'ASH', 'BAY', 'FIG', 'JIG', 'AIR', 'ICE', 'ZEN',
  'VIM', 'JOY', 'WARM', 'CALM', 'SOFT', 'WILD', 'NEON', 'HALO',
]);

/**
 * What the LCD can draw of a tag: upper-case ASCII letters and digits, at most TAG_MAX.
 * @param {string} tag raw tag
 * @returns {string} clean tag, '' for none
 */
export function sanitizeTag(tag) {
  return String(tag ?? '').toUpperCase().replace(/[^A-Z0-9]/g, '').slice(0, TAG_MAX);
}

/**
 * The Song tag of a file name or title. A song and its saved .spz give the same word: case, the
 * extension, punctuation (a download turns '/' into '_') and the way an accent is stored
 * (macOS splits it off its letter) do not count.
 * @param {string} name file name or title
 * @returns {string} one of SONG_WORDS, or 'SONG' when the name has no letter or digit
 */
export function songTag(name) {
  // Only the letters, their accents and the digits are left, one space between two words
  const words = String(name ?? '').trim().replace(EXTENSION, '').normalize('NFC').toLowerCase()
    .replace(/[^\p{L}\p{M}\p{N}]+/gu, ' ').trim();
  if (!words) return NO_NAME;
  // FNV-1a over the UTF-8 bytes. The word comes from the top 7 bits: every step mixes upwards,
  // so the low 7 bits never see the rest of the hash
  let h = HASH_START;
  for (const b of new TextEncoder().encode(words)) h = Math.imul(h ^ b, 0x01000193) >>> 0;
  return SONG_WORDS[h >>> 25];
}
