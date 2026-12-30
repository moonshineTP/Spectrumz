/**
 * @file io.c
 * @brief USER button on EXTI0, gyroscope on SPI5, and the stubs (see io.h).
 *
 * The input task (freertos.c) steps both. It stands above the screen task, because drawing a frame
 * can take tens of milliseconds: a short press is never missed, and the turn rates are summed at
 * an even 100 Hz. While it waits for the sensor, no interrupt has to wait with it.
 *
 * Presses reach the screen task through the queue "presses", which CubeMX creates in freertos.c.
 */
#include "io.h"

#include <stddef.h>

#include "cmsis_os2.h"
#include "input.h"
#include "main.h"
#ifndef IO_STUB_GYRO_RATE
#include "stm32f429i_discovery_gyroscope.h"
#endif

#define GYRO_PERIOD_MS 10u       /* the sensor delivers 95 readings a second */
#define GYRO_ZERO_SAMPLES 100u   /* one second at rest gives the zero offset */
#define GYRO_REST_MDPS 3000      /* a wider spread within that second means the kit was moving */
/* Found on the kit (user, 30-12-2026): turned clockwise, as the viewer of the screen sees it, the
 * sensor's Z reads positive. With the sign the other way round the cat leaned against the kit. */
#define GYRO_SIGN (+1)

extern osMessageQueueId_t pressesHandle; /* freertos.c: the tick at which each press began */

/* Written by the input task, read by the screen task through io_take(). */
static volatile io_input_t now;
static tilt_t tilt;
static button_t button;
static volatile bool button_armed;
static volatile uint32_t button_edge_ms;

static uint8_t gyro_id;
static volatile bool gyro_ready;
static volatile uint32_t gyro_reads;

/** @brief Marks a change of the tilt at tick ms, unless an older one still waits. */
static void mark(uint32_t ms)
{
    if (!now.changed) {
        now.changed = true;
        now.change_ms = ms;
    }
}

/* ------------------------------------------------------------------ USER button, F7 */

/** @brief PA0 went high (slides ch.3 p61-63). A first edge arms the debouncing; the bounces after
 *         it change nothing. */
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == B1_Pin && !button_armed) {
        button_edge_ms = HAL_GetTick();
        button_armed = true;
    }
}

/** @brief One millisecond of debouncing; a press that has settled goes into the queue. */
static void button_1ms(void)
{
    if (!button_armed)
        return;
    const bool raw = HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) == GPIO_PIN_SET;
    if (button_step(&button, raw, 1)) {
        const uint32_t began = button_edge_ms;
        osMessageQueuePut(pressesHandle, &began, 0, 0);
    }
    /* Released and settled: sleep until the next edge. An edge that came after the last look at the
     * pin and before the disarming would arm nothing, so the two are done with interrupts off. */
    if (!raw && !button.down) {
        __disable_irq();
        if (HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) == GPIO_PIN_RESET)
            button_armed = false;
        __enable_irq();
    }
}

/** @brief The next press the screen has not seen yet (see io.h). */
bool io_next_press(uint32_t *began_ms)
{
    return osMessageQueueGet(pressesHandle, began_ms, NULL, 0) == osOK;
}

/* ------------------------------------------------------------------ gyroscope, F8 */

#ifdef IO_STUB_GYRO_RATE
/** STUB: the turn rate, for a machine without the sensor. Write it from the debugger. */
volatile int32_t io_stub_rate_mdps;

/** @brief STUB: always answers, and needs no zero. */
static uint8_t gyro_start(void)
{
    gyro_ready = true;
    return IO_STUB_GYRO;
}

/** @brief STUB: the rate from RAM. */
static int32_t gyro_read(void)
{
    return io_stub_rate_mdps;
}
#else
/** @brief Starts whichever sensor the kit carries; returns its WHO_AM_I, or IO_NO_GYRO. */
static uint8_t gyro_start(void)
{
    if (BSP_GYRO_Init() != GYRO_OK)
        return IO_NO_GYRO;
    /* The BSP leaves the high-pass filter on, which would swallow a slow turn. */
    const uint8_t id = BSP_GYRO_ReadID();
    if (id == I_AM_I3G4250D)
        I3g4250Drv.FilterCmd(I3G4250D_HIGHPASSFILTER_DISABLE);
    else
        L3gd20Drv.FilterCmd(L3GD20_HIGHPASSFILTER_DISABLE);
    return id;
}

/** @brief The turn rate about the axis out of the screen, clockwise positive, zero not removed. */
static int32_t gyro_read(void)
{
    /* The BSP answers in thousandths of a degree a second; X and Y are not used. */
    float xyz[3] = {0};
    BSP_GYRO_GetXYZ(xyz);
    return GYRO_SIGN * (int32_t)xyz[2];
}

/** @brief Feeds one raw rate to the zero search; returns true once *zero holds the offset. */
static bool gyro_find_zero(int32_t raw, int32_t *zero)
{
    static int32_t sum, low, high;
    static uint32_t n;
    /* Start over whenever the kit moved within the second. */
    if (n == 0) {
        sum = 0;
        low = high = raw;
    }
    low = raw < low ? raw : low;
    high = raw > high ? raw : high;
    if (high - low > GYRO_REST_MDPS) {
        n = 0;
        return false;
    }
    sum += raw;
    if (++n < GYRO_ZERO_SAMPLES)
        return false;
    *zero = sum / (int32_t)GYRO_ZERO_SAMPLES;
    return true;
}
#endif

/** @brief 100 times a second: one reading, one step of the tilt; the first second only finds the zero. */
static void gyro_10ms(void)
{
    static int32_t zero;
    const int32_t raw = gyro_read();
    gyro_reads += 1;
#ifndef IO_STUB_GYRO_RATE
    if (!gyro_ready) {
        gyro_ready = gyro_find_zero(raw, &zero);
        return;
    }
#endif
    tilt_step(&tilt, raw - zero, GYRO_PERIOD_MS);
    /* Only what the panel would show counts as a change. */
    const int16_t lean = tilt_lean(&tilt);
    if (lean != now.lean || tilt.panic != now.panic)
        mark(HAL_GetTick());
    now.mdeg = tilt_mdeg(&tilt);
    now.lean = lean;
    now.panic = tilt.panic;
}

/* ------------------------------------------------------------------ interface */

/** @brief Starts the inputs (see io.h). */
void io_init(void)
{
    gyro_id = gyro_start();
}

/** @brief One turn of the input task (see io.h). */
void io_tick_1ms(void)
{
    static uint32_t ms;
    button_1ms();
    if (++ms < GYRO_PERIOD_MS)
        return;
    ms = 0;
    if (gyro_id != IO_NO_GYRO)
        gyro_10ms();
}

/** @brief The inputs now (see io.h). */
io_input_t io_take(void)
{
    /* One consistent copy: the input task may not write between two fields. */
    __disable_irq();
    const io_input_t copy = now;
    now.changed = false;
    __enable_irq();
    return copy;
}

/** @brief WHO_AM_I of the gyroscope (see io.h). */
uint8_t io_gyro_id(void)
{
    return gyro_id;
}

/** @brief True once the zero is known (see io.h). */
bool io_gyro_ready(void)
{
    return gyro_ready;
}

/** @brief Readings taken since start-up (see io.h). */
uint32_t io_gyro_reads(void)
{
    return gyro_reads;
}

/** @brief STUB for the speaker (see io.h). */
void io_beat(bool on)
{
    HAL_GPIO_WritePin(LD3_GPIO_Port, LD3_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
