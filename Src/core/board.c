/**
 * @file board.c
 * @brief The Board's half of the Link protocol (see board.h).
 */
#include "board.h"

#include <stdatomic.h>
#include <string.h>

/** Keeps the compiler from moving memory writes across a change of state: an interrupt may run
 *  between any two of them. One core, so no hardware barrier is needed. */
#define ORDER() atomic_signal_fence(memory_order_seq_cst)

/** @brief Starts idle in Begin (see board.h). */
void board_init(board_t *b, int16_t *ring)
{
    memset(b, 0, sizeof *b);
    link_init(&b->link, ring, BOARD_CAP);
}

/* ------------------------------------------------------------------ link context */

/** @brief True while the Board has a song that can still take marks and PCM. */
static bool has_song(const board_t *b)
{
    return b->state == BOARD_LOADING || b->state == BOARD_PLAYING || b->state == BOARD_PAUSED;
}

/** @brief Copies the letters and digits of a Song tag; the first other byte ends it, since the
 *         port looks each character up in a font table. */
static void take_tag(char *tag, const uint8_t *p)
{
    for (uint32_t i = 0; i < BOARD_TAG_BYTES; ++i) {
        if (!((p[i] >= 'A' && p[i] <= 'Z') || (p[i] >= '0' && p[i] <= '9')))
            return;
        tag[i] = (char)p[i];
    }
}

/** @brief START: forgets the old song, then waits for marks and PCM. */
static void on_start(board_t *b)
{
    const uint8_t *p = b->link.payload;
    if (b->link.len < BOARD_START_BYTES) {
        b->note = "START too short";
        return;
    }
    const uint32_t total = link_rd_u32(p + 8);
    if (link_rd_u32(p) != BOARD_RATE || p[4] != 16u || total == 0) {
        b->note = "START: not 22050 Hz 16-bit PCM";
        return;
    }
    /* Idle first: from here on the audio context leaves the buffer and the counters alone. */
    b->state = BOARD_IDLE;
    ORDER();
    link_stream_start(&b->link, total);
    b->mark_count = 0;
    b->meter = p[5] >= 2u && p[5] <= 7u ? p[5] : 0u;
    b->first_downbeat = link_rd_u32(p + 16);
    b->waited = 0;
    b->underruns = 0;
    b->starved = false;
    /* The Song tag is optional: 4 bytes padded with zeros. */
    memset(b->tag, 0, sizeof b->tag);
    if (b->link.len >= BOARD_START_BYTES + BOARD_TAG_BYTES)
        take_tag(b->tag, p + BOARD_START_BYTES);
    b->linked = true;
    b->songs += 1;
    ORDER();
    b->state = BOARD_LOADING;
    b->note = "START";
}

/** @brief BEATS: appends the marks. beat_locate() needs them ascending, so others are dropped. */
static void on_beats(board_t *b)
{
    uint32_t n = b->mark_count;
    for (uint32_t i = 0; i + 4u <= b->link.len; i += 4u) {
        const uint32_t mark = link_rd_u32(b->link.payload + i);
        if (n == BOARD_MARKS || (n > 0 && mark <= b->marks[n - 1])) {
            b->note = "BEATS: mark dropped";
            continue;
        }
        b->marks[n++] = mark;
    }
    /* Published last: a reader never sees a mark that is not there yet. */
    ORDER();
    b->mark_count = n;
}

/** @brief Acts on one frame (see board.h). */
void board_on_frame(board_t *b, uint32_t now_ms)
{
    /* Any valid frame proves the App is still there. */
    b->last_rx_ms = now_ms;
    switch (b->link.type) {
    case LINK_HELLO:
        /* Wakes the Board from Begin; everywhere else it is a keep-alive. */
        if (!b->linked)
            b->note = "Ready";
        b->linked = true;
        b->ack_due = true;
        break;
    case LINK_START:
        on_start(b);
        break;
    case LINK_BEATS:
        if (has_song(b))
            on_beats(b);
        break;
    case LINK_PCM:
        /* While paused too: PCM within the Credit already granted still has its place. */
        if (has_song(b) && link_pcm_write(&b->link, b->link.payload, b->link.len) < b->link.len / 2u)
            b->note = "PCM past the Credit";
        break;
    case LINK_STOP:
        b->state = BOARD_IDLE;
        ORDER();
        link_stream_start(&b->link, 0);
        b->mark_count = 0;
        b->note = "STOP";
        break;
    default:
        b->note = "unknown message";
    }
}

/* ------------------------------------------------------------------ audio context */

