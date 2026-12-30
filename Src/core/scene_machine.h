/**
 * @file scene_machine.h
 * @brief The Board scene machine (docs/scenes.md, "Board scene machine"): which Scene follows
 *        which event. Pure logic, no hardware, so the final firmware can feed it Link events.
 */
#ifndef SCENE_MACHINE_H
#define SCENE_MACHINE_H

#include "scene.h"

/** What can happen to the Board, from the App or from the Playout buffer. */
typedef enum {
    EV_HELLO,   /* the App said HELLO: Connect, or its keep-alive */
    EV_START,   /* the App sent START: Nạp Spectrumz */
    EV_PLAYING, /* sound starts: the Hole's minimum time and the buffer are both done */
    EV_STOP,    /* the App sent STOP: Dừng */
    EV_DONE,    /* the last sample sounded: the Outro begins */
    EV_SILENT,  /* no frame from the App for 3 s; in Dance, raised once the buffer has played out */
    EV_OUTRO_DONE, /* SCENE_OUTRO_MS have gone by in the Outro */
    EV_COUNT
} scene_event_t;

/** @brief The Scene that follows event e in Scene s; s itself when e does not move it. */
scene_t scene_next(scene_t s, scene_event_t e);

#endif
