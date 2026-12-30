/**
 * @file test_board.c
 * @brief Host tests for Src/core/board.c: a simulated App on one side, a simulated DAC on the other.
 *
 * Build and run from Src/:
 *   gcc -std=c11 -Wall -Wextra -Icore core/board.c core/link.c core/beat.c tests/test_board.c -o build/test_board && build/test_board
 */
#include <stdio.h>
#include <string.h>

#include "board.h"

#define BLOCK 256u /* samples the DAC takes at once, half of its DMA buffer */

static int failures;
static board_t board;
static int16_t ring[BOARD_CAP];
static uint32_t now_ms;
static uint32_t dac_samples; /* samples the simulated DAC has played since the start */

/** @brief Records a failed check. @param ok condition @param what label */
static void check(int ok, const char *what)
{
    if (!ok) {
        failures++;
        printf("FAIL %s\n", what);
    }
}

/** @brief The App sends one frame, byte by byte through the parser. */
static void app_sends(uint8_t type, const uint8_t *payload, uint16_t len)
{
    static uint8_t frame[LINK_MAX_PAYLOAD + LINK_OVERHEAD];
    const size_t n = link_encode(frame, type, payload, len);
    for (size_t i = 0; i < n; i++)
        if (link_feed(&board.link, frame[i]))
            board_on_frame(&board, now_ms);
}

/** @brief START for total samples and beats marks; tag may be NULL, which leaves its bytes out. */
static void app_starts(uint32_t total, uint32_t beats, uint8_t meter, const char *tag)
{
    uint8_t p[24] = {0};
    link_wr_u32(p, BOARD_RATE);
    p[4] = 16;
    p[5] = meter;
    link_wr_u32(p + 8, total);
    link_wr_u32(p + 12, beats);
    link_wr_u32(p + 16, 0);
    if (tag)
        memcpy(p + 20, tag, strlen(tag));
    app_sends(LINK_START, p, tag ? 24 : 20);
}

/** @brief The song used below: sample i is a number that is never 0 and tells i apart. */
static int16_t song_sample(uint32_t i) { return (int16_t)(1000 + i % 20000); }

/** @brief The App sends PCM from *sent up to the Credit of the Board, as session.js does. */
static void app_streams(uint32_t *sent)
{
    uint8_t pcm[LINK_MAX_PAYLOAD];
    while (*sent * 2u < link_credit(&board.link)) {
        uint32_t n = link_credit(&board.link) / 2u - *sent;
        if (n > sizeof pcm / 2)
            n = sizeof pcm / 2;
        for (uint32_t i = 0; i < n; i++) {
            const uint16_t v = (uint16_t)song_sample(*sent + i);
            pcm[2 * i] = (uint8_t)v;
            pcm[2 * i + 1] = (uint8_t)(v >> 8);
        }
        app_sends(LINK_PCM, pcm, (uint16_t)(n * 2));
        *sent += n;
    }
}

/** @brief The DAC finishes a block: the Board renders the next one. */
static void dac_block(int16_t *out)
{
    board_render(&board, out, BLOCK);
    dac_samples += BLOCK;
    now_ms = (uint32_t)((uint64_t)dac_samples * 1000 / BOARD_RATE);
}

/** @brief Polls until a frame of one type comes; returns its payload, or NULL after 100 ms. */
static const uint8_t *board_says(uint8_t type)
{
    static uint8_t out[BOARD_FRAME_BYTES];
    for (int i = 0; i < 100; i++) {
        if (board_poll(&board, now_ms, board_played(&board, 0), out) && out[1] == type)
            return out + 4;
        now_ms++;
    }
    return NULL;
}

/** @brief A Board fresh from power-up, with the clocks back at 0. */
static void power_up(void)
{
    board_init(&board, ring);
    now_ms = dac_samples = 0;
}

/** @brief HELLO wakes the Board and gets one HELLO_ACK with its numbers; STATUS comes all along. */
static void test_hello(void)
{
    power_up();
    check(!board.linked && board_says(LINK_STATUS) != NULL, "STATUS before any HELLO");
    app_sends(LINK_HELLO, NULL, 0);
    const uint8_t *p = board_says(LINK_HELLO_ACK);
    check(board.linked, "HELLO leaves Begin");
    check(p && memcmp(p, "SPZ1", 4) == 0 && p[4] == BOARD_VERSION, "HELLO_ACK magic and version");
    check(p && link_rd_u32(p + 6) == 65536 && link_rd_u32(p + 10) == 22050, "HELLO_ACK buffer and rate");
    check(board_says(LINK_HELLO_ACK) == NULL, "one HELLO_ACK per HELLO");
}

