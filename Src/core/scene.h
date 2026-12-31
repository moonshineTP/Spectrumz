/**
 * @file scene.h
 * @brief The five Scenes (docs/scenes.md): shared constants, the transitions and the pure pose
 *        of Begin, Ready and the Outro. Pure logic, no hardware, shared by the Board and tests.
 *
 * Every port draws the Scenes from these numbers: the Board, the PC, and the App, which scales
 * the 240 x 320 layout and the ring ratios by its stage width.
 * scene_pose() returns where things are at a time, never how they look, so the parity vectors
 * (App/tests/gen_vectors.c) can pin it.
 *
 * Begin is asleep, Ready is awake (user, 29-12-2026). In Begin the body is still, only the head
 * nods, and a stream of z's rises from it into the title. In Ready the cat looks over its
 * shoulder and warms up in a light Hào Hứng. Both share one layout. The Outro ends a song on the
 * Dance stage: the cat stands, turns its back and sleeps, then the Hole takes the screen to Ready.
 *
 * Time: t_ms is milliseconds since the scene began. scene_pose() reduces it modulo a period
 * before any multiply, so every uint32_t is safe.
 */
#ifndef CORE_SCENE_H
#define CORE_SCENE_H

#include <stdbool.h>
#include <stdint.h>

#include "show.h"

typedef enum { SCENE_BEGIN, SCENE_READY, SCENE_HOLE, SCENE_DANCE, SCENE_OUTRO } scene_t;

/* Times in ms (docs/scenes.md "Hole timing", "Board LCD layout"). */
#define SCENE_HOLE_MIN_MS 3000u  /* the Hole lasts at least this long (user, 29-12-2026) */
#define SCENE_SPIRAL_MS 600u     /* Ready frame spirals into the hole */
#define SCENE_RELEASE_MS 400u    /* the iris opens onto Dance */

/* The Outro, after the last sample: the nap on the Dance stage, then a short Hole back to Ready. */
#define SCENE_OUTRO_TURN_MS 300u   /* the cat still faces us; then it turns its back and sleeps */
#define SCENE_OUTRO_SINK_MS 600u   /* from the turn on, the footer box takes this long to sink away */
#define SCENE_OUTRO_SLEEP_MS 2200u /* the nap ends here, the turn included */
#define SCENE_OUTRO_HOLE_MS 1400u  /* the spiral (SCENE_SPIRAL_MS), then the ring */
#define SCENE_OUTRO_FULL_MS 150u   /* the ring stays full this long before Ready */
#define SCENE_OUTRO_MS (SCENE_OUTRO_SLEEP_MS + SCENE_OUTRO_HOLE_MS)
#define SCENE_OUTRO_Z_DY (-57)     /* Begin's z path, lifted to the head of the Dance's bigger cat */

/* Begin, asleep: the z's and the nod. */
#define SCENE_Z_PERIOD_MS 1000u  /* a new z leaves the head every second */
#define SCENE_Z_FLIGHT_MS 2500u  /* so 2 or 3 are in the air; the wordmark's z appears at the first landing */
#define SCENE_Z_COUNT 3
#define SCENE_NOD_PERIOD_MS 3000u
#define SCENE_NOD_DROOP_MS 2000u /* the head sinks slowly, then comes back up in the last second */
#define SCENE_NOD_UP (-2)        /* head.y at the top and at the bottom of a nod, px; + is down */
#define SCENE_NOD_DOWN 4

/* Ready, awake and warming up: a light Hào Hứng on a synthetic 4/4 clock with no music. */
#define SCENE_IDLE_BPM 104u
#define SCENE_IDLE_METER 4u
#define SCENE_IDLE_ZOOM 2        /* the small cat of both scenes: 128 x 144 */
#define SCENE_RIG_NUM 1          /* show_rig speaks zoom-3 pixels: 2/3 would be the full Dance on the */
#define SCENE_RIG_DEN 2          /* small cat, and 1/2 keeps the warm-up lighter than that */
#define SCENE_IDLE_PERIOD_MS 30000u /* 13 bars, 10 nods and whole z cycles: every pose repeats */

/* Hole geometry as ratios of the stage width: the App scales by stage / SCENE_STAGE_W. */
#define SCENE_STAGE_W 240
#define SCENE_RING_R 48          /* ring centre line */
#define SCENE_RING_W 6
#define SCENE_INK_R 56           /* the hole's Ink disc */
#define SCENE_RIM_W 24           /* the iris's Ink rim while it opens */
#define SCENE_RIM_EDGE 2         /* the rim's Holly edge */
#define SCENE_SPIRAL_HALF_TURNS 3 /* the centre turns 1.5 times */

