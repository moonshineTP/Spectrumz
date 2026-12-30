/**
 * @file scene_draw.h
 * @brief Draws the five Scenes (docs/scenes.md) as Palette indices, from the core's scene_pose,
 *        show_update and SCENE_* constants: the core says where things are, this port says how
 *        they look, and panel.c turns the indices into RGB565.
 */
#ifndef SCENE_DRAW_H
#define SCENE_DRAW_H

#include <stdint.h>

#include "show.h"
#include "stage.h"

/** @brief Prepares the Hole's tables; call once.
 *  @param work SHOW_W x SHOW_H x 5 bytes, word aligned, kept from then on: too much for SRAM */
void scene_draw_init(void *work);

/**
 * @brief Draws what the stage asks for.
 * @param in what the kit's inputs do to a Dance
 * @return the finished frame, or NULL when it would equal the previous one: a Dance only
 *         changes on a Flip or an input once its opening is over.
 */
const uint8_t *scene_draw(const stage_t *stage, const show_in_t *in);

#endif
