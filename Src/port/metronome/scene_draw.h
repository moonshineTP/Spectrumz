/**
 * @file scene_draw.h
 * @brief Draws the five Scenes (docs/scenes.md) in L8, from the core's scene_pose, show_update
 *        and SCENE_* constants: the core says where things are, this port says how they look.
 */
#ifndef SCENE_DRAW_H
#define SCENE_DRAW_H

#include <stdint.h>

#include "scene.h"

/** Work memory for the Hole, too big for SRAM: the caller places it (SDRAM on the DISC1).
 *  Each pointer covers SHOW_W x SHOW_H entries. */
typedef struct {
    uint32_t *polar; /* per pixel: distance from the screen centre in whole pixels << 16, and the
                      * angle around it, 1024 per turn, 0 = right, clockwise */
    uint8_t *loaded; /* the finished loading frame, behind the opening Dance */
} scene_work_t;

/** @brief Fills the polar tables in w and keeps w; call once, after its memory is up. */
void scene_draw_init(const scene_work_t *w);

/**
 * @brief Draws scene s.
 * @param t_ms milliseconds since the scene began
 * @param p beat position in Dance, NULL elsewhere; meter picks the Dance, and the Outro's bar dots
 * @param in the kit's tilt and button for the Dance, or NULL for none
 * @param tag the Song tag, shown above the loading ring: up to 4 of A-Z and 0-9, "" for none
 * @param arc_q16 how full the Hole's ring is: scene_ring_q16 of the time and the Playout buffer.
 *        Only the Hole reads it; the Outro's ring follows time alone.
 * @return the finished L8 frame, or NULL when it would equal the previous one: a Dance only
 *         changes on a Flip or an input once its opening is over.
 */
const uint8_t *scene_draw(scene_t s, uint32_t t_ms, const beat_pos_t *p, uint8_t meter,
                          const show_in_t *in, const char *tag, uint16_t arc_q16);

#endif
