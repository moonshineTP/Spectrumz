/**
 * @file scene_machine.c
 * @brief The transitions of docs/scenes.md, one case per Scene.
 */
#include "scene_machine.h"

/** @brief The Scene that follows event e in Scene s (see scene_machine.h). */
scene_t scene_next(scene_t s, scene_event_t e)
{
    switch (s) {
    case SCENE_BEGIN:
        /* Only a HELLO wakes the Board; everywhere else HELLO is a keep-alive. */
        return e == EV_HELLO ? SCENE_READY : s;
    case SCENE_READY:
        /* START opens the Hole; a lost Link puts the Board back to sleep. */
        return e == EV_START ? SCENE_HOLE : e == EV_SILENT ? SCENE_BEGIN : s;
    case SCENE_HOLE:
        /* Sound releases the Dance; Dừng cancels the load; a lost Link drops the stream. */
        return e == EV_PLAYING ? SCENE_DANCE : e == EV_STOP ? SCENE_READY
             : e == EV_SILENT ? SCENE_BEGIN : s;
    case SCENE_DANCE:
        /* The song ends and the cat goes to sleep, or Dừng cuts it short; a lost Link ends it after
         * the buffer has played out. */
        return e == EV_DONE ? SCENE_OUTRO : e == EV_STOP ? SCENE_READY
             : e == EV_SILENT ? SCENE_BEGIN : s;
    case SCENE_OUTRO:
        /* Time takes it to Ready; the next song or a lost Link does not wait for that. */
        return e == EV_OUTRO_DONE ? SCENE_READY : e == EV_START ? SCENE_HOLE
             : e == EV_SILENT ? SCENE_BEGIN : s;
    }
    return s;
}
