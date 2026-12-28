/**
 * @file link_test.c
 * @brief Host tests for Src/core/link.c.
 *
 * Build and run from the repo root:
 *   gcc -std=c11 -Wall -Wextra -ISrc/core Src/core/link.c Src/tests/test_link.c -o .tmp/test_link && .tmp/test_link
 */
#include <stdio.h>
#include <string.h>

#include "link.h"

static int failures;

/** @brief Records a failed check. @param ok condition @param what label */
static void check(int ok, const char *what) {
  if (!ok) { failures++; printf("FAIL %s\n", what); }
}

/** @brief Feeds a byte run to the parser. @param l link @param p bytes @param n count @return frames completed */
static int feed_all(link_t *l, const uint8_t *p, size_t n) {
  int frames = 0;
  for (size_t i = 0; i < n; i++) frames += link_feed(l, p[i]);
  return frames;
}

/** @brief CRC-16/CCITT-FALSE must give 0x29B1 on "123456789". */
static void test_crc(void) {
  check(link_crc16(0xFFFFu, (const uint8_t *)"123456789", 9) == 0x29B1u, "crc check value");
}

/** @brief A frame survives encode then parse, and a corrupted one is dropped then resynced. */
static void test_frames(void) {
  static int16_t ring[16];
  static link_t l;
  uint8_t out[LINK_MAX_PAYLOAD + LINK_OVERHEAD];
  link_init(&l, ring, 16);

  /* Round trip */
  const uint8_t msg[3] = {1, 2, 3};
  size_t n = link_encode(out, LINK_PCM, msg, 3);
  check(feed_all(&l, out, n) == 1, "frame parsed");
  check(l.type == LINK_PCM && l.len == 3 && memcmp(l.payload, msg, 3) == 0, "frame content");

  /* Flip one payload bit: dropped, counted, and the next frame still parses */
  out[5] ^= 0x01;
  check(feed_all(&l, out, n) == 0 && l.crc_errors == 1, "bad crc dropped");
  n = link_encode(out, LINK_HELLO, NULL, 0);
  check(feed_all(&l, out, n) == 1 && l.type == LINK_HELLO, "resync after error");
}

/** @brief Playout buffer: Credit, wrap-around, Underrun and end of song. */
static void test_ring(void) {
  static int16_t ring[8];
  static link_t l;
  link_init(&l, ring, 8);
  link_stream_start(&l, 12);

  /* Fresh stream: Credit is one full buffer, 8 samples = 16 bytes */
  check(link_credit(&l) == 16, "initial credit");

  /* Write 6 samples (values 1..6), read 4 back */
  uint8_t pcm[16];
  for (int i = 0; i < 8; i++) { pcm[2 * i] = (uint8_t)(i + 1); pcm[2 * i + 1] = 0; }
  check(link_pcm_write(&l, pcm, 12) == 6, "write 6");
  int16_t got[8];
  check(link_pcm_read(&l, got, 4) == 4 && got[0] == 1 && got[3] == 4, "read 4");
  check(link_credit(&l) == 24, "credit grows as samples are read");

  /* Write 6 more: wraps the ring, and the song (12 samples) is complete */
  check(link_pcm_write(&l, pcm, 12) == 6 && link_received_all(&l), "wrap and complete");
  check(link_credit(&l) == 24, "credit capped at song length");

  /* Ask for more than is left: an Underrun-sized short read */
  check(link_pcm_read(&l, got, 8) == 8 && got[2] == 1, "read across wrap");
  check(link_pcm_read(&l, got, 8) == 0, "empty buffer reads nothing");

  /* Negative samples keep their sign */
  link_stream_start(&l, 1);
  const uint8_t neg[2] = {0x00, 0x80};
  link_pcm_write(&l, neg, 2);
  link_pcm_read(&l, got, 1);
  check(got[0] == -32768, "s16le sign");
}

/** @brief Runs every test; exit code is the failure count. */
int main(void) {
  test_crc();
  test_frames();
  test_ring();
  printf(failures ? "%d failure(s)\n" : "all link tests passed\n", failures);
  return failures;
}
