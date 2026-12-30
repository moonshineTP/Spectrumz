/**
 * @file demo.h
 * @brief The UC1 demo's stand-ins for the App and the music: a script that raises the events of
 *        the scene machine at fixed times, and a silent metronome for the Dance.
 *
 * Begin 6 s, then for ever: Ready 4 s, Hole 3 s, Dance 12 s, Outro 3.6 s. Each round takes the next
 * song, so the Meters 2 to 7 pass in 135.6 s. DEMO_MEASURE swaps the calm show tempos of the
 * first three for 120, 60 and 180 BPM, where the Flip rule gives exactly its floor of 6 a second
 * (criterion N4).
 * DEMO_HOLD_DANCE stays in the first Dance and plays the songs one after the other there.
 */
#ifndef DEMO_H
#define DEMO_H

#include <stdbool.h>
#include <stdint.h>

#include "beat.h"
#include "scene_machine.h"

#define DEMO_BEGIN_MS 6000u
#define DEMO_READY_MS 4000u
#define DEMO_DANCE_MS 12000u /* whole bars of every song in demo_songs */
#define DEMO_SONGS 6
#define DEMO_FS 22050u       /* the beat grid's unit, as in ADR 0003; every song's beat is a whole number */
#define DEMO_MAX_BPM 180u
#define DEMO_MARKS (DEMO_DANCE_MS / 1000u * DEMO_MAX_BPM / 60u + 1u) /* a closing mark included */

/** One "song": a Meter, which fixes the Dance, a tempo in beats of that Meter, and the Song tag. */
typedef struct {
    uint8_t meter;
    uint16_t bpm;
    const char *tag; /* the word the App gives its built-in song of this Meter (js/songtag.js) */
} demo_song_t;

/** One for each Meter the core dances: 2/4, 3/4, 4/4, 5/4, 6/8 and 7/8. */
extern const demo_song_t demo_songs[DEMO_SONGS];

typedef struct {
    scene_t scene;
    uint32_t since_ms;           /* tick at which the scene began */
    uint32_t song_ms;            /* tick at which the metronome started this song */
    uint32_t song;               /* index into demo_songs; moves on when an Outro ends */
    bool paused;                 /* the metronome stands still, since pause_ms */
    uint32_t pause_ms;
    uint32_t cursor;             /* beat_locate's place in marks */
    uint32_t marks[DEMO_MARKS];  /* the metronome's Beat marks for this song */
} demo_t;

/** @brief Starts the script in Begin at tick now_ms. */
void demo_start(demo_t *d, uint32_t now_ms);

/** @brief Raises the event that is due at now_ms, if any; returns true when a scene began or a
 *         song ended. */
bool demo_tick(demo_t *d, uint32_t now_ms);

/**
 * @brief One press of the USER button (F7): pauses the music, or plays on from the same beat.
 * @return false, having done nothing, outside the Dance.
 *
 * STUB for UC3: here only the metronome stops. The real Board will tell the App over the Link,
 * and stop asking for data, so that either end can halt the stream.
 */
bool demo_pause(demo_t *d, uint32_t now_ms);

/** @brief Where the metronome stands at now_ms; false outside the Dance. */
bool demo_beat(demo_t *d, uint32_t now_ms, beat_pos_t *out);

#endif
