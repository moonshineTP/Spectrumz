/**
 * @file main.c
 * @brief UC1 demo for the STM32F429I-DISC1: the four Scenes and the three Dances, alone on the
 *        Board, driven by a script and a silent metronome (demo.h) instead of the App.
 *
 * The BSP starts SDRAM, the ILI9341 and the LTDC. Scenes are drawn in L8; each new frame is
 * expanded through a 32-entry RGB565 table into one of two SDRAM buffers, which LTDC layer 0
 * scans and swaps at vertical blank. The green LED blinks on every beat of a Dance; the red LED
 * marks a fault. demo_stats counts what really reached the panel, to be read over SWD.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "stm32f429i_discovery.h"
#include "stm32f429i_discovery_lcd.h"

#include "demo.h"
#include "scene_draw.h"

#define PIXELS (SHOW_W * SHOW_H)
#define FB_BYTES (PIXELS * 2u) /* one RGB565 frame: 153,600 B */
#define FRAME_MS 33u           /* about 30 frames per second while a scene moves */
#define VBLANK_WAIT_MS 50u     /* a panel frame is ~15 ms; give up after three */

extern LTDC_HandleTypeDef LtdcHandler; /* owned by the BSP LCD driver */

/* SDRAM, from the BSP's frame buffer address on: two RGB565 buffers, then the work memory. */
static uint16_t *const fbs[2] = {
    (uint16_t *)LCD_FRAME_BUFFER,
    (uint16_t *)(LCD_FRAME_BUFFER + FB_BYTES),
};
#define WORK_BASE (LCD_FRAME_BUFFER + 2u * FB_BYTES)
static const scene_work_t WORK = {
    .radius = (uint8_t *)WORK_BASE,
    .angle = (uint16_t *)(WORK_BASE + PIXELS),
    .still = (uint8_t *)(WORK_BASE + 3u * PIXELS),
    .mix = (uint8_t *)(WORK_BASE + 4u * PIXELS),
};

static uint16_t lut565[SHOW_PALETTE_SIZE];

/** What one tempo showed, summed over its finished Dances. */
typedef struct {
    uint32_t bpm;
    uint32_t dances;       /* finished Dances */
    uint32_t ms;           /* their length together */
    uint32_t flips;        /* Flips that reached the panel */
    uint32_t missed;       /* Flips the metronome scheduled but no frame showed */
    uint32_t worst_gap_ms; /* longest time one Flip stayed up; 167 is ideal at 6 per second */
} tempo_stats_t;

/** Read over SWD: build.py prints the address. Flips per second = flips * 1000 / ms. */
volatile struct {
    uint32_t magic; /* 'UC1D', set once the Board is up */
    tempo_stats_t tempo[DEMO_SONGS];
    uint32_t frames[4];         /* per scene_t: frames drawn */
    uint32_t worst_frame_ms[4]; /* per scene_t: slowest drawing, without the wait for vertical blank */
} demo_stats;

static void SystemClock_Config(void);

/** @brief Counts the HAL millisecond tick. */
void SysTick_Handler(void)
{
    HAL_IncTick();
}

/** @brief Lights the red LED and stops; any fault lands here. */
void HardFault_Handler(void)
{
    BSP_LED_On(LED4);
    for (;;) {
    }
}

/** @brief Fills lut565 from the Palette: RGB888 cut to 5-6-5 bits. */
static void make_lut(void)
{
    /* Keep the top 5, 6 and 5 bits of red, green and blue. */
    for (int i = 0; i < SHOW_PALETTE_SIZE; ++i) {
        const uint32_t c = show_palette[i];
        lut565[i] = (uint16_t)(((c >> 8) & 0xF800u) | ((c >> 5) & 0x07E0u) | ((c >> 3) & 0x001Fu));
    }
}

/** @brief Expands an L8 frame into the RGB565 buffer dst through lut565. */
static void expand(uint16_t *dst, const uint8_t *src)
{
    /* One table lookup per pixel, row by row as the LTDC scans it. */
    for (uint32_t i = 0; i < PIXELS; ++i)
        dst[i] = lut565[src[i] & (SHOW_PALETTE_SIZE - 1)];
}

/** @brief Sets LTDC layer 0 to RGB565 at fb, full screen and opaque. */
static void layer_565(uint32_t fb)
{
    LTDC_LayerCfgTypeDef cfg = {0};
    cfg.WindowX1 = SHOW_W;
    cfg.WindowY1 = SHOW_H;
    cfg.PixelFormat = LTDC_PIXEL_FORMAT_RGB565;
    cfg.FBStartAdress = fb;
    cfg.Alpha = 255;
    cfg.BlendingFactor1 = LTDC_BLENDING_FACTOR1_CA;
    cfg.BlendingFactor2 = LTDC_BLENDING_FACTOR2_CA;
    cfg.ImageWidth = SHOW_W;
    cfg.ImageHeight = SHOW_H;
    HAL_LTDC_ConfigLayer(&LtdcHandler, &cfg, 0);
}

/** @brief Shows fb from the next vertical blank on, waiting at most VBLANK_WAIT_MS for it. */
static void present(uint32_t fb)
{
    /* Stage the address, ask for a reload at vertical blank. */
    HAL_LTDC_SetAddress_NoReload(&LtdcHandler, fb, 0);
    HAL_LTDC_Reload(&LtdcHandler, LTDC_RELOAD_VERTICAL_BLANKING);
    /* VBR clears once the LTDC took the address; SysTick wakes the sleep every millisecond. */
    const uint32_t t0 = HAL_GetTick();
    while ((LtdcHandler.Instance->SRCR & LTDC_SRCR_VBR) && HAL_GetTick() - t0 < VBLANK_WAIT_MS)
        __WFI();
}

