/**
 * @file scene_draw.h
 * @brief Draws the four Scenes (docs/scenes.md) in L8, from the core's scene_pose, show_update
 *        and SCENE_* constants: the core says where things are, this port says how they look.
 */
#ifndef SCENE_DRAW_H
#define SCENE_DRAW_H

#include <stdint.h>

#include "scene.h"

/** Work memory for the Hole, too big for SRAM: the caller places it (SDRAM on the DISC1).
 *  Every pointer covers one SHOW_W x SHOW_H frame. */
typedef struct {
    uint8_t *radius;  /* per pixel: distance from the screen centre, whole pixels (0..200) */
    uint16_t *angle;  /* per pixel: angle around the centre, 1024 per turn, 0 = right, clockwise */
    uint8_t *still;   /* a frame kept for the length of a transition */
    uint8_t *mix;     /* the transition's own output while the Dance keeps its canvas */
} scene_work_t;

/** @brief Fills the polar tables in w and keeps w; call once, after its memory is up. */
void scene_draw_init(const scene_work_t *w);

/**
 * @brief Draws scene s.
 * @param t_ms milliseconds since the scene began
 * @param p beat position in Dance, NULL elsewhere; meter picks the Dance
 * @return the finished L8 frame, or NULL when it would equal the previous one: a Dance only
 *         changes on a Flip once its opening is over.
 */
const uint8_t *scene_draw(scene_t s, uint32_t t_ms, const beat_pos_t *p, uint8_t meter);

#endif
