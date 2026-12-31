/**
 * @file link.h
 * @brief Board side of the Link: frame parsing, the Playout buffer, and Credit.
 *
 * Wire format and message list: docs/protocol.md. Plain C11, no HAL, so the same
 * code runs on the Board and in host tests.
 */
#ifndef CORE_LINK_H
#define CORE_LINK_H

#include <stddef.h>
#include <stdint.h>

#define LINK_SYNC        0xA5u  /* first byte of every frame */
#define LINK_MAX_PAYLOAD 1024u  /* largest payload a frame may carry */
#define LINK_OVERHEAD    6u     /* SYNC + TYPE + LEN(2) + CRC(2) */

/** Message types; 0x0_ go App to Board, 0x8_ go Board to App. */
enum link_msg {
  LINK_HELLO = 0x01, LINK_START = 0x02, LINK_BEATS = 0x03, LINK_PCM = 0x04, LINK_STOP = 0x05,
  LINK_HELLO_ACK = 0x81, LINK_STATUS = 0x82, LINK_LOG = 0x83,
};

/** Link state: one frame parser plus the Playout buffer it fills. */
typedef struct {
  /* Frame parser: the frame being assembled */
  uint8_t  state;
  uint8_t  type;
  uint16_t len;
  uint16_t got;
  uint16_t crc_rx;
  uint32_t crc_errors;
  volatile uint32_t fed;       /* bytes parsed since link_init() */
  uint8_t  payload[LINK_MAX_PAYLOAD];

  /* Playout buffer: wr and rd count samples since START, so wr - rd is the fill */
  int16_t *ring;
  uint32_t cap;                /* samples, a power of two */
  volatile uint32_t wr;        /* written by the main loop */
  volatile uint32_t rd;        /* read by the audio context */
  uint32_t total;              /* samples announced by START */
} link_t;

/**
 * @brief  CRC-16/CCITT-FALSE (poly 0x1021), the checksum every frame ends with.
 * @param  crc  running value; start with 0xFFFF
 * @param  p    bytes to add
 * @param  n    number of bytes
 * @return updated CRC
 */
uint16_t link_crc16(uint16_t crc, const uint8_t *p, size_t n);

/**
 * @brief  Resets the parser and binds the Playout buffer storage.
 * @param  l     link state
 * @param  ring  sample storage
 * @param  cap   storage size in samples; must be a power of two
 */
void link_init(link_t *l, int16_t *ring, uint32_t cap);

/**
 * @brief  Feeds one received byte to the frame parser.
 * @param  l  link state
 * @param  b  byte from the UART
 * @return 1 when a whole frame with a good CRC sits in l->type, l->len, l->payload; else 0
 */
int link_feed(link_t *l, uint8_t b);

/**
 * @brief  Gives up the frame being assembled, for a sender that stopped in the middle of one: else
 *         the parser would take the next frames for the rest of it. Counts as a CRC error.
 * @param  l  link state
 * @return 1 when there was such a frame, else 0
 */
int link_cut(link_t *l);

/**
 * @brief  Builds one frame.
 * @param  out      destination; must hold len + LINK_OVERHEAD bytes
 * @param  type     message type
 * @param  payload  payload bytes, or NULL when len is 0
 * @param  len      payload length, at most LINK_MAX_PAYLOAD
 * @return frame size in bytes
 */
size_t link_encode(uint8_t *out, uint8_t type, const uint8_t *payload, uint16_t len);

/**
 * @brief  Empties the Playout buffer for a new song (on START).
 * @param  l              link state
 * @param  total_samples  song length in samples
 */
void link_stream_start(link_t *l, uint32_t total_samples);

/**
 * @brief  Stores the samples of one PCM frame.
 * @param  l       link state
 * @param  s16le   signed 16-bit little-endian samples
 * @param  nbytes  payload length; an odd last byte is ignored
 * @return samples stored; fewer than sent only if the App broke its Credit
 */
uint32_t link_pcm_write(link_t *l, const uint8_t *s16le, uint32_t nbytes);

/**
 * @brief  Audio context: takes up to n samples out of the Playout buffer.
 * @param  l    link state
 * @param  dst  destination samples
 * @param  n    samples wanted
 * @return samples copied; fewer than n means an Underrun (or the song ended)
 */
uint32_t link_pcm_read(link_t *l, int16_t *dst, uint32_t n);

/**
 * @brief  Samples waiting in the Playout buffer.
 * @param  l  link state
 * @return wr - rd
 */
uint32_t link_buffered(const link_t *l);

/**
 * @brief  Credit: total PCM bytes, counted from START, the Board can hold right now.
 * @param  l  link state
 * @return byte count the App may send up to; never more than the whole song
 */
uint32_t link_credit(const link_t *l);

/**
 * @brief  Whether every sample of the song has been received.
 * @param  l  link state
 * @return 1 when wr has reached the total from START
 */
int link_received_all(const link_t *l);

/** @brief Reads a little-endian u32. @param p 4 bytes @return value */
static inline uint32_t link_rd_u32(const uint8_t *p) {
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/** @brief Writes a little-endian u32. @param p 4 bytes @param v value */
static inline void link_wr_u32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

#endif
