/**
 * @file io.h
 * @brief Everything the demo takes from the kit or gives back to it, apart from the LCD.
 *
 * Real inputs (UC1): the USER button, which stops the music when held (F7), and the gyroscope (F8),
 * turned into Dam Dam's terms by the core's input.h.
 * Stubs for UC3, which comes later:
 *   - sound: io_beat() lights the green LED where the speaker will play the metronome's click;
 *   - the Link: the script in demo.c raises the events the App will send.
 */
#ifndef IO_H
#define IO_H

#include <stdbool.h>
#include <stdint.h>

#define IO_NO_GYRO 0x00u   /* io_gyro_id: no sensor answered, the demo runs without tilt */
#define IO_STUB_GYRO 0xFFu /* io_gyro_id: built with IO_STUB_GYRO_RATE, the rate comes from RAM */

/** What the kit's inputs say now. */
typedef struct {
    int32_t mdeg;       /* tilt, thousandths of a degree, positive clockwise */
    int16_t lean;       /* the same tilt as a shift of the neck, tilt_lean() */
    bool panic;         /* tilted far enough for the startled face */
    bool changed;       /* lean or panic moved since the last io_take() */
    uint32_t change_ms; /* tick of the first such move */
    uint32_t presses;   /* debounced button presses since start-up */
    uint32_t press_ms;  /* tick at which the last one began, before its bounces */
    bool down;          /* the button is down now, bounces removed */
} io_input_t;

/** @brief Starts the button, the gyroscope and the timer that samples it. After the LCD: both
 *         sit on SPI5, and the BSP talks to the LCD there only while it starts up. */
void io_init(void);

/** @brief The inputs now; clears the changed mark. */
io_input_t io_take(void);

/** @brief WHO_AM_I of the gyroscope that answered, IO_NO_GYRO or IO_STUB_GYRO. */
uint8_t io_gyro_id(void);

/** @brief True once the gyroscope's zero is known: the kit has rested for one second. */
bool io_gyro_ready(void);

/** @brief Readings taken since start-up: 100 more every second, or the angle is wrong. */
uint32_t io_gyro_reads(void);

/** @brief STUB for the speaker (UC3): the green LED lights where the metronome would click. */
void io_beat(bool on);

/** @brief Call once a millisecond, from SysTick: steps the button's debouncing. */
void io_tick_1ms(void);

#endif
