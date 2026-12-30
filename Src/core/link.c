/**
 * @file link.c
 * @brief Frame parser, frame encoder, Playout buffer and Credit (see link.h).
 */
#include "link.h"

/* Parser states, in the order the bytes of a frame arrive */
enum { S_SYNC, S_TYPE, S_LEN0, S_LEN1, S_BODY, S_CRC0, S_CRC1 };

uint16_t link_crc16(uint16_t crc, const uint8_t *p, size_t n) {
  /* Bitwise CRC: shift each byte in MSB first, XOR the polynomial on carry */
  while (n--) {
    crc ^= (uint16_t)(*p++) << 8;
    for (int i = 0; i < 8; i++) crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
  }
  return crc;
}

void link_init(link_t *l, int16_t *ring, uint32_t cap) {
  l->state = S_SYNC;
  l->crc_errors = 0;
  l->fed = 0;
  l->ring = ring;
  l->cap = cap;
  link_stream_start(l, 0);
}

/**
 * @brief  CRC of the frame now in the parser: TYPE, LEN and payload.
 * @param  l  link state holding a complete frame
 * @return CRC the sender should have appended
 */
static uint16_t frame_crc(const link_t *l) {
  uint8_t head[3] = {l->type, (uint8_t)l->len, (uint8_t)(l->len >> 8)};
  return link_crc16(link_crc16(0xFFFFu, head, 3), l->payload, l->len);
}

int link_feed(link_t *l, uint8_t b) {
  l->fed++;
  switch (l->state) {
  /* Header: wait for SYNC, then TYPE and a little-endian LEN */
  case S_SYNC: if (b == LINK_SYNC) l->state = S_TYPE; return 0;
  case S_TYPE: l->type = b; l->state = S_LEN0; return 0;
  case S_LEN0: l->len = b; l->state = S_LEN1; return 0;
  case S_LEN1:
    l->len |= (uint16_t)b << 8;
    l->got = 0;
    /* An impossible length means we locked onto noise: resync */
    if (l->len > LINK_MAX_PAYLOAD) { l->crc_errors++; l->state = S_SYNC; return 0; }
    l->state = l->len ? S_BODY : S_CRC0;
    return 0;

  /* Payload bytes */
  case S_BODY:
    l->payload[l->got++] = b;
    if (l->got == l->len) l->state = S_CRC0;
    return 0;

  /* Trailer: accept the frame only if the CRC matches */
  case S_CRC0: l->crc_rx = b; l->state = S_CRC1; return 0;
  case S_CRC1:
    l->crc_rx |= (uint16_t)b << 8;
    l->state = S_SYNC;
    if (l->crc_rx == frame_crc(l)) return 1;
    l->crc_errors++;
    return 0;
  }
  l->state = S_SYNC;
  return 0;
}

int link_cut(link_t *l) {
  if (l->state == S_SYNC) return 0;
  l->state = S_SYNC;
  l->crc_errors++;
  return 1;
}

size_t link_encode(uint8_t *out, uint8_t type, const uint8_t *payload, uint16_t len) {
  /* Header, payload, then CRC over everything after SYNC */
  out[0] = LINK_SYNC;
  out[1] = type;
  out[2] = (uint8_t)len;
  out[3] = (uint8_t)(len >> 8);
  for (uint16_t i = 0; i < len; i++) out[4 + i] = payload[i];
  uint16_t crc = link_crc16(0xFFFFu, out + 1, 3u + len);
  out[4 + len] = (uint8_t)crc;
  out[5 + len] = (uint8_t)(crc >> 8);
  return LINK_OVERHEAD + len;
}

void link_stream_start(link_t *l, uint32_t total_samples) {
  l->wr = l->rd = 0;
  l->total = total_samples;
}

uint32_t link_pcm_write(link_t *l, const uint8_t *s16le, uint32_t nbytes) {
  /* Clamp to free space and to what is left of the song */
  uint32_t n = nbytes / 2u;
  uint32_t room = l->cap - (l->wr - l->rd);
  uint32_t left = l->total - l->wr;
  if (n > room) n = room;
  if (n > left) n = left;

  /* Copy, then publish wr so the audio context never reads a half-written sample */
  uint32_t mask = l->cap - 1u, w = l->wr;
  for (uint32_t i = 0; i < n; i++)
    l->ring[(w + i) & mask] = (int16_t)(uint16_t)(s16le[2 * i] | s16le[2 * i + 1] << 8);
  l->wr = w + n;
  return n;
}

uint32_t link_pcm_read(link_t *l, int16_t *dst, uint32_t n) {
  /* Take what is buffered, up to n, then publish rd to free the space */
  uint32_t avail = l->wr - l->rd;
  if (n > avail) n = avail;
  uint32_t mask = l->cap - 1u, r = l->rd;
  for (uint32_t i = 0; i < n; i++) dst[i] = l->ring[(r + i) & mask];
  l->rd = r + n;
  return n;
}

uint32_t link_buffered(const link_t *l) { return l->wr - l->rd; }

uint32_t link_credit(const link_t *l) {
  /* Everything read so far plus a full buffer, but never past the song's end */
  uint64_t credit = ((uint64_t)l->rd + l->cap) * 2u;
  uint64_t total = (uint64_t)l->total * 2u;
  return (uint32_t)(credit < total ? credit : total);
}

int link_received_all(const link_t *l) { return l->wr >= l->total; }
