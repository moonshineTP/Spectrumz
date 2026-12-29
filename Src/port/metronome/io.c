/**
 * @file io.c
 * @brief USER button on EXTI0, gyroscope on SPI5 sampled by TIM3, and the stubs (see io.h).
 *
 * The inputs run in interrupts, because drawing a frame can take tens of milliseconds: a short
 * press is never missed, and the turn rates are summed at an even 100 Hz.
 */
#include "io.h"

#include <stddef.h>

#include "input.h"
#include "stm32f429i_discovery.h"
#ifndef IO_STUB_GYRO_RATE
#include "stm32f429i_discovery_gyroscope.h"
#endif

#define GYRO_PERIOD_MS 10u       /* the sensor delivers 95 readings a second */
#define GYRO_ZERO_SAMPLES 100u   /* one second at rest gives the zero offset */
#define GYRO_REST_MDPS 3000      /* a wider spread within that second means the kit was moving */
/* Found on the kit (user, 30-12-2026): turned clockwise, as the viewer of the screen sees it, the
 * sensor's Z reads positive. With the sign the other way round the cat leaned against the kit. */
#define GYRO_SIGN (+1)

static TIM_HandleTypeDef tim3;

/* Written by the interrupts below, read by io_take(). */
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

/** @brief PA0 went high: the slides' EXTI0 handler (ch.3 p61-63). */
void EXTI0_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(KEY_BUTTON_PIN);
}

/** @brief A first edge arms the debouncing; the bounces after it change nothing. */
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == KEY_BUTTON_PIN && !button_armed) {
        button_edge_ms = HAL_GetTick();
        button_armed = true;
    }
}

/** @brief Steps the button's debouncing (see io.h). */
void io_tick_1ms(void)
{
    if (!button_armed)
        return;
    const bool raw = BSP_PB_GetState(BUTTON_KEY) != 0;
    if (button_step(&button, raw, 1)) {
        now.presses += 1;
        now.press_ms = button_edge_ms;
    }
    now.down = button.down;
    /* Released and settled: sleep until the next edge. */
    if (!raw && !button.down)
        button_armed = false;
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

/** @brief TIM3 at 100 Hz: one reading, one step of the core's tilt. */
void TIM3_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&tim3);
}

/** @brief Reads the sensor and steps the tilt; the first second only finds the zero. */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *t)
{
    static int32_t zero;
    if (t != &tim3)
        return;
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
    BSP_LED_Init(LED3);
    /* The BSP and the HAL put every interrupt on the lowest level. SysTick moves one up, so the
     * HAL's SPI timeouts keep counting while TIM3 waits for the sensor. */
    HAL_NVIC_SetPriority(SysTick_IRQn, 0x0E, 0);
    BSP_PB_Init(BUTTON_KEY, BUTTON_MODE_EXTI);

    gyro_id = gyro_start();
    if (gyro_id == IO_NO_GYRO)
        return;
    /* 90 MHz timer clock / 9,000 / 100 = 100 Hz. */
    __HAL_RCC_TIM3_CLK_ENABLE();
    tim3.Instance = TIM3;
    tim3.Init.Prescaler = 9000 - 1;
    tim3.Init.Period = 10u * GYRO_PERIOD_MS - 1;
    HAL_TIM_Base_Init(&tim3);
    HAL_NVIC_SetPriority(TIM3_IRQn, 0x0F, 0);
    HAL_NVIC_EnableIRQ(TIM3_IRQn);
    HAL_TIM_Base_Start_IT(&tim3);
}

/** @brief The inputs now (see io.h). */
io_input_t io_take(void)
{
    /* One consistent copy: no interrupt may write between two fields. */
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
    if (on)
        BSP_LED_On(LED3);
    else
        BSP_LED_Off(LED3);
}