/** @brief Notes that the Flip at p is on the panel since tick now; a Dance's first call has *next 0. */
static void count_flip(tempo_stats_t *run, const beat_pos_t *p, uint32_t *next, uint32_t *shown_at,
                       uint32_t now)
{
    /* Flips are numbered through the Dance; a jump in the number is a Flip nobody saw. */
    const uint32_t index = p->beat * p->flips + p->flip;
    if (*next != 0 && index < *next)
        return;
    if (*next != 0 && now - *shown_at > run->worst_gap_ms)
        run->worst_gap_ms = now - *shown_at;
    run->flips += 1;
    run->missed += index - *next;
    *next = index + 1;
    *shown_at = now;
}

/** @brief Adds a finished Dance to the statistics of its tempo. */
static void add_dance(uint32_t song, const tempo_stats_t *run)
{
    volatile tempo_stats_t *s = &demo_stats.tempo[song];
    s->bpm = demo_songs[song].bpm;
    s->dances += 1;
    s->ms += DEMO_DANCE_MS;
    s->flips += run->flips;
    s->missed += run->missed;
    if (run->worst_gap_ms > s->worst_gap_ms)
        s->worst_gap_ms = run->worst_gap_ms;
}

/** @brief Brings up the Board, then plays the demo for ever. */
int main(void)
{
    /* HAL, 180 MHz clock, LEDs. The main loop sleeps between frames; without the debug bit, SWD
     * could then read demo_stats only when it happens to catch the core awake. */
    HAL_Init();
    HAL_DBGMCU_EnableDBGSleepMode();
    SystemClock_Config();
    BSP_LED_Init(LED3);
    BSP_LED_Init(LED4);

    /* SDRAM, ILI9341 and LTDC through the BSP, then our layer; the polar tables need SDRAM. */
    make_lut();
    BSP_LCD_Init();
    layer_565((uint32_t)fbs[0]);
    BSP_LCD_DisplayOn();
    scene_draw_init(&WORK);

    demo_t demo;
    demo_start(&demo, HAL_GetTick());
    demo_stats.magic = 0x44314355u; /* "UC1D" in memory order */

    tempo_stats_t run = {0};
    uint32_t drawn = 0, back = 1, next_flip = 0, shown_at = 0;
    for (;;) {
        /* The script moves the scene; a Dance that just ended goes into the statistics. */
        const uint32_t now = HAL_GetTick(), song = demo.song;
        const scene_t was = demo.scene;
        if (demo_tick(&demo, now)) {
            if (was == SCENE_DANCE)
                add_dance(song, &run);
            run = (tempo_stats_t){0};
            next_flip = 0;
        }

        /* Moving scenes run at FRAME_MS. An open Dance is asked every tick, so a Flip is drawn
         * within a millisecond of its time; most answers are "no change". */
        const uint32_t t = now - demo.since_ms;
        const bool open_dance = demo.scene == SCENE_DANCE && t >= SCENE_RELEASE_MS;
        beat_pos_t p;
        const bool beat = demo_beat(&demo, now, &p);
        const uint8_t *frame = NULL;
        if (open_dance || now - drawn >= FRAME_MS)
            frame = scene_draw(demo.scene, t, beat ? &p : NULL, demo_songs[demo.song].meter);
        if (frame == NULL) {
            __WFI(); /* nothing new: sleep until the next tick */
            continue;
        }

        /* Into the back buffer, on to the panel, and swap. */
        expand(fbs[back], frame);
        const uint32_t cost = HAL_GetTick() - now;
        present((uint32_t)fbs[back]);
        back ^= 1u;
        drawn = now;

        /* Count what the panel shows now, and blink the green LED on the first Flip of a beat. */
        demo_stats.frames[demo.scene] += 1;
        if (cost > demo_stats.worst_frame_ms[demo.scene])
            demo_stats.worst_frame_ms[demo.scene] = cost;
        if (beat)
            count_flip(&run, &p, &next_flip, &shown_at, HAL_GetTick());
        if (beat && p.flip == 0)
            BSP_LED_On(LED3);
        else
            BSP_LED_Off(LED3);
    }
}

/**
 * @brief SYSCLK 180 MHz from the 8 MHz HSE through the PLL, with over-drive;
 *        AHB 180 MHz, APB1 45 MHz, APB2 90 MHz: the settings ST's BSP example uses.
 */
static void SystemClock_Config(void)
{
    RCC_ClkInitTypeDef clk = {0};
    RCC_OscInitTypeDef osc = {0};

    /* Regulator scale 1 allows 180 MHz. */
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    /* HSE 8 MHz / M 8 * N 360 / P 2 = 180 MHz; Q 7 for the 48 MHz domain. */
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 8;
    osc.PLL.PLLN = 360;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = 7;
    HAL_RCC_OscConfig(&osc);

    /* Over-drive is required above 168 MHz. */
    HAL_PWREx_EnableOverDrive();

    /* Switch SYSCLK to the PLL with 5 flash wait states. */
    clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV4;
    clk.APB2CLKDivider = RCC_HCLK_DIV2;
    HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_5);
}
