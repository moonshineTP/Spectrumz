/**
 * @file screen.c
 * @brief One turn of the screen: ask the stage what to show, draw it, put it on the panel.
 *
 * The App directs the stage over the Link; built with STAGE_DEMO, a script does (stage.h). The
 * green LED blinks on every beat of a Dance.
 */
#include "screen.h"

#include <stddef.h>

#include "input.h"
#include "io.h"
#include "main.h"
#include "panel.h"
#include "scene_draw.h"
#include "screen_stats.h"
#include "stage.h"

#define FRAME_MS 33u /* about 30 frames a second while a Scene moves */

/** @brief Starts the display, the inputs and the stage (see screen.h). */
void screen_init(void)
{
    /* The panel first: it starts the SDRAM the drawing works in, and it leaves SPI5 to the gyroscope. */
    panel_init();
    scene_draw_init((void *)PANEL_SDRAM_END);
    io_init();
    stage_init(HAL_GetTick());
    stats_start();
}

/** @brief Hands a press to the stage, which then says what to show (see screen.h). */
void screen_press(uint32_t began_ms)
{
    const uint32_t now = HAL_GetTick();
    const bool acted = stage_press(now);
    stats_press(acted, now - began_ms);
}

/** @brief One turn of the screen task (see screen.h). */
void screen_step(void)
{
    static stage_t stage;
    static show_in_t in; /* what the kit's inputs and a stalled song do to the Dance */
    static stall_t stall;
    static uint32_t last, drawn; /* ticks of the last turn and of the last frame */

    const uint32_t now = HAL_GetTick();
    const io_input_t kit = io_take();
    stage_look(now, &stage);
    if (stage.paused)
        io_beat(false);

    /* A song that stands still, paused or with an empty Playout buffer, brings the cat down after
     * 1.0 s and makes it glare at 1.2 s. */
    const uint8_t fall = stall_step(&stall, stage.scene == SCENE_DANCE && stage.still, now - last);
    last = now;

    /* Tilt and fall move a hundred times a second and more; they are taken over at the pace of
     * the frames. */
    const bool frame_due = now - drawn >= FRAME_MS;
    if (frame_due)
        in = (show_in_t){.lean = kit.lean, .panic = kit.panic, .stall = fall};
    stats_turn(&stage, &kit, &in);

    /* An open Dance is asked every turn, so a Flip is drawn within a millisecond of its time; most
     * answers are "no change". */
    if (!frame_due && !stage_dance_open(&stage))
        return;
    const uint8_t *frame = scene_draw(&stage, &in);
    if (frame == NULL)
        return;
    const uint32_t waited = panel_show(frame);
    drawn = now;
    stats_frame(HAL_GetTick() - now - waited);
    io_beat(stage.beat && stage.at.flip == 0);
}
