/**
 * @file board.h
 * @brief The Board's half of docs/protocol.md: answers the App, fills the Playout buffer, decides
 *        when sound starts and ends, and reports it in STATUS.
 *
 * Plain C11, no HAL: the firmware wires it to USART1 and the DAC, the PC tests to a simulated App.
 * It is the C twin of App/js/board-mock.js and App/js/ring.js.
 *
 * Three contexts use one board_t. Each may interrupt the ones below it:
 *   1. audio  board_render(), the DAC's DMA callback;
 *   2. link   board_on_frame(), the UART's DMA callback;
 *   3. tasks  board_poll() and board_pause(), called with interrupts masked, and the readers
 *             board_played() and board_beat().
 */
#ifndef CORE_BOARD_H
#define CORE_BOARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "beat.h"
#include "link.h"

#define BOARD_VERSION 1u         /* firmware version in HELLO_ACK */
#define BOARD_RATE 22050u        /* samples per second (ADR 0003) */
#define BOARD_CAP 32768u         /* Playout buffer, samples: 1.49 s, 64 KB */
#define BOARD_HOLD 66150u        /* silent samples after START before sound: 3 s */
#define BOARD_MARKS 4096u        /* Beat marks kept, 16 KB: 34 minutes at 120 BPM */
#define BOARD_STATUS_MS 20u      /* STATUS period */
#define BOARD_SILENT_MS 3000u    /* no valid frame for this long: back to Begin */
#define BOARD_CUT_MS 100u        /* no byte for this long inside a frame, 11 ms at most: it was cut */
#define BOARD_START_BYTES 20u    /* START without its optional Song tag */
#define BOARD_TAG_BYTES 4u       /* the Song tag at the end of START */
#define BOARD_NOTE_BYTES 40u     /* longest LOG text */
#define BOARD_FRAME_BYTES (LINK_OVERHEAD + BOARD_NOTE_BYTES) /* longest frame board_poll() makes */

/** Board state, as STATUS reports it. */
typedef enum {
    BOARD_IDLE,    /* no song */
    BOARD_LOADING, /* START came; silence until 3 s have passed and the buffer is 3/4 full or more */
    BOARD_PLAYING, /* the song sounds */
    BOARD_DONE,    /* the last sample has sounded */
    BOARD_PAUSED   /* USER stopped the song; the Play position stands still */
} board_state_t;

/** One block handed to the DAC: len samples of the song from index at, then silence. */
typedef struct {
    uint32_t at;
    uint32_t len;
} board_block_t;

/** Everything the Board knows about its Link and its song. */
typedef struct {
    link_t link;                 /* frame parser and Playout buffer */
    volatile uint8_t state;      /* board_state_t */
    volatile bool linked;        /* the App said HELLO and has not fallen silent */
    volatile uint32_t songs;     /* STARTs taken: tells one song from the next */

    /* The song, from START and BEATS; written by the link context */
    uint8_t meter;               /* 2 to 7, or 0 when unknown */
    uint32_t first_downbeat;
    char tag[BOARD_TAG_BYTES + 1];
    uint32_t marks[BOARD_MARKS];
    volatile uint32_t mark_count;

    /* The sound; written by the audio context */
    uint32_t waited;             /* silent samples since START */
    volatile uint32_t underruns; /* times the buffer ran dry in this song */
    bool starved;                /* inside one of them */
    int16_t level;               /* last sample out, faded to 0 when the song stops */
    board_block_t sounding;      /* the block the DAC plays now */
    board_block_t queued;        /* the one after it */
    volatile uint32_t blocks;    /* blocks rendered; changes whenever sounding does */

    /* Reports */
    volatile uint32_t last_rx_ms; /* tick of the last valid frame */
    uint32_t last_status_ms;
    uint32_t fed;                /* link.fed when a byte last came, and the tick of that */
    uint32_t fed_ms;
    volatile bool ack_due;
    const char *volatile note;   /* LOG text waiting to be sent, or NULL; the newest wins */
} board_t;

/**
 * @brief  Starts idle, in Begin, with an empty Playout buffer.
 * @param  b     board state
 * @param  ring  storage for BOARD_CAP samples; only the CPU touches it, so it may be CCM
 */
void board_init(board_t *b, int16_t *ring);

/**
 * @brief  Link context: acts on the frame that link_feed() just completed in b->link.
 * @param  b       board state
 * @param  now_ms  millisecond tick
 */
void board_on_frame(board_t *b, uint32_t now_ms);

/**
 * @brief  Audio context: fills the block that sounds after the one the DAC has just begun.
 * @param  b    board state
 * @param  out  destination samples, signed 16-bit
 * @param  n    block length
 */
void board_render(board_t *b, int16_t *out, uint32_t n);

/**
 * @brief  Main context, once a millisecond, interrupts masked: liveness, a frame cut short by an
 *         App that closed in the middle of it, and the next frame to send. HELLO_ACK goes first, then STATUS when it is due, then a LOG.
 * @param  b       board state
 * @param  now_ms  millisecond tick
 * @param  played  board_played() now
 * @param  out     room for BOARD_FRAME_BYTES, or NULL while the UART is still sending
 * @return bytes to send, 0 for none
 */
size_t board_poll(board_t *b, uint32_t now_ms, uint32_t played, uint8_t *out);

/**
 * @brief  One press of USER (F7), interrupts masked: pauses the song, or plays on.
 * @return false, having done nothing, unless a song sounds or is paused
 */
bool board_pause(board_t *b);

/**
 * @brief  Play position: samples of the song that have really sounded.
 * @param  b     board state
 * @param  into  samples the DAC has played of the block it is in
 */
uint32_t board_played(const board_t *b, uint32_t into);

/**
 * @brief  Where Play position played lies in the Beat map.
 * @param  b       board state
 * @param  played  board_played()
 * @param  cursor  beat_locate()'s place, kept by the caller; start it at 0
 * @param  out     the position
 * @return false when no beat spans it, or a new song came in between
 */
bool board_beat(const board_t *b, uint32_t played, uint32_t *cursor, beat_pos_t *out);

#endif
