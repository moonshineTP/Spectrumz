/**
 * @file show.h
 * @brief Dam Dam's show: a two-layer rig (head, body) that performs the Dance its
 *        Meter picks, drawn into an L8 framebuffer.
 *
 * Every pixel is a Palette index (CONTEXT.md "Palette"). On the Board the LTDC scans
 * this buffer in L8 mode through its CLUT; on the PC the port expands it to ARGB8888.
 *
 * Dances (CONTEXT.md "Dance"), chosen by Meter (user decision, 28-12-2026):
 *   2/4 Vô Tư     head shakes left-right, body drifts slightly
 *   3/4 Du Dương  head and body sway like a wave, the head half a beat behind
 *   4/4 Hào Hứng  body hops every beat, head lifts on beats 2 and 4, dips on 1 and 3
 *   unknown Meter falls back to Hào Hứng with no Downbeat accent.
 * Choreography (show_dance, show_rig) is pure integer math, independent of how the
 * rig is drawn; the L8 rasterizer behind show_update is one way to draw it. The art is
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
#define SHOW_ZOOM 3 /* screen pixels per art pixel; TouchGFX layer images use the same zoom */
#define SHOW_PALETTE_SIZE 32
#define SHOW_ART_BASE 16 /* Palette index of the first cat tone; 0..15 hold UI colors */

/**
 * The Theme (CONTEXT.md "Theme"): the eight UI colours ranked by screen share, in Palette
 * slots 0..7 (slot = rank - 1). The App's style.css mirrors these slots as CSS variables,
 * so change both together. Slots 8..15 are free; the cat's tones sit at 16 and up.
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

/** The Palette, RGB888. Slot 0 (Espresso) is the background. */
extern const uint32_t show_palette[SHOW_PALETTE_SIZE];

typedef uint8_t show_fb_t[SHOW_H][SHOW_W];

typedef enum { DANCE_VO_TU, DANCE_DU_DUONG, DANCE_HAO_HUNG } show_dance_t;

/** One layer's pose in screen pixels; lean is the shift of the row farthest from the pivot. */
typedef struct {
    int16_t x, y, lean;
} show_layer_t;

/** Pose of the rig: the head rides the body's ruff row, then adds its own offset.
 *  head.lean is always 0: the head moves as one block, since shearing it bends the eyes. */
typedef struct {
    show_layer_t body, head;
} show_rig_t;

/** Head-minus-body offset limits in screen pixels: |head.x| <= slack_x,
 *  -slack_up <= head.y <= slack_down. show_rig clamps to them. */
extern const int16_t show_slack_x, show_slack_up, show_slack_down;

typedef struct {
    bool drawn, valid;
    uint32_t beat, flip;
} show_t;

/** @brief Picks the Dance for a Meter: 2 Vô Tư, 3 Du Dương, 4 or unknown Hào Hứng. */
show_dance_t show_dance(uint8_t meter);

/**
 * @brief Rig pose at one Flip, sampled at Beat phase j/k so every target draws the same frame.
 * @param p beat position, or NULL outside the Beat map (rest pose).
 */
show_rig_t show_rig(show_dance_t dance, const beat_pos_t *p, uint8_t meter);

/**
 * @brief Screen top-left of the body and head layer images for a rig pose, lean/2 folded in.
 *
 * Each image is a full layer of Src/art/damdam.h at SHOW_ZOOM: the body image starts at
 * canvas row ART_BODY_Y, the head image at row 0. Rigid images cannot shear, so both slide
 * by body.lean / 2, the body's mean shift under the lean (ADR 0006); the L8 raster takes
 * that back and shears row by row. At rest they land exactly where the raster draws them.
 * The head-minus-body offset is (rig->head.x, rig->head.y), which show_rig keeps inside the
 * art's slack, so placing the two images opens no gap at the neck. The Board's TouchGFX
 * View moves its two Image widgets to these points.
 */
void show_place(const show_rig_t *rig, int16_t *body_x, int16_t *body_y, int16_t *head_x,
                int16_t *head_y);

/**
 * @brief The cat's shadow for a rig pose: a filled ellipse centred at (cx, cy) with half-axes
 *        (rx, ry), in screen pixels, integer math only.
 *
 * cy is the ground line (the feet bottom at rest) and stays put while the cat hops; rx and
 * ry shrink with the height above it (a dip keeps the full shadow) and never drop below 1.
 * cx follows the body as the Board's rigid images place it, lean/2 included; the L8 raster
 * shears the feet in place and so draws the ellipse at cx - body.lean / 2. Draw it after the
 * footer and before the cat.
 */
void show_shadow(const show_rig_t *rig, int16_t *cx, int16_t *cy, int16_t *rx, int16_t *ry);

/**
 * @brief Redraws fb on a Flip: the beat or flip index changed, or Play entered or left the
 *        Beat map (p == NULL means outside it).
 * @return true when fb changed.
 */
bool show_update(show_t *s, show_fb_t fb, const beat_pos_t *p, uint8_t meter);

#endif
