/**
 * @file test_stage.c
 * @brief Host tests for Src/port/metronome/stage_live.c on the real core/board.c: a simulated App,
 *        a simulated DAC, and a main loop that looks only once per drawing, as slow as the kit's.
 *
 * Build and run from Src/:
 *   gcc -std=c11 -Wall -Wextra -Icore -Iport/metronome -Iport/board/Core/Inc tests/test_stage.c
 *       port/metronome/stage_live.c port/metronome/scene_machine.c core/board.c core/link.c
 *       core/beat.c core/scene.c core/show.c core/player.c -lm -o build/test_stage && build/test_stage
 */
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "board_port.h"
#include "stage.h"

#define BLOCK 256u /* samples the DAC takes at once, half of its DMA buffer */
#define BEAT 11025u /* 120 BPM */

static int failures;
static board_t board;
static int16_t ring[BOARD_CAP];
static uint32_t now_ms, dac_samples;
static uint32_t sent, total; /* samples the App has sent, and has in all */
static bool talking;         /* the App is there and streams */
static uint32_t last_tx_ms;  /* when it last sent a frame */

/** The scenes in the order they came, as letters: B R H D O. */
static char path[64];
static uint32_t beats_seen, last_beat, dance_ms;
static stage_t stage;

/* The three calls stage_live.c makes into the port. */
const board_t *board_port_state(void) { return &board; }
uint32_t board_port_played(void) { return board_played(&board, 0); }
bool board_port_press(void) { return board_pause(&board); }

