/**
 * @file show.h
 * @brief Dam Dam's show: a two-layer rig (head, body) that performs the Dance its
 *        Meter picks, drawn into a frame of Palette indices.
 *
 * Every pixel is a Palette index (CONTEXT.md "Palette"), one byte. Each port looks the colour up:
 * the Board writes RGB565 for the LTDC to scan (panel.c), the PC writes ARGB8888.
 *
 * Dances (CONTEXT.md "Dance"), fixed by the Meter (user decision, 30-12-2026): a bar of M beats
 * has M Nodes. A Node is a pose, reached exactly on its beat; between two beats every part follows
 * a smooth curve to the next Node, and the last one leads back to the first.
 *   2  Vô Tư       the head shakes left-right
 *   3  Du Dương    head and body sway like a wave
 *   4  Hào Hứng    the body jumps from beat to beat, highest from the Downbeat
 *   5  3 + 2, 6  3 + 3, 7  2 + 2 + 3: made of the first two
 *   any other Meter is unknown: Hào Hứng with no Downbeat.
 * The footer shows one dot per Node, lit on the Node of this beat and red on a known Downbeat, so
 * an unknown Meter shows the two dots of its two Nodes, never red (user, 30-12-2026).
 * Choreography (show_rig) is pure integer math, independent of how the
 * rig is drawn; the rasterizer behind show_update is one way to draw it. The art is
 * Src/art/damdam.h: two overlapping layers, so the head may move within the art's slack
 * against the body with no gap at the neck.
 */
#ifndef CORE_SHOW_H
#define CORE_SHOW_H

#include <stdbool.h>
#include <stdint.h>

#include "beat.h"

#define SHOW_W 240
#define SHOW_H 320
#define SHOW_ZOOM 3 /* a rig counts in pixels at this zoom: 3 screen pixels per art pixel */
/* The dancing cat is drawn at 27/10 = 2.7 screen pixels per art pixel, 90 % of SHOW_ZOOM, so that
 * it stays clear of the screen's edges (user, 29-12-2026). An art pixel is 2 or 3 pixels wide. */
#define SHOW_CAT_NUM 27
#define SHOW_CAT_DEN 10
#define SHOW_PALETTE_SIZE 32
#define SHOW_ART_BASE 16 /* Palette index of the first cat tone; 0..15 hold UI colors */

/**
 * The Theme (CONTEXT.md "Theme"): the eight UI colours ranked by screen share, in Palette
 * slots 0..7 (slot = rank - 1). The App's style.css mirrors these slots as CSS variables,
 * so change both together. Slots 8..15 fade Snow and Holly out; the cat's tones sit at 16 and up.
 */
typedef enum {
    THEME_ESPRESSO, /* background */
    THEME_MOCHA,    /* raised surfaces: footer */
    THEME_SNOW,     /* primary text, lit beat dot */
    THEME_SAND,     /* secondary text, lit Flip segment */
    THEME_STONE,    /* hints, unlit beat dots */
    THEME_ASH,      /* dividers, unlit Flip segment */
    THEME_INK,      /* the black hole, the cat's shadow */
    THEME_HOLLY,    /* Downbeat dot, accents */
    THEME_COUNT
} show_theme_t;

/* Fade ramps: step i of 0..3 mixes (4 - i) / 5 of the colour with Espresso (80, 60, 40, 20 %).
 * A Palette index cannot be translucent, so a fading note steps through these slots instead. */
#define SHOW_FADE_STEPS 4
#define SHOW_FADE_SNOW 8
#define SHOW_FADE_HOLLY 12

/* Dance: the glow line above the footer and the notes that rise out of it. */
#define SHOW_GLOW_Y 276 /* top of the glow; it is SHOW_GLOW_H rows tall and ends on the footer */
#define SHOW_GLOW_H 10
#define SHOW_GLOW_X 60  /* exactly as long as the footer box under it (user, 29-12-2026) */
#define SHOW_GLOW_W 120
#define SHOW_NOTES 3    /* one note per beat, each alive for 3 beats, so at most 3 at once */
#define SHOW_NOTE_W 8   /* note art, in art pixels */
#define SHOW_NOTE_H 11
#define SHOW_NOTE_ZOOM 2