/** @brief A whole song: 3 s of silence, every sample once and in order, then done. */
static void test_song(void)
{
    enum { TOTAL = 100003 }; /* longer than the buffer, and no whole number of blocks */
    uint32_t sent = 0, heard = 0, wrong = 0, first = 0, blocks = 0;
    int16_t out[BLOCK];
    power_up();
    app_sends(LINK_HELLO, NULL, 0);
    app_starts(TOTAL, 4, 4, "PINE");
    check(board.state == BOARD_LOADING && strcmp(board.tag, "PINE") == 0 && board.meter == 4, "START taken");
    while (board.state != BOARD_DONE && blocks < 2000) {
        app_streams(&sent);
        check(sent <= heard + BOARD_CAP + 2 * BLOCK, "Credit never passes the buffer");
        dac_block(out);
        blocks++;
        for (uint32_t i = 0; i < BLOCK && heard < TOTAL; i++) {
            if (heard == 0 && out[i] == 0)
                continue;
            if (heard == 0)
                first = (blocks - 1) * BLOCK + i;
            wrong += out[i] != song_sample(heard);
            heard++;
        }
        check(board_played(&board, BLOCK) <= heard, "Play position never runs ahead of the sound");
    }
    check(heard == TOTAL && wrong == 0, "every sample once, in order");
    check(first >= BOARD_HOLD && first < BOARD_HOLD + BLOCK, "sound starts 3 s after START");
    check(board.underruns == 0, "no Underrun");
    check(board.state == BOARD_DONE && board_played(&board, 0) == TOTAL, "done at the last sample");
    const uint8_t *p = board_says(LINK_STATUS);
    check(p && p[0] == BOARD_DONE && link_rd_u32(p + 4) == TOTAL && link_rd_u32(p + 12) == 0, "STATUS done");
}

/** @brief done comes after the last block has sounded, not when it was handed over. */
static void test_done_time(void)
{
    uint32_t sent = 0;
    int16_t out[BLOCK];
    power_up();
    app_starts(BLOCK, 0, 0, NULL);
    app_streams(&sent);
    while (board.state == BOARD_LOADING)
        dac_block(out);
    check(board.state == BOARD_PLAYING && board_played(&board, 100) == 0, "handed over, not sounding yet");
    dac_block(out);
    check(board.state == BOARD_PLAYING && board_played(&board, 100) == 100, "sounding");
    dac_block(out);
    check(board.state == BOARD_DONE, "sounded");
}

/** @brief USER stops the sound and the Play position, and nothing is lost when it goes on. */
static void test_pause(void)
{
    enum { TOTAL = 60000 };
    uint32_t sent = 0;
    int16_t out[BLOCK];
    power_up();
    check(!board_pause(&board), "nothing to pause when idle");
    app_starts(TOTAL, 0, 0, NULL);
    check(!board_pause(&board), "nothing to pause while loading");
    while (board.state == BOARD_LOADING) {
        app_streams(&sent);
        dac_block(out);
    }
    for (int i = 0; i < 20; i++) {
        app_streams(&sent);
        dac_block(out);
    }
    const uint32_t rd = board.link.rd;
    check(board_pause(&board) && board.state == BOARD_PAUSED, "paused");
    dac_block(out);
    check(out[0] > 0 && out[0] < song_sample(rd - 1) && out[BLOCK - 1] == 0, "fades to silence");
    dac_block(out);
    const uint32_t credit = link_credit(&board.link);
    for (int i = 0; i < 1000; i++) { /* 11.6 s: longer than any timeout */
        app_sends(LINK_HELLO, NULL, 0);
        app_streams(&sent);
        dac_block(out);
        board_poll(&board, now_ms, 0, NULL);
    }
    check(board.state == BOARD_PAUSED && board_played(&board, BLOCK) == rd, "Play position stands still");
    check(link_credit(&board.link) == credit && board.underruns == 0, "Credit too, and no Underrun");
    check(board_pause(&board) && board.state == BOARD_PLAYING, "resumed");
    dac_block(out);
    check(out[0] == song_sample(rd) && out[BLOCK - 1] == song_sample(rd + BLOCK - 1), "goes on at the next sample");
}