/* Begin and Ready layout on the 240 x 320 frame, top to bottom: title, status line, cat. */
#define SCENE_TITLE_Y 64         /* the wordmark's centre line splits the screen 1 : 4 (user, 29-12-2026) */
#define SCENE_STATUS_Y 90        /* top of the status line, right under the wordmark */
#define SCENE_CAT_X 56           /* x 56-184 */
#define SCENE_CAT_TOP 122        /* 0.382 x 320: the head top sits on the upper golden line */
#define SCENE_CAT_FEET 266       /* the ground line */
#define SCENE_SHADOW_RX 35       /* rx = 35 - h/2, ry = 4 - h/8, both at least 1 */
#define SCENE_SHADOW_RY 4
#define SCENE_GLYPH_W 7          /* one Font12 cell at zoom 1 */
#define SCENE_GLYPH_H 12
#define SCENE_ZSLOT_X 193        /* the wordmark's z: x 193-214, y 46-82 (ends exclusive) */
#define SCENE_ZSLOT_Y 46
#define SCENE_ZSLOT_W 21
#define SCENE_ZSLOT_H 36
#define SCENE_Z_FROM_X 146       /* a z's top-left as it leaves the head top */
#define SCENE_Z_FROM_Y 108
#define SCENE_Z_VIA_X 204        /* Bezier control point: out to the right, then up */
#define SCENE_Z_VIA_Y 96

/** One flying z: glyph top-left (x, y), size SCENE_GLYPH_W x SCENE_GLYPH_H times zoom_q6 / 64. */
typedef struct {
    int16_t x, y;
    uint8_t zoom_q6;    /* 64 = x1 at take-off, 192 = x3 on landing */
    show_theme_t slot;  /* Palette slot: always THEME_HOLLY */
    bool on;            /* in flight: aged 0..SCENE_Z_FLIGHT_MS, Begin only */
} scene_z_t;

/** Where the Begin, Ready and Outro elements are at one moment. Hole and Dance have no idle cat:
 *  their pose is the rest rig with no z and no wordmark. */
typedef struct {
    show_rig_t rig;  /* zoom-2 pixels, head inside slack 8 / 8 / 4. Begin: the nod; Ready: the warm-up.
                      * Outro: the nod in SHOW_ZOOM (3) pixels, for show_after; at rest before the turn */
    scene_z_t z[SCENE_Z_COUNT]; /* the k-th z since Begin sits in z[k % SCENE_Z_COUNT] */
    bool word_z;     /* the wordmark's own z: Ready always, Begin from t_ms >= SCENE_Z_FLIGHT_MS */
} scene_pose_t;

/**
 * @brief The pose of scene s, t_ms after it began; integer math only.
 *
 * Poses repeat every SCENE_IDLE_PERIOD_MS, in Begin from the first landing on. When a uint32_t
 * tick wraps after 49.7 days the pose jumps once, since 2^32 is not a multiple of the period;
 * nothing overflows.
 */
scene_pose_t scene_pose(scene_t s, uint32_t t_ms);

/** What can happen to the Board, from the App or from the Playout buffer. */
typedef enum {
    EV_HELLO,      /* the App said HELLO: Connect, or its keep-alive */
    EV_START,      /* the App sent START: Nạp Spectrumz */
    EV_PLAYING,    /* sound starts: the Hole's minimum time and the buffer are both done */
    EV_STOP,       /* the App sent STOP: Dừng */
    EV_DONE,       /* the last sample sounded: the Outro begins */
    EV_SILENT,     /* no frame from the App for 3 s; in Dance, raised once the buffer has played out */
    EV_OUTRO_DONE, /* SCENE_OUTRO_MS have gone by in the Outro */
    EV_COUNT,
} scene_event_t;

/**
 * @brief The Hole's ring arc, min(t_ms / SCENE_HOLE_MIN_MS, buffered / cap), in Q0.16.
 * @param cap Playout buffer size; 0 counts as full.
 * @return 0..65535, monotone in t_ms and in buffered; 65535 once both terms are full.
 */
uint16_t scene_ring_q16(uint32_t t_ms, uint32_t buffered, uint32_t cap);

/**
 * @brief The ring arc of the Outro's Hole, in Q0.16: time alone fills it.
 * @param t_ms milliseconds since the Outro began.
 * @return 0 until the spiral is over, 65535 for the last SCENE_OUTRO_FULL_MS and after them.
 */
uint16_t scene_outro_ring_q16(uint32_t t_ms);

/**
 * @brief How far the footer box with the beat dots has sunk out of the LCD in the Outro, in Q8.
 * @param t_ms milliseconds since the Outro began.
 * @return 0 until the turn, 256 (gone) from SCENE_OUTRO_SINK_MS after it, eased at both ends.
 */
uint16_t scene_outro_sunk_q8(uint32_t t_ms);

/** @brief The Scene that follows event e in Scene s (Docs/scenes.md, "Board scene machine");
 *         s itself when e does not move it. */
scene_t scene_next(scene_t s, scene_event_t e);

#endif
