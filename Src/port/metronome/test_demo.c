/**
 * @file test_demo.c
 * @brief PC test of the scene machine and the demo script: build.py --test compiles and runs it.
 */
#include <stdio.h>

#include "demo.h"
#include "input.h"

static int failed;

/** @brief Counts and prints a failed check. */
static void check(bool ok, const char *what, int a, int b)
{
    if (!ok) {
        ++failed;
        printf("FAIL %s (%d, %d)\n", what, a, b);
    }
}

/** @brief Every (scene, event) pair against the diagram in docs/scenes.md. */
static void test_machine(void)
{
    /* Rows: scene now. Columns: HELLO, START, PLAYING, STOP, DONE, SILENT, OUTRO_DONE. Letters: next
     * scene. */
    static const char NAMES[] = "BRHDO";
    static const char *const WANT[5] = {
        "RBBBBBB", /* Begin: only HELLO wakes it */
        "RHRRRBR", /* Ready: START, or a lost Link */
        "HHDRHBH", /* Hole: sound, Dừng, or a lost Link */
        "DDDROBD", /* Dance: Dừng, the end of the song, or a lost Link */
        "OHOOOBR", /* Outro: its time, the next song, or a lost Link */
    };
    for (int s = 0; s < 5; ++s)
        for (int e = 0; e < EV_COUNT; ++e)
            check(NAMES[scene_next((scene_t)s, (scene_event_t)e)] == WANT[s][e], "scene_next", s, e);
}

/** @brief Every song has whole-sample beats and fills the Dance with whole bars. */
static void test_songs(void)
{
    for (int i = 0; i < DEMO_SONGS; ++i) {
        const uint32_t bpm = demo_songs[i].bpm, beats = DEMO_DANCE_MS / 1000u * bpm / 60u;
        check(DEMO_FS * 60u % bpm == 0 && bpm <= DEMO_MAX_BPM, "exact beat", i, (int)bpm);
        check(DEMO_DANCE_MS / 1000u * bpm % 60u == 0 && beats % demo_songs[i].meter == 0, "whole bars", i, (int)beats);
    }
}

/** @brief Counts the Flips of one song's worth of metronome; index numbers must have no hole. */
static void count_flips(demo_t *d, uint32_t now_ms, uint32_t *next)
{
    beat_pos_t p;
    const bool on = demo_beat(d, now_ms, &p);
    check(on == (d->scene == SCENE_DANCE), "metronome on", d->scene, (int)(now_ms - d->song_ms));
    if (!on)
        return;
    const uint32_t index = p.beat * p.flips + p.flip;
    check(p.bar_beat == p.beat % demo_songs[d->song].meter, "Meter", (int)d->song, p.bar_beat);
    check(index + 1 == *next || index == *next, "no skipped Flip", (int)index, (int)*next);
    if (index == *next)
        ++*next;
}

/** @brief The Flip rule: ceil(60 f / BPM) per beat, never below 6 a second (N4). */
static void check_song(uint32_t song, uint32_t flips)
{
    const uint32_t bpm = demo_songs[song].bpm, k = (360u + bpm - 1u) / bpm;
    check(flips == k * DEMO_DANCE_MS / 1000u * bpm / 60u, "Flips per song", (int)song, (int)flips);
    check(flips * 1000u >= 6u * DEMO_DANCE_MS, "N4", (int)song, (int)flips);
}

