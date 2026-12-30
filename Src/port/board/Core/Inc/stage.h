/**
 * @file stage.h
 * @brief What the LCD has to show now, whoever decides it.
 *
 * The screen task (screen.c) draws a stage_t and never asks where it came from. Two files can answer,
 * and one define picks the one that is compiled:
 *   stage_live.c  the App, over the Link (the product);
 *   stage_demo.c  with STAGE_DEMO: the script in Src/port/metronome, for a kit without an App.
 */
#ifndef STAGE_H
#define STAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "beat.h"
#include "scene.h"

/** One look at the stage. */
typedef struct {
    scene_t scene;
    uint32_t t_ms;     /* time in this scene; stands still while the song is paused */
    bool began;        /* a scene or a song began since the last look */
    bool paused;       /* USER stopped the song */
    bool still;        /* the song should sound but does not: a pause, or an empty Playout buffer */
    bool beat;         /* at holds a beat position */
    beat_pos_t at;
    uint8_t meter;     /* picks the Dance; 0 when unknown */
    uint16_t arc_q16;  /* the Hole's ring */
    const char *tag;   /* Song tag, "" for none */
    uint32_t song;     /* goes up with every song */
    uint32_t bpm;      /* tempo of its first beat, for the statistics */
    uint32_t dance_ms; /* length of the Dance that began == true has just ended, else 0 */
} stage_t;

/** @brief True once a Dance fills the screen: the iris it opens with is out of the way. */
static inline bool stage_dance_open(const stage_t *s)
{
    return s->scene == SCENE_DANCE && s->t_ms >= SCENE_RELEASE_MS;
}

/** @brief Opens in Begin at tick now_ms. */
void stage_init(uint32_t now_ms);

/** @brief Moves the scene if something happened, then says what to show at now_ms. */
void stage_look(uint32_t now_ms, stage_t *out);

/** @brief One press of USER (F7); false, having done nothing, unless a song sounds or is paused. */
bool stage_press(uint32_t now_ms);

#endif