/** The Palette, RGB888. Slot 0 (Espresso) is the background. */
extern const uint32_t show_palette[SHOW_PALETTE_SIZE];

typedef uint8_t show_fb_t[SHOW_H][SHOW_W];

/** One layer's pose in pixels at SHOW_ZOOM; lean is the shift of the row farthest from the pivot. */
typedef struct {
    int16_t x, y, lean;
} show_layer_t;

/** Pose of the rig: the head rides the body's ruff row, then adds its own offset.
 *  head.lean is always 0: the head moves as one block, since shearing it bends the eyes. */
typedef struct {
    show_layer_t body, head;
} show_rig_t;

/** Head-minus-body offset limits in pixels at SHOW_ZOOM: |head.x| <= slack_x,
 *  -slack_up <= head.y <= slack_down. show_rig clamps to them. */
extern const int16_t show_slack_x, show_slack_up, show_slack_down;

/** One music note. Rows of its box at or below SHOW_GLOW_Y are hidden: it rises out of the glow. */
typedef struct {
    int16_t x, y;  /* top-left of the SHOW_NOTE_W x SHOW_NOTE_H art at SHOW_NOTE_ZOOM */
    uint8_t glyph; /* index into show_note_art: 0 = eighth note, 1 = beamed pair on a Downbeat */
    uint8_t slot;  /* Palette slot: Snow, or Holly on a Downbeat, then its fade ramp */
    bool on;
} show_note_t;

/** Note art: one row per byte, most significant bit on the left. */
extern const uint8_t show_note_art[2][SHOW_NOTE_H];

/** What the kit's inputs and a stalled song do to the Dance (core/input.h makes the values). */
typedef struct {
    int16_t lean; /* the kit's tilt: extra sideways shift of the neck, px at SHOW_ZOOM, + is right */
    bool panic;   /* draw the startled face */
    uint8_t stall; /* the song stands still: 1..254 the cat comes down, STALL_DONE (255) it glares */
} show_in_t;

/** What the framebuffer shows now. Start from all zeros: nothing drawn yet. */
typedef struct {
    bool drawn, valid;
    uint32_t beat, flip;
    show_in_t in;
    char tag[5]; /* the Song tag on the LED sign over the cat, up to 4 of A-Z and 0-9; "" for no sign.
                  * The caller sets it before the Dance's first frame. */
} show_t;

/**
 * @brief Rig pose at one Flip, sampled at Beat phase j/k so every target draws the same frame.
 *
 * On Flip 0 of a beat it is that beat's Node (docs/scenes.md "Dance path").
 * @param p beat position, or NULL outside the Beat map (rest pose).
 * @param meter beats per bar, 2 to 7; anything else counts as unknown.
 */
show_rig_t show_rig(const beat_pos_t *p, uint8_t meter);

/**
 * @brief Screen top-left of the body and head layer images for a rig pose, lean/2 folded in.
 *
 * Each image is a full layer of Src/art/damdam.h at SHOW_CAT_NUM / SHOW_CAT_DEN: the body image
 * starts at canvas row ART_BODY_Y, the head image at row 0. Its art columns begin at
 * round((col - ART_W / 2) * 2.7) from the canvas centre and its rows at round((row - ART_H) * 2.7)
 * from the feet, halves away from zero, so left and right mirror exactly and both layers share
 * one grid. Rigid images cannot shear, so both slide
 * by body.lean / 2, the body's mean shift under the lean (ADR 0006); the raster takes
 * that back and shears row by row. At rest they land exactly where the raster draws them.
 * The head-minus-body offset is (rig->head.x, rig->head.y) scaled and cut towards 0, which stays
 * inside the art's slack, so placing the two images opens no gap at the neck. This is for a port
 * that moves two whole images. The kit does not: it draws pixel by pixel, with show_update.
 */