/** @brief Runs the script from start_ms in steps of step_ms and checks scenes, times and Flips. */
static void test_script(uint32_t start_ms, uint32_t step_ms)
{
    static const uint32_t STAY[5] = {DEMO_BEGIN_MS, DEMO_READY_MS, SCENE_HOLE_MIN_MS, DEMO_DANCE_MS, SCENE_OUTRO_MS};
    demo_t d;
    demo_start(&d, start_ms);
    uint32_t entered = 0, songs = 0, flips = 0;
    scene_t was = SCENE_BEGIN;
    /* One full round of songs and the wrap to the first. */
    for (uint32_t t = 0; songs < DEMO_SONGS + 1; t += step_ms) {
        if (demo_tick(&d, start_ms + t)) {
            /* A scene, or a song of the hold build, lasts its planned time, within one step. */
            check(t - entered + step_ms > STAY[was] && t - entered < STAY[was] + 2 * step_ms,
                  "stay", was, (int)(t - entered));
#ifdef DEMO_HOLD_DANCE
            const scene_t after_dance = SCENE_DANCE, last = SCENE_DANCE;
#else
            const scene_t after_dance = SCENE_OUTRO, last = SCENE_OUTRO;
#endif
            const scene_t want = was == SCENE_DANCE ? after_dance : was == SCENE_OUTRO ? SCENE_READY : (scene_t)(was + 1);
            check(d.scene == want, "order", was, d.scene);
            if (was == SCENE_DANCE)
                check_song(songs % DEMO_SONGS, flips);
            /* The song stays the same through the Outro, for its bar dots and its tag. */
            songs += was == last;
            check(d.song == songs % DEMO_SONGS, "song", (int)songs, (int)d.song);
            was = d.scene;
            entered = t;
            flips = 0;
        }
        count_flips(&d, start_ms + t, &flips);
    }
}

/** @brief A pause of any length changes no Flip and moves the song's end by exactly its length. */
static void test_pause(void)
{
    demo_t d;
    demo_start(&d, 0);
    demo_pause(&d, 5);
    check(!d.paused, "no pause outside the Dance", 0, 0);
    uint32_t t = 0, flips = 0;
    while (d.scene != SCENE_DANCE)
        demo_tick(&d, ++t);
    const uint32_t begun = t;
    /* Pause 3,210 ms into the Dance for 7,777 ms. */
    for (bool more = true; more; ++t) {
        if (t == begun + 3210u || t == begun + 3210u + 7777u)
            demo_pause(&d, t);
        more = !demo_tick(&d, t);
        if (more)
            count_flips(&d, t, &flips);
    }
    check(t - 1 - begun == DEMO_DANCE_MS + 7777u, "song's end after a pause", (int)(t - 1 - begun), 0);
    check_song(0, flips);
}

/** @brief Twenty presses with bouncing contacts: ten pauses, ten resumes, and no Flip lost. */
static void test_presses(void)
{
    demo_t d;
    button_t b = {0};
    demo_start(&d, 0);
    uint32_t t = 0, flips = 0, pauses = 0, resumes = 0, presses = 0;
    while (d.scene != SCENE_DANCE)
        demo_tick(&d, ++t);
    const uint32_t begun = t;
    for (bool more = true; more; ++t) {
        /* A press every 311 ms, 90 ms long; the contact chatters for 9 ms at both ends. */
        const uint32_t s = t - begun, in = s % 311u;
        const bool pressing = s / 311u >= 1 && s / 311u <= 20;
        const bool raw = pressing && in < 99u && ((in >= 9u && in < 90u) || in % 3u == 0);
        if (button_step(&b, raw, 1)) {
            ++presses;
            check(demo_pause(&d, t), "press in Dance", (int)presses, 0);
            if (d.paused)
                ++pauses;
            else
                ++resumes;
        }
        more = !demo_tick(&d, t);
        if (more)
            count_flips(&d, t, &flips);
    }
    check(presses == 20 && pauses == 10 && resumes == 10, "20 presses", (int)pauses, (int)resumes);
    check_song(0, flips);
}

/** @brief Runs all checks; the exit code is the number of failures. */
int main(void)
{
    test_machine();
    test_songs();
    test_pause();
    test_presses();
    test_script(0, 1);
    test_script(0, 33);
    test_script(UINT32_MAX - 20000u, 7); /* across the 49.7-day tick wrap */
    printf(failed ? "%d checks failed\n" : "demo: all checks pass\n", failed);
    return failed != 0;
}
