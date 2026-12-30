/**
 * @file uc1.h
 * @brief The screen and the kit's inputs as two calls, for main.c and freertos.c of the CubeMX
 *        project (Src/port/board/).
 */
#ifndef UC1_H
#define UC1_H

/** @brief Starts the display, the inputs and the stage. Needs the clock, GPIO and the Board. */
void uc1_init(void);

/** @brief One turn of the screen task: draws a frame if one is due. */
void uc1_step(void);

#endif
