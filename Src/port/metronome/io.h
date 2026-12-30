/**
 * @file io.h
 * @brief What the kit feels: the USER button, which pauses the music (F7), and the gyroscope (F8),
 *        in Dam Dam's terms (the core's input.h). And the green LED, which shows the beat.
 *
 * io_sample() belongs to the input task; the screen task takes the results.
 */
#ifndef IO_H
#define IO_H

#include <stdbool.h>
#include <stdint.h>

#define IO_NO_GYRO 0x00u   /* gyro_id: no sensor answered, the kit runs without tilt */
#define IO_STUB_GYRO 0xFFu /* gyro_id: built with IO_STUB_GYRO_RATE, the rate comes from RAM */

/** The tilt now, and the sensor behind it. */
typedef struct {
    int32_t mdeg;       /* tilt, thousandths of a degree, positive clockwise */
    int16_t lean;       /* the same tilt as a shift of the neck, tilt_lean() */
    bool panic;         /* tilted far enough for the startled face */
    bool changed;       /* lean or panic moved since the last io_take() */
    uint32_t change_ms; /* tick of the first such move */
    uint8_t gyro_id;    /* the sensor's WHO_AM_I, IO_NO_GYRO or IO_STUB_GYRO */
    bool gyro_ready;    /* its zero is known: the kit has rested for one second */
    uint32_t gyro_reads; /* readings since start-up: 100 more every second, or the angle is wrong */
} io_input_t;

/** @brief Starts the gyroscope. After the LCD: both sit on SPI5, and the BSP talks to the LCD there
 *         only while it starts up. */
void io_init(void);

/** @brief The tilt now; clears the changed mark. */
io_input_t io_take(void);

/** @brief Takes the oldest waiting press of USER and the tick at which it began, before its bounces;
 *         false when none waits. */
bool io_next_press(uint32_t *began_ms);

/** @brief Lights the green LED, on the first Flip of a beat. */
void io_beat(bool on);

/** @brief Call once a millisecond, from the input task: debounces USER, and reads the gyroscope
 *         every tenth time. */
void io_sample(void);

#endif