void show_place(const show_rig_t *rig, int16_t *body_x, int16_t *body_y, int16_t *head_x,
                int16_t *head_y);

/**
 * @brief The cat's shadow for a rig pose: a filled ellipse centred at (cx, cy) with half-axes
 *        (rx, ry), in screen pixels, integer math only.
 *
 * cy is the ground line (the feet bottom at rest) and stays put while the cat hops; rx and
 * ry shrink with the height above it (a dip keeps the full shadow) and never drop below 1.
 * cx follows the body as show_place puts it, lean/2 included; the raster
 * shears the feet in place and so draws the ellipse at cx - body.lean / 2. Draw it after the
 * footer and before the cat.
 */
void show_shadow(const show_rig_t *rig, int16_t *cx, int16_t *cy, int16_t *rx, int16_t *ry);

/**
 * @brief The music notes at beat position p: one leaves the glow on every beat, hops, drifts
 *        away from the cat and fades out over 3 beats.
 *
 * Pure integer math on (beat, flip / flips, bar_beat), like show_rig: a port that draws more
 * often than the Flips may pass a finer flip / flips for a smoother flight. The note of beat b
 * always sits in out[b % SHOW_NOTES], so each index can own one image. A note starts within the
 * glow's length, near one of its ends, and swings out into the free strip beside the cat; draw
 * the notes after the shadow and before the cat.
 * @param p beat position, or NULL outside the Beat map (no notes).
 */
void show_notes(const beat_pos_t *p, uint8_t meter, show_note_t out[SHOW_NOTES]);

/** @brief Palette slot of the glow line at screen (x, y), or -1 where it does not reach. */
int show_glow(int x, int y);

/**
 * @brief Redraws fb on a Flip: the beat or flip index changed, or Play entered or left the
 *        Beat map (p == NULL means outside it).
 * @return true when fb changed.
 */
bool show_update(show_t *s, show_fb_t fb, const beat_pos_t *p, uint8_t meter);

/**
 * @brief show_update with the kit's inputs: also redraws when lean, panic or stall changed.
 *
 * The lean shears the cat about its feet, on top of the Dance's own lean, and stops 2 px
 * before the head reaches the side of the screen; feet, shadow and notes stay put.
 *
 * A stall makes the cat stiff: it keeps the lean and the face of the last frame drawn, whatever the
 * kit does. While in->stall rises to 255 a cat caught in the air falls to the ground and the head
 * sinks to its lowest slack. At 255 the glaring face comes on, and the glow and the notes go out.
 * The caller keeps passing the beat position where the song stands, and the Dance goes on from it.
 *
 * With s->tag set, an LED sign hangs over the cat (user, 30-12-2026): "<tag>.SPZ" in small LEDs
 * comes in from the right one letter per beat, and rays from its bottom turn 33/1024 of a turn per
 * beat, with glints that change every beat. Only the beat position moves it, so it redraws on a
 * Flip like the rest. A glare puts its light out and keeps the text where it stands.
 * @param in inputs, or NULL for none: then every frame is exactly show_update's.
 */
bool show_update_in(show_t *s, show_fb_t fb, const beat_pos_t *p, uint8_t meter, const show_in_t *in);

/**
 * @brief Draws the Dance stage once the music is over: no glow, no notes, no Flips, every bar dot
 *        out, and the cat on its usual spot at its usual size, while the footer box sinks away.
 * @param rig the pose in pixels at SHOW_ZOOM, with body.lean 0 (scene_pose of SCENE_OUTRO).
 * @param meter Meter of the song that ended; an unknown one has the two dots of its two Nodes.
 * @param back the cat has turned its back.
 * @param sign the Dance had an LED sign (a Song tag): it hangs there dark, with no light.
 * @param sunk_q8 how far the footer box, dots included, has sunk: 0 in place, 256 below the LCD.
 */
void show_after(show_fb_t fb, const show_rig_t *rig, uint8_t meter, bool back, bool sign, uint16_t sunk_q8);

#endif
