/**
 * @file stage_live.c
 * @brief The stage as the App directs it: turns the state of the Link into the events of the
 *        scene machine, and the Play position into beats (see stage.h).
 *
 * It compares the Board's state with what it saw last, instead of being told of each change: a
 * drawing can take 34 ms, and several messages may arrive meanwhile. So no event gets lost.
 */
#ifndef STAGE_DEMO

#include "stage.h"

#include <string.h>

#include "board.h"
#include "board_port.h"

/** What the scene machine has been told so far, and where the scene stands. */
static struct {
    scene_t scene;
    uint32_t since_ms, last_ms;
    bool linked;
    uint32_t songs;
    uint8_t state; /* board_state_t */
    uint32_t cursor;
} seen;

/** @brief The next event between what was seen and what the Board is now; EV_COUNT for none. */
static scene_event_t next_event(bool linked, uint32_t songs, uint8_t state)
{
    /* The Link comes first: without it there is no song. */
    if (seen.linked != linked) {
        seen.linked = linked;
        seen.state = BOARD_IDLE;
        return linked ? EV_HELLO : EV_SILENT;
    }
    if (!linked)
        return EV_COUNT;
    /* Another song: leave the old one first, if it was still on stage. */
    if (seen.songs != songs) {
        if (seen.state != BOARD_IDLE && seen.state != BOARD_DONE) {
            seen.state = BOARD_IDLE;
            return EV_STOP;
        }
        seen.songs = songs;
        seen.state = BOARD_LOADING;
        return EV_START;
    }
    /* The same song, step by step, even when it is two steps further by now. */
    if (state == BOARD_IDLE && seen.state != BOARD_IDLE) {
        seen.state = BOARD_IDLE;
        return EV_STOP;
    }
    if (seen.state == BOARD_LOADING && state != BOARD_LOADING) {
        seen.state = BOARD_PLAYING;
        return EV_PLAYING;
    }
    if (seen.state == BOARD_PLAYING && state == BOARD_DONE) {
        seen.state = BOARD_DONE;
        return EV_DONE;
    }
    return EV_COUNT;
}

/** @brief Opens in Begin (see stage.h). */
void stage_init(uint32_t now_ms)
{
    /* No App, no song, and the scene machine in Begin. */
    memset(&seen, 0, sizeof seen);
    seen.since_ms = seen.last_ms = now_ms;
}

/** @brief Follows the Board (see stage.h). */
void stage_look(uint32_t now_ms, stage_t *out)
{
    const board_t *b = board_port_state();
    *out = (stage_t){0};
    /* One consistent picture: a frame may arrive between two of these reads. */
    bool linked;
    uint32_t songs;
    uint8_t state;
    do {
        songs = b->songs;
        linked = b->linked;
        state = b->state;
    } while (songs != b->songs || linked != b->linked || state != b->state);

    for (scene_event_t e; (e = next_event(linked, songs, state)) != EV_COUNT;) {
        const scene_t from = seen.scene;
        seen.scene = scene_next(from, e);
        if (seen.scene == from)
            continue;
        if (from == SCENE_DANCE)
            out->dance_ms = now_ms - seen.since_ms;
        seen.since_ms = now_ms;
        seen.cursor = 0;
        out->began = true;
    }

    /* The Outro is the one scene that ends by itself. */
    if (seen.scene == SCENE_OUTRO && now_ms - seen.since_ms >= SCENE_OUTRO_MS) {
        seen.scene = scene_next(SCENE_OUTRO, EV_OUTRO_DONE);
        seen.since_ms = now_ms;
        out->began = true;
    }

    /* A pause stops the scene's clock, so an opening iris waits half open. */
    out->paused = state == BOARD_PAUSED;
    if (out->paused)
        seen.since_ms += now_ms - seen.last_ms;
    seen.last_ms = now_ms;

    out->scene = seen.scene;
    out->t_ms = now_ms - seen.since_ms;
    out->still = out->paused || (state == BOARD_PLAYING && b->starved);
    out->meter = b->meter;
    out->tag = b->tag;
    out->song = songs;
    /* A song shorter than the buffer fills the ring when all of it is here. */
    const uint32_t full = b->link.total < BOARD_CAP ? b->link.total : BOARD_CAP;
    out->arc_q16 = scene_ring_q16(out->t_ms, link_buffered(&b->link), full);
    if (b->mark_count >= 2)
        out->bpm = (60u * BOARD_RATE + (b->marks[1] - b->marks[0]) / 2u) / (b->marks[1] - b->marks[0]);
    if (seen.scene == SCENE_DANCE)
        out->beat = board_beat(b, board_port_played(), &seen.cursor, &out->at);
}

/** @brief USER pauses the sound itself; the App learns it from the next STATUS (see stage.h). */
bool stage_press(uint32_t now_ms)
{
    (void)now_ms;
    return board_port_press();
}

#endif
