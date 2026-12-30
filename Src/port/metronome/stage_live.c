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

/** What the scene machine has to know of the Board. */
typedef struct {
    bool linked;
    uint32_t songs;
    uint8_t state; /* board_state_t */
} news_t;

/** What the scene machine has been told so far, and where the scene stands. */
static struct {
    news_t told;
    scene_t scene;
    uint32_t since_ms, last_ms;
    uint32_t cursor;
} seen;

/** @brief The Board now, in one consistent picture: a frame may arrive between two of these reads. */
static news_t read_news(const board_t *b)
{
    news_t n;
    do {
        n = (news_t){.linked = b->linked, .songs = b->songs, .state = b->state};
    } while (n.songs != b->songs || n.linked != b->linked || n.state != b->state);
    return n;
}

/** @brief The next event between what was told and what the Board is now; EV_COUNT for none. */
static scene_event_t next_event(const news_t *now)
{
    news_t *told = &seen.told;
    /* The Link comes first: without it there is no song. */
    if (told->linked != now->linked) {
        told->linked = now->linked;
        told->state = BOARD_IDLE;
        return now->linked ? EV_HELLO : EV_SILENT;
    }
    if (!now->linked)
        return EV_COUNT;
    /* Another song: leave the old one first, if it was still on stage. */
    if (told->songs != now->songs) {
        if (told->state != BOARD_IDLE && told->state != BOARD_DONE) {
            told->state = BOARD_IDLE;
            return EV_STOP;
        }
        told->songs = now->songs;
        told->state = BOARD_LOADING;
        return EV_START;
    }
    /* The same song, step by step, even when it is two steps further by now. */
    if (now->state == BOARD_IDLE && told->state != BOARD_IDLE) {
        told->state = BOARD_IDLE;
        return EV_STOP;
    }
    if (told->state == BOARD_LOADING && now->state != BOARD_LOADING) {
        told->state = BOARD_PLAYING;
        return EV_PLAYING;
    }
    if (told->state == BOARD_PLAYING && now->state == BOARD_DONE) {
        told->state = BOARD_DONE;
        return EV_DONE;
    }
    return EV_COUNT;
}

/** @brief Tells the scene machine of e; a scene that follows from it begins at now_ms. */
static void tell(scene_event_t e, uint32_t now_ms, stage_t *out)
{
    const scene_t from = seen.scene;
    seen.scene = scene_next(from, e);
    if (seen.scene == from)
        return;
    if (from == SCENE_DANCE)
        out->dance_ms = now_ms - seen.since_ms;
    seen.since_ms = now_ms;
    seen.cursor = 0;
    out->began = true;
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
    const news_t now = read_news(b);
    *out = (stage_t){0};

    /* All that happened since the last look, in order. The Outro is the one scene that ends by itself. */
    for (scene_event_t e; (e = next_event(&now)) != EV_COUNT;)
        tell(e, now_ms, out);
    if (seen.scene == SCENE_OUTRO && now_ms - seen.since_ms >= SCENE_OUTRO_MS)
        tell(EV_OUTRO_DONE, now_ms, out);

    /* A pause stops the scene's clock, so an opening iris waits half open. */
    out->paused = now.state == BOARD_PAUSED;
    if (out->paused)
        seen.since_ms += now_ms - seen.last_ms;
    seen.last_ms = now_ms;

    out->scene = seen.scene;
    out->t_ms = now_ms - seen.since_ms;
    out->still = out->paused || (now.state == BOARD_PLAYING && b->starved);
    out->meter = b->meter;
    out->tag = b->tag;
    out->song = now.songs;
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