/** @brief Records a failed check. @param ok condition @param what label */
static void check(int ok, const char *what)
{
    if (!ok) {
        failures++;
        printf("FAIL %s (path %s)\n", what, path);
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
    last_tx_ms = now_ms;
}

/** @brief START and the Beat map of a song of the given length at 120 BPM in 4/4. */
static void app_starts(uint32_t samples)
{
    uint8_t p[24] = {0}, map[LINK_MAX_PAYLOAD];
    const uint32_t beats = samples / BEAT + 1;
    link_wr_u32(p, BOARD_RATE);
    p[4] = 16;
    p[5] = 4;
    link_wr_u32(p + 8, samples);
    link_wr_u32(p + 12, beats);
    memcpy(p + 20, "NHAC", 4);
    app_sends(LINK_START, p, sizeof p);
    for (uint32_t i = 0; i < beats; i++)
        link_wr_u32(map + 4 * i, i * BEAT);
    app_sends(LINK_BEATS, map, (uint16_t)(4 * beats));
    total = samples;
    sent = 0;
}

/** @brief The App streams PCM up to the Credit, and says HELLO after a second without a frame. */
static void app_talks(void)
{
    static uint8_t pcm[LINK_MAX_PAYLOAD];
    if (now_ms - last_tx_ms >= 1000)
        app_sends(LINK_HELLO, NULL, 0);
    while (sent < total && sent * 2u < link_credit(&board.link)) {
        uint32_t n = link_credit(&board.link) / 2u - sent;
        if (n > sizeof pcm / 2)
            n = sizeof pcm / 2;
        if (n > total - sent)
            n = total - sent;
        app_sends(LINK_PCM, pcm, (uint16_t)(2 * n));
        sent += n;
    }
}

/** @brief Runs the interrupts for ms, then looks once, as after a drawing that took that long. */
static void draw(uint32_t ms)
{
    static int16_t out[BLOCK];
    static uint8_t frame[BOARD_FRAME_BYTES];
    for (; ms > 0; ms--) {
        now_ms++;
        if (talking)
            app_talks();
        while (dac_samples < (uint64_t)now_ms * BOARD_RATE / 1000) {
            board_render(&board, out, BLOCK);
            dac_samples += BLOCK;
        }
        board_poll(&board, now_ms, board_port_played(), frame);
    }
    stage_look(now_ms, &stage);
    const size_t n = strlen(path);
    const char letter = "BRHDO"[stage.scene];
    if ((n == 0 || path[n - 1] != letter) && n + 1 < sizeof path)
        path[n] = letter;
    if (stage.dance_ms)
        dance_ms = stage.dance_ms;
    if (stage.beat && stage.at.beat != last_beat) {
        beats_seen++;
        last_beat = stage.at.beat;
    }
}

/** @brief Draws for at least ms. */
static void run(uint32_t ms)
{
    for (const uint32_t end = now_ms + ms; now_ms < end;)
        draw(34);
}

/** @brief A fresh Board, a fresh stage. */
static void power_on(void)
{
    now_ms = dac_samples = sent = total = last_tx_ms = 0;
    talking = false;
    memset(path, 0, sizeof path);
    beats_seen = dance_ms = 0;
    last_beat = UINT32_MAX;
    board_init(&board, ring);
    stage_init(0);
}

/** @brief A whole song: asleep, awake, the Hole for 3 s, the Dance to the end, awake again. */
static void test_song(void)
{
    power_on();
    run(500);
    check(stage.scene == SCENE_BEGIN && !stage.beat, "asleep without an App");
    talking = true;
    run(1100);
    check(stage.scene == SCENE_READY, "HELLO wakes the cat");
    app_starts(220500); /* 10 s */
    run(1000);
    check(stage.scene == SCENE_HOLE && strcmp(stage.tag, "NHAC") == 0, "the Hole with the Song tag");
    check(stage.arc_q16 > 0, "the ring fills");
    run(1700);
    check(stage.scene == SCENE_HOLE, "the Hole lasts 3 s");
    run(9000);
    check(stage.scene == SCENE_DANCE && stage.meter == 4 && stage.bpm == 120, "the Dance at 120 BPM");
    run(1500);
    check(stage.scene == SCENE_OUTRO && stage.meter == 4 && strcmp(stage.tag, "NHAC") == 0,
          "the Outro keeps the song's Meter and tag");
    run(4000);
    check(strcmp(path, "BRHDOR") == 0, "scenes of a whole song");
    check(beats_seen == 20, "20 beats in 10 s");
    check(dance_ms > 9900 && dance_ms < 10100, "the Dance lasts as long as the song");
}

/** @brief USER in the Dance: the picture stands still, and goes on from there. */
static void test_pause(void)
{
    power_on();
    talking = true;
    run(1100);
    check(!stage_press(now_ms), "USER does nothing in Ready");
    app_starts(220500);
    run(6000);
    check(stage_press(now_ms), "USER pauses");
    draw(34);
    const uint32_t t = stage.t_ms, beat = stage.at.beat;
    check(stage.paused && stage.still, "paused");
    run(2000);
    check(stage.scene == SCENE_DANCE && stage.t_ms - t <= 1 && stage.at.beat == beat, "it stands still");
    check(stage_press(now_ms), "USER plays on");
    run(1000);
    check(!stage.paused && stage.at.beat > beat, "it goes on");
    run(10500);
    check(strcmp(path, "BRHDOR") == 0, "scenes with a pause");
    check(beats_seen == 20, "no beat lost to the pause");
}

/** @brief STOP in the Hole and in the Dance; a new song straight after an old one. */
static void test_stop(void)
{
    power_on();
    talking = true;
    run(1100);
    /* The App says STOP right after it connects, in case an old song still plays: there is none. */
    app_sends(LINK_STOP, NULL, 0);
    run(500);
    check(strcmp(path, "BR") == 0 && board.state == BOARD_IDLE && board.songs == 0, "STOP in Ready changes nothing");
    app_starts(220500);
    run(1000);
    app_sends(LINK_STOP, NULL, 0);
    total = sent = 0;
    run(500);
    check(strcmp(path, "BRHR") == 0, "STOP in the Hole");
    app_starts(220500);
    run(5000);
    app_sends(LINK_STOP, NULL, 0);
    total = sent = 0;
    run(500);
    check(strcmp(path, "BRHRHDR") == 0, "STOP in the Dance");
    /* Both inside one drawing: the look after it must still see both. */
    app_starts(220500);
    run(5000);
    app_sends(LINK_STOP, NULL, 0);
    app_starts(220500);
    draw(34);
    check(stage.scene == SCENE_HOLE && stage.began, "STOP and START within one drawing");
    run(4000);
    check(stage.scene == SCENE_DANCE, "the second song dances");
    /* The next song does not wait for the nap to end. */
    run(10000);
    check(stage.scene == SCENE_OUTRO, "the second song ends");
    app_starts(220500);
    draw(34);
    check(stage.scene == SCENE_HOLE && stage.t_ms == 0, "START cuts the Outro short");
}

/** @brief The cable comes out: asleep once the buffer is empty, awake with the next HELLO. */
static void test_unplug(void)
{
    static const struct {
        bool song;       /* a song has started */
        uint32_t stream; /* and the App has streamed it for this long, ms */
        const char *want;
    } cases[] = {
        {false, 0, "BRBR"},
        {true, 0, "BRHBR"},     /* nothing to play: straight from the Hole to sleep */
        {true, 1000, "BRHDBR"}, /* a full buffer still plays out, even from the Hole */
        {true, 5000, "BRHDBR"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        power_on();
        talking = true;
        run(1100);
        if (cases[i].song)
            app_starts(661500);
        if (cases[i].stream)
            run(cases[i].stream);
        talking = false;
        run(6500);
        check(stage.scene == SCENE_BEGIN, "asleep without the cable");
        talking = true;
        total = sent = 0;
        run(1100);
        check(strcmp(path, cases[i].want) == 0, "scenes of an unplug");
    }
}

/** @brief The page is loaded again in the middle of a song: HELLO, STOP, and a new song. */
static void test_reload(void)
{
    power_on();
    talking = true;
    run(1100);
    app_starts(661500);
    run(5000);
    talking = false;
    run(2000);
    check(stage.scene == SCENE_DANCE && stage.still, "the old song has run dry");
    app_sends(LINK_HELLO, NULL, 0);
    app_sends(LINK_STOP, NULL, 0);
    talking = true;
    total = sent = 0;
    run(100);
    check(stage.scene == SCENE_READY && !stage.still, "Ready again");
    app_starts(220500);
    run(4000);
    check(strcmp(path, "BRHDRHD") == 0, "the new song plays");
}

/** @brief Runs every group. @return 0 when all pass */
int main(void)
{
    test_song();
    test_pause();
    test_stop();
    test_unplug();
    test_reload();
    puts(failures ? "stage tests FAILED" : "all stage tests passed");
    return failures != 0;
}
