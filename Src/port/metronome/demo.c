/**
 * @file demo.c
 * @brief The scripted events and the metronome (see demo.h). Pure logic, tested on the PC.
 */
#include "demo.h"

#ifdef DEMO_MEASURE
const demo_song_t demo_songs[DEMO_SONGS] = {{2, 120, "FUNK"}, {3, 60, "RAY"}, {4, 180, "PURR"},
                                             {5, 100, "LILY"}, {6, 120, "SEA"}, {7, 105, "ROSE"}};
#else
const demo_song_t demo_songs[DEMO_SONGS] = {{2, 100, "FUNK"}, {3, 90, "RAY"}, {4, 120, "PURR"},
                                             {5, 100, "LILY"}, {6, 150, "SEA"}, {7, 140, "ROSE"}};
#endif

/** One line of the script: how long a scene stays, and the event that then ends it. */
static const struct {
    uint32_t ms;
    scene_event_t event;
} SCRIPT[] = {
    [SCENE_BEGIN] = {DEMO_BEGIN_MS, EV_HELLO},
    [SCENE_READY] = {DEMO_READY_MS, EV_START},
    [SCENE_HOLE] = {SCENE_HOLE_MIN_MS, EV_PLAYING},
    [SCENE_DANCE] = {DEMO_DANCE_MS, EV_DONE},
    [SCENE_OUTRO] = {SCENE_OUTRO_MS, EV_OUTRO_DONE},
};

/** @brief Lays the current song's Beat marks: one every 60 / BPM s, from sample 0. */
static void lay_marks(demo_t *d)
{
    /* Exact for every tempo in demo_songs, so each beat holds the same number of Flips. */
    for (uint32_t i = 0; i < DEMO_MARKS; ++i)
        d->marks[i] = i * (DEMO_FS * 60u / demo_songs[d->song].bpm);
    d->cursor = 0;
}

/** @brief Starts the script in Begin (see demo.h). */
void demo_start(demo_t *d, uint32_t now_ms)
{
    d->scene = SCENE_BEGIN;
    d->since_ms = d->song_ms = now_ms;
    d->song = 0;
    d->paused = false;
    lay_marks(d);
}

/** @brief Raises the event that is due, if any (see demo.h). */
bool demo_tick(demo_t *d, uint32_t now_ms)
{
    if (d->paused)
        return false;
    const uint32_t stay = SCRIPT[d->scene].ms;
    if (now_ms - d->song_ms < stay)
        return false;
    d->song_ms += stay;
#ifdef DEMO_HOLD_DANCE
    /* Measuring: the next song starts, the Dance goes on. */
    if (d->scene == SCENE_DANCE) {
        d->song = (d->song + 1u) % DEMO_SONGS;
        lay_marks(d);
        return true;
    }
#endif
    /* The scene machine decides; the script only says when. Adding the planned time instead of
     * taking now_ms keeps a late call from pushing the whole script back. */
    const scene_t from = d->scene;
    d->scene = scene_next(from, SCRIPT[from].event);
    d->since_ms = d->song_ms;
    /* The next song comes up in Ready, so the Outro still shows the bar dots and the tag of the one
     * that ended. */
    if (from == SCENE_OUTRO) {
        d->song = (d->song + 1u) % DEMO_SONGS;
        lay_marks(d);
    }
    return d->scene != from;
}

/** @brief Pauses the music, or plays on (see demo.h). */
bool demo_pause(demo_t *d, uint32_t now_ms)
{
    if (d->scene != SCENE_DANCE)
        return false;
    if (d->paused) {
        /* Every clock moves on by the length of the pause, so the beat goes on where it stopped. */
        d->song_ms += now_ms - d->pause_ms;
        d->since_ms += now_ms - d->pause_ms;
    }
    d->paused = !d->paused;
    d->pause_ms = now_ms;
    return true;
}

/** @brief Where the metronome stands (see demo.h). */
bool demo_beat(demo_t *d, uint32_t now_ms, beat_pos_t *out)
{
    if (d->scene != SCENE_DANCE)
        return false;
    if (d->paused)
        now_ms = d->pause_ms;
    /* The song's own clock, in samples; the core's beat_locate applies the Flip rule. */
    const beat_map_t map = {d->marks, DEMO_MARKS, DEMO_FS, demo_songs[d->song].meter, 0};
    const uint32_t n = (uint32_t)((uint64_t)(now_ms - d->song_ms) * DEMO_FS / 1000u);
    return beat_locate(&map, n, &d->cursor, out);
}