/** @brief Fills the next block (see board.h). */
void board_render(board_t *b, int16_t *out, uint32_t n)
{
    link_t *l = &b->link;
    /* The song is over once the block that held its last sample has played out. */
    if (b->state == BOARD_PLAYING && b->sounding.at + b->sounding.len >= l->total)
        b->state = BOARD_DONE;
    b->sounding = b->queued;

    /* Sound starts once 3 s of silence have played, a wait on the clock of the music. By then the
     * buffer has long been full; three quarters will do, because a frame lost on the way leaves a
     * hole that the App, out of Credit, never fills. */
    if (b->state == BOARD_LOADING) {
        const uint32_t full = l->total < l->cap ? l->total : l->cap;
        if (b->waited >= BOARD_HOLD && link_buffered(l) >= full - full / 4u)
            b->state = BOARD_PLAYING;
        else
            b->waited += n;
    }

    /* Take what is there; running short in the middle of a song is one Underrun. */
    uint32_t got = 0;
    b->queued.at = b->state == BOARD_PLAYING || b->state == BOARD_PAUSED ? l->rd : 0u;
    if (b->state == BOARD_PLAYING) {
        got = link_pcm_read(l, out, n);
        const bool starved = got < n && l->rd < l->total;
        if (starved && !b->starved)
            b->underruns += 1;
        b->starved = starved;
    }
    b->queued.len = got;

    /* Silence comes in as a 1 ms fade from the last sample, so a stop does not click. */
    int32_t level = got > 0 ? out[got - 1] : b->level;
    for (uint32_t i = got; i < n; ++i) {
        level = level * 15 / 16;
        out[i] = (int16_t)level;
    }
    b->level = (int16_t)level;
    ORDER();
    b->blocks += 1;
}

/* ------------------------------------------------------------------ main context */

/** @brief Pauses or plays on (see board.h). */
bool board_pause(board_t *b)
{
    if (b->state == BOARD_PLAYING) {
        b->state = BOARD_PAUSED;
        b->note = "USER: paused";
    } else if (b->state == BOARD_PAUSED) {
        b->state = BOARD_PLAYING;
        b->note = "USER: resumed";
    } else {
        return false;
    }
    return true;
}

/** @brief Builds HELLO_ACK in out; returns the frame's size. */
static size_t make_ack(uint8_t *out)
{
    uint8_t p[14] = {'S', 'P', 'Z', '1', (uint8_t)BOARD_VERSION, (uint8_t)(BOARD_VERSION >> 8)};
    link_wr_u32(p + 6, BOARD_CAP * 2u);
    link_wr_u32(p + 10, BOARD_RATE);
    return link_encode(out, LINK_HELLO_ACK, p, sizeof p);
}

/** @brief Builds STATUS in out; returns the frame's size. An idle Board grants no Credit. */
static size_t make_status(const board_t *b, uint32_t played, uint8_t *out)
{
    const bool live = b->state != BOARD_IDLE;
    uint8_t p[16] = {b->state, 0, (uint8_t)b->underruns, (uint8_t)(b->underruns >> 8)};
    link_wr_u32(p + 4, played);
    link_wr_u32(p + 8, live ? link_credit(&b->link) : 0u);
    link_wr_u32(p + 12, live ? link_buffered(&b->link) * 2u : 0u);
    return link_encode(out, LINK_STATUS, p, sizeof p);
}

/** @brief Liveness and the next frame to send (see board.h). */
size_t board_poll(board_t *b, uint32_t now_ms, uint32_t played, uint8_t *out)
{
    /* A silent App: drop any stream and show Begin, but play out what is buffered first. */
    if (b->linked && now_ms - b->last_rx_ms >= BOARD_SILENT_MS
        && (b->state != BOARD_PLAYING || link_buffered(&b->link) == 0)) {
        b->state = BOARD_IDLE;
        b->linked = false;
        b->note = "Link silent: Begin";
        played = 0;
    }
    /* An App closed while it was sending: the next one's HELLO must not vanish in that frame. */
    if (b->fed != b->link.fed) {
        b->fed = b->link.fed;
        b->fed_ms = now_ms;
    } else if (now_ms - b->fed_ms >= BOARD_CUT_MS && link_cut(&b->link)) {
        b->note = "Frame cut short, dropped";
    }
    if (out == NULL)
        return 0;

    if (b->ack_due) {
        b->ack_due = false;
        return make_ack(out);
    }
    if (now_ms - b->last_status_ms >= BOARD_STATUS_MS) {
        b->last_status_ms = now_ms;
        return make_status(b, played, out);
    }
    if (b->note != NULL) {
        const char *text = b->note;
        const size_t len = strlen(text);
        b->note = NULL;
        return link_encode(out, LINK_LOG, (const uint8_t *)text,
                           (uint16_t)(len < BOARD_NOTE_BYTES ? len : BOARD_NOTE_BYTES));
    }
    return 0;
}

/** @brief Play position (see board.h). */
uint32_t board_played(const board_t *b, uint32_t into)
{
    switch (b->state) {
    case BOARD_PLAYING:
    case BOARD_PAUSED:
        return b->sounding.at + (into < b->sounding.len ? into : b->sounding.len);
    case BOARD_DONE:
        return b->link.total;
    default:
        return 0;
    }
}

/** @brief Play position to beat (see board.h). */
bool board_beat(const board_t *b, uint32_t played, uint32_t *cursor, beat_pos_t *out)
{
    const uint32_t song = b->songs;
    const beat_map_t map = {b->marks, b->mark_count, BOARD_RATE, b->meter, b->first_downbeat};
    /* A START in the middle of the search rewrites the marks: then the answer is worthless. */
    return beat_locate(&map, played, cursor, out) && song == b->songs;
}
