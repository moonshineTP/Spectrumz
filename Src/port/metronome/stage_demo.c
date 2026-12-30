/**
 * @file stage_demo.c
 * @brief The stage as the script of demo.c directs it, for a kit without an App (see stage.h).
 *        Built with STAGE_DEMO only.
 */
#ifdef STAGE_DEMO

#include "stage.h"

#include "demo.h"

static demo_t demo;
static uint32_t songs; /* Dances begun */

/** @brief Opens in Begin (see stage.h). */
void stage_init(uint32_t now_ms)
{
    demo_start(&demo, now_ms);
}

/** @brief Follows the script (see stage.h). */
void stage_look(uint32_t now_ms, stage_t *out)
{
    const scene_t was = demo.scene;
    *out = (stage_t){0};
    /* While it moves, the numbers of the song that just ended are still wanted. */
    out->bpm = demo_songs[demo.song].bpm;
    out->song = songs;
    out->began = demo_tick(&demo, now_ms);
    if (out->began && was == SCENE_DANCE) {
        out->dance_ms = DEMO_DANCE_MS;
        songs += 1;
    }
    out->scene = demo.scene;
    out->t_ms = (demo.paused ? demo.pause_ms : now_ms) - demo.since_ms;
    out->paused = out->still = demo.paused;
    out->meter = demo_songs[demo.song].meter;
    out->tag = demo_songs[demo.song].tag;
    /* The script has no stream, so its buffer counts as full and time alone fills the ring. */
    out->arc_q16 = scene_ring_q16(out->t_ms, 1, 1);
    out->beat = demo_beat(&demo, now_ms, &out->at);
}

/** @brief USER stops the metronome or lets it go on (see stage.h). */
bool stage_press(uint32_t now_ms)
{
    return demo_pause(&demo, now_ms);
}

#endif