/** @brief An empty buffer in mid-song is one Underrun however long it lasts, and the beat waits. */
static void test_underrun(void)
{
    uint32_t sent = 0;
    int16_t out[BLOCK];
    power_up();
    app_starts(200000, 0, 0, NULL);
    app_streams(&sent);
    for (int i = 0; i < 1000; i++)
        dac_block(out);
    check(board.state == BOARD_PLAYING && board.underruns == 1, "one Underrun");
    check(board_played(&board, BLOCK) == BOARD_CAP, "Play position waits at the gap");
    app_streams(&sent);
    dac_block(out);
    check(out[0] == song_sample(BOARD_CAP), "plays on where it stopped");
}

/** @brief STOP in every state; START in mid-song begins the new song from its first sample. */
static void test_stop(void)
{
    uint32_t sent = 0;
    int16_t out[BLOCK];
    power_up();
    app_starts(200000, 0, 0, "ECHO");
    app_streams(&sent);
    app_sends(LINK_STOP, NULL, 0);
    check(board.state == BOARD_IDLE && link_credit(&board.link) == 0, "STOP while loading");
    app_sends(LINK_PCM, (const uint8_t *)"ab", 2);
    check(link_buffered(&board.link) == 0, "PCM without a song is ignored");
    app_starts(200000, 0, 0, NULL);
    check(board.tag[0] == 0, "a START of 20 bytes has no tag");
    app_starts(1000, 2, 4, "AB\x01" "D");
    check(strcmp(board.tag, "AB") == 0, "a byte that is no letter or digit ends the tag");
    app_starts(1000, 2, 4, "abcd");
    check(board.tag[0] == 0, "nor is a small letter one");
    sent = 0;
    app_streams(&sent);
    while (board.state == BOARD_LOADING)
        dac_block(out);
    for (int i = 0; i < 9; i++)
        dac_block(out);
    app_starts(50000, 0, 0, NULL);
    check(board.state == BOARD_LOADING && board_played(&board, 9) == 0, "START replaces the song");
    sent = 0;
    app_streams(&sent);
    while (board.state == BOARD_LOADING)
        dac_block(out);
    check(out[0] == song_sample(0) && board.underruns == 0, "the new song begins at 0");
    app_sends(LINK_STOP, NULL, 0);
    check(board.state == BOARD_IDLE && board_played(&board, 9) == 0, "STOP while playing");
}

/** @brief Malformed STARTs change nothing; Beat marks out of order are left out. */
static void test_bad_input(void)
{
    uint8_t p[16] = {0};
    beat_pos_t at;
    uint32_t cursor = 0;
    power_up();
    app_sends(LINK_START, p, 16);
    check(board.state == BOARD_IDLE && board.songs == 0, "short START refused");
    app_starts(0, 0, 0, NULL);
    check(board.state == BOARD_IDLE && board.songs == 0, "empty song refused");
    app_starts(50000, 4, 9, NULL);
    check(board.meter == 0, "a Meter past 7 is unknown");
    link_wr_u32(p, 0);
    link_wr_u32(p + 4, 11025);
    link_wr_u32(p + 8, 11025); /* twice the same: a beat of length 0 */
    link_wr_u32(p + 12, 22050);
    app_sends(LINK_BEATS, p, 16);
    check(board.mark_count == 3, "the repeated mark is dropped");
    check(board_beat(&board, 12000, &cursor, &at) && at.beat == 1 && at.flips == 3, "beat found");
    check(!board_beat(&board, 22050, &cursor, &at), "no beat after the last mark");
}

/** @brief A silent App: Begin after 3 s, but a playing song first empties the buffer. */
static void test_silence(void)
{
    uint32_t sent = 0;
    int16_t out[BLOCK];
    uint8_t frame[BOARD_FRAME_BYTES];
    power_up();
    app_sends(LINK_HELLO, NULL, 0);
    now_ms = 2999;
    board_poll(&board, now_ms, 0, frame);
    check(board.linked, "still linked at 2.999 s");
    now_ms = 3000;
    board_poll(&board, now_ms, 0, frame);
    check(!board.linked, "Begin at 3 s");

    power_up();
    app_sends(LINK_HELLO, NULL, 0);
    app_starts(200000, 0, 0, NULL);
    app_streams(&sent);
    uint32_t heard = 0;
    while (board.linked && dac_samples < 400000) {
        /* The App is there until the sound starts, then its tab is closed. */
        if (board.state == BOARD_LOADING)
            app_sends(LINK_HELLO, NULL, 0);
        dac_block(out);
        if (board.state == BOARD_PLAYING)
            heard = board_played(&board, BLOCK);
        board_poll(&board, now_ms, 0, frame);
    }
    check(!board.linked && board.state == BOARD_IDLE, "Begin once the buffer is empty");
    check(heard == BOARD_CAP, "what was buffered has sounded");
}

