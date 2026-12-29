/**
 * @file scene.h
 * @brief The four Scenes (docs/scenes.md): shared constants and the pure pose of Begin and Ready.
 *
 * Every port draws the Scenes from these numbers: the Board (TouchGFX, and the L8 preview), the
 * PC, and the App, which scales the 240 x 320 layout and the ring ratios by its stage width.
 * scene_pose() returns where things are at a time, never how they look, so the parity vectors
 * (App/tests/gen_vectors.c) can pin it.
 *
 * Time: t_ms is milliseconds since the scene began. scene_pose() reduces it modulo a period
 * before any multiply, so every uint32_t is safe. The rig depends on t_ms only, the same in
 * Begin and Ready, so a port that wants the sway to run on across Begin <-> Ready may take .rig
 * from a call with its free-running clock and .z / .word_z from a call with scene time.
 */
#ifndef CORE_SCENE_H
#define CORE_SCENE_H

#include <stdbool.h>
#include <stdint.h>

#include "show.h"

typedef enum { SCENE_BEGIN, SCENE_READY, SCENE_HOLE, SCENE_DANCE } scene_t;

/* Times in ms (docs/scenes.md "Hole timing", "Board LCD layout"). */
#define SCENE_HOLE_MIN_MS 3000u  /* the Hole lasts at least this long (user, 29-12-2026) */
#define SCENE_SPIRAL_MS 600u     /* Ready frame spirals into the hole */
#define SCENE_RELEASE_MS 400u    /* the iris opens onto Dance */
#define SCENE_Z_PERIOD_MS 3000u  /* a new flying z every 3 s in Begin */
#define SCENE_Z_FLIGHT_MS 1500u  /* each flight lasts 1.5 s; the wordmark's z appears at the first landing */

/* Idle dance of Begin and Ready: Du Dương on a synthetic 3/4 clock with no music. */
#define SCENE_IDLE_BPM 54u
#define SCENE_IDLE_METER 3u
#define SCENE_IDLE_ZOOM 2        /* the small cat: 128 x 144 */
#define SCENE_RIG_NUM 2          /* show_rig speaks zoom-3 pixels; the small cat moves 2/3 as far */
#define SCENE_RIG_DEN 3
#define SCENE_IDLE_PERIOD_MS 30000u /* lcm(bar 10,000/3 ms, z period 3,000 ms): every pose repeats */

/* Hole geometry as ratios of the stage width: the App scales by stage / SCENE_STAGE_W. */
#define SCENE_STAGE_W 240
#define SCENE_RING_R 48          /* ring centre line */
#define SCENE_RING_W 6
#define SCENE_INK_R 56           /* the hole's Ink disc */
#define SCENE_RIM_W 24           /* the iris's Ink rim while it opens */
#define SCENE_RIM_EDGE 2         /* the rim's Holly edge */
#define SCENE_SPIRAL_HALF_TURNS 3 /* the centre turns 1.5 times */

/* Begin and Ready layout on the 240 x 320 frame. */
#define SCENE_CAT_X 56           /* x 56-184 */
#define SCENE_CAT_TOP 20
#define SCENE_CAT_FEET 164       /* the ground line */
#define SCENE_SHADOW_RX 35       /* rx = 35 - h/2, ry = 4 - h/8, both at least 1 */
#define SCENE_SHADOW_RY 4
#define SCENE_GOLD_Y 198         /* 0.618 x 320: the wordmark's centre line */
#define SCENE_GLYPH_W 7          /* one Font12 cell at zoom 1 */
#define SCENE_GLYPH_H 12
#define SCENE_ZSLOT_X 193        /* the wordmark's z: x 193-214, y 180-216 (ends exclusive) */
#define SCENE_ZSLOT_Y 180
#define SCENE_ZSLOT_W 21
#define SCENE_ZSLOT_H 36
#define SCENE_Z_FROM_X 144       /* the flying z's top-left as it leaves the head top */
#define SCENE_Z_FROM_Y 22
#define SCENE_Z_VIA_X 232        /* Bezier control point: out to the right, then down */
#define SCENE_Z_VIA_Y 70

/** The flying z: glyph top-left (x, y), size SCENE_GLYPH_W x SCENE_GLYPH_H times zoom_q6 / 64. */
typedef struct {
    int16_t x, y;
    uint8_t zoom_q6;    /* 64 = x1 at take-off, 192 = x3 on landing */
    show_theme_t slot;  /* Palette slot: always THEME_HOLLY */
    bool on;            /* in flight: t mod SCENE_Z_PERIOD_MS <= SCENE_Z_FLIGHT_MS, Begin only */
} scene_z_t;

/** Where the Begin and Ready elements are at one moment. Hole and Dance have no idle cat:
 *  their pose is the rest rig with no z and no wordmark. */
typedef struct {
    show_rig_t rig;  /* Du Dương at 54 BPM, 3/4, in zoom-2 pixels; head inside slack 8 / 8 / 4 */
    scene_z_t z;
    bool word_z;     /* the wordmark's own z: Ready always, Begin from t_ms >= SCENE_Z_FLIGHT_MS */
} scene_pose_t;

/**
 * @brief The pose of scene s, t_ms after it began; integer math only.
 *
 * The rig and the z repeat every SCENE_IDLE_PERIOD_MS. When a uint32_t tick wraps after 49.7
 * days the pose jumps once, since 2^32 is not a multiple of the period; nothing overflows.
 */
scene_pose_t scene_pose(scene_t s, uint32_t t_ms);

/**
 * @brief The Hole's ring arc, min(t_ms / SCENE_HOLE_MIN_MS, buffered / cap), in Q0.16.
 * @param cap Playout buffer size; 0 counts as full.
 * @return 0..65535, monotone in t_ms and in buffered; 65535 once both terms are full.
 */
uint16_t scene_ring_q16(uint32_t t_ms, uint32_t buffered, uint32_t cap);

#endif
