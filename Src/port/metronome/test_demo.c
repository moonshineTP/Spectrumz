/**
 * @file test_demo.c
 * @brief PC test of the scene machine and the demo script: build.py --test compiles and runs it.
 */
#include <stdio.h>

#include "demo.h"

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
    /* Rows: scene now. Columns: HELLO, START, PLAYING, STOP, DONE, SILENT. Letters: next scene. */
    static const char NAMES[] = "BRHD";
    static const char *const WANT[4] = {
        "RBBBBB", /* Begin: only HELLO wakes it */
        "RHRRRB", /* Ready: START, or a lost Link */
        "HHDRHB", /* Hole: sound, Dừng, or a lost Link */
        "DDDRRB", /* Dance: Dừng, the end of the song, or a lost Link */
    };
    for (int s = 0; s < 4; ++s)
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

/** @brief Runs the script from start_ms in steps of step_ms and checks scenes, times and Flips. */
static void test_script(uint32_t start_ms, uint32_t step_ms)
{
    static const uint32_t STAY[4] = {DEMO_BEGIN_MS, DEMO_READY_MS, SCENE_HOLE_MIN_MS, DEMO_DANCE_MS};
    demo_t d;
    demo_start(&d, start_ms);
    uint32_t entered = 0, dances = 0, next = 0, flips = 0;
    scene_t was = SCENE_BEGIN;
    /* Four Dances: one full round of songs and the wrap to the first. */
    for (uint32_t t = 0; dances < 4; t += step_ms) {
        if (demo_tick(&d, start_ms + t)) {
            /* A scene lasts its planned time, give or take one step. */
            check(t - entered + step_ms > STAY[was] && t - entered < STAY[was] + 2 * step_ms,
                  "stay", was, (int)(t - entered));
            check(d.scene == (was == SCENE_DANCE ? SCENE_READY : (scene_t)(was + 1)), "order", was, d.scene);
            if (was == SCENE_DANCE) {
                /* The Flip rule: ceil(60 f / BPM) per beat, never below 6 a second (N4). */
                const uint32_t bpm = demo_songs[dances % DEMO_SONGS].bpm, k = (360u + bpm - 1u) / bpm;
                check(flips == k * DEMO_DANCE_MS / 1000u * bpm / 60u, "Flips per Dance", (int)dances, (int)flips);
                check(flips * 1000u >= 6u * DEMO_DANCE_MS, "N4", (int)dances, (int)flips);
                ++dances;
            }
            was = d.scene;
            entered = t;
            next = flips = 0;
        }
        /* In Dance the metronome always answers, on the right song, and skips no Flip. */
        beat_pos_t p;
        const bool on = demo_beat(&d, start_ms + t, &p);
        check(on == (d.scene == SCENE_DANCE), "metronome on", d.scene, (int)t);
        if (!on)
            continue;
        const uint32_t index = p.beat * p.flips + p.flip;
        check(p.bar_beat == p.beat % demo_songs[dances % DEMO_SONGS].meter, "Meter", (int)dances, p.bar_beat);
        check(index + 1 == next || index == next, "no skipped Flip", (int)index, (int)next);
        if (index == next) {
            ++next;
            ++flips;
        }
    }
}

/** @brief Runs all checks; the exit code is the number of failures. */
int main(void)
{
    test_machine();
    test_songs();
    test_script(0, 1);
    test_script(0, 33);
    test_script(UINT32_MAX - 20000u, 7); /* across the 49.7-day tick wrap */
    printf(failed ? "%d checks failed\n" : "demo: all checks pass\n", failed);
    return failed != 0;
}