/** @brief The App closes in the middle of a frame: the next HELLO is heard 100 ms later. */
static void test_cut(void)
{
    static uint8_t frame[LINK_MAX_PAYLOAD + LINK_OVERHEAD], pcm[LINK_MAX_PAYLOAD];
    static const size_t cuts[] = {1, 2, 3, 4, 100, LINK_MAX_PAYLOAD + LINK_OVERHEAD - 1};
    const size_t n = link_encode(frame, LINK_PCM, pcm, sizeof pcm);
    for (size_t c = 0; c < sizeof cuts / sizeof cuts[0]; c++) {
        power_up();
        app_sends(LINK_HELLO, NULL, 0);
        board_says(LINK_HELLO_ACK);
        for (size_t i = 0; i < cuts[c] && i < n; i++)
            link_feed(&board.link, frame[i]);
        /* board_says() lets up to 100 ms go by: twice is time enough to give the frame up. */
        check(board_says(LINK_HELLO_ACK) == NULL && board_says(LINK_HELLO_ACK) == NULL, "nothing to answer yet");
        app_sends(LINK_HELLO, NULL, 0);
        check(board_says(LINK_HELLO_ACK) != NULL, "HELLO after a cut frame");
        check(board.link.crc_errors == 1, "the cut frame is counted");
    }
    /* A slow frame, a byte every 50 ms, is no cut one. */
    power_up();
    const size_t m = link_encode(frame, LINK_HELLO, NULL, 0);
    static uint8_t out[BOARD_FRAME_BYTES];
    for (size_t i = 0; i < m; i++) {
        if (link_feed(&board.link, frame[i]))
            board_on_frame(&board, now_ms);
        for (int t = 0; t < 50; t++, now_ms++)
            board_poll(&board, now_ms, 0, out);
    }
    check(board.linked && board.link.crc_errors == 0, "a slow frame is not cut");
}

/** @brief A PCM frame is lost while the song loads: it plays all the same, a frame short. */
static void test_lost_frame(void)
{
    static const uint32_t totals[] = {100000, 20000}; /* longer and shorter than the buffer */
    static uint8_t bad[LINK_MAX_PAYLOAD + LINK_OVERHEAD], pcm[LINK_MAX_PAYLOAD];
    int16_t out[BLOCK];
    for (int k = 0; k < 2; k++) {
        power_up();
        app_sends(LINK_HELLO, NULL, 0);
        app_starts(totals[k], 4, 4, NULL);
        /* The first frame arrives damaged; the App counts it as sent. */
        const size_t n = link_encode(bad, LINK_PCM, pcm, sizeof pcm);
        bad[100] ^= 1;
        for (size_t i = 0; i < n; i++)
            if (link_feed(&board.link, bad[i]))
                board_on_frame(&board, now_ms);
        for (uint32_t sent = sizeof pcm / 2; sent < totals[k] && sent * 2u < link_credit(&board.link); sent += sizeof pcm / 2)
            app_sends(LINK_PCM, pcm, sizeof pcm);
        for (uint32_t s = 0; s < BOARD_HOLD; s += BLOCK)
            dac_block(out);
        check(board.state == BOARD_LOADING, "3 s of silence come first");
        dac_block(out);
        dac_block(out);
        check(board.state == BOARD_PLAYING, "a lost frame does not stop the song from starting");
    }
}

/** @brief Runs every test; the exit code is the failure count. */
int main(void)
{
    test_hello();
    test_song();
    test_done_time();
    test_pause();
    test_underrun();
    test_stop();
    test_bad_input();
    test_silence();
    test_cut();
    test_lost_frame();
    printf(failures ? "%d failure(s)\n" : "all board tests passed\n", failures);
    return failures;
}
