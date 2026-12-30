/**
 * @file uc1.c
 * @brief The screen of the STM32F429I-DISC1: draws the Scene and the Dance that stage.h asks
 *        for, and hands the USER button to it. The App directs the stage over the Link; built
 *        with STAGE_DEMO, a script and a silent metronome (demo.h) do.
 *
 * main.c of the CubeMX project (Src/port/board/) calls uc1_init() once; the screen task in its
 * freertos.c then calls uc1_step() for ever.
 * The BSP starts SDRAM, the ILI9341 and the LTDC. Scenes are drawn in L8; each new frame is
 * expanded through a 32-entry RGB565 table into one of two SDRAM buffers, which LTDC layer 0
 * scans and swaps at vertical blank. The kit's button and gyroscope reach the Dance through io.h.
 * The green LED blinks on every beat of a Dance; the red LED marks a fault. demo_stats counts
 * what really reached the panel, to be read over SWD.
 */
#include "uc1.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cmsis_os2.h"
#include "stm32f429i_discovery_lcd.h"

#include "input.h"
#include "io.h"
#include "scene_draw.h"
#include "stage.h"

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
    .polar = (uint32_t *)WORK_BASE,
    .loaded = (uint8_t *)(WORK_BASE + 4u * PIXELS),
};

static uint16_t lut565[SHOW_PALETTE_SIZE];

#define TEMPOS 6 /* songs the statistics keep apart; the seventh adds to the first */

/** The five scene_t, and the Dance's opening on its own: it draws twice as much. */
#define PART_OPENING 5
#define PARTS 6

/** What one tempo showed, summed over its finished Dances. */
typedef struct {
    uint32_t bpm;
    uint32_t dances;       /* finished Dances */
    uint32_t ms;           /* their length together */
    uint32_t flips;        /* Flips that reached the panel */
    uint32_t missed;       /* Flips the beat called for but no frame showed */
    uint32_t worst_gap_ms; /* longest time one Flip stayed up; 167 is ideal at 6 per second */
} tempo_stats_t;

/** Read over SWD: build.py prints the address. Flips per second = flips * 1000 / ms. */
volatile struct {
    uint32_t magic; /* 'UC1D', set once the Board is up */
    tempo_stats_t tempo[TEMPOS];
    uint32_t frames[PARTS];         /* per part: frames drawn */
    uint32_t worst_frame_ms[PARTS]; /* per part: slowest drawing, without the wait for vertical blank */
    uint32_t gyro_id;               /* 0xD3, 0xD4 or 0xD5: the sensor; 0: none, no tilt; 0xFF: stub */
    uint32_t gyro_ready;            /* 1 once the kit has rested for a second and the zero is known */
    int32_t mdeg;                   /* tilt now, thousandths of a degree, positive clockwise */
    int32_t max_mdeg;               /* largest tilt either way; write 0 to start a drift test */
    int32_t lean;                   /* the same tilt in pixels at the neck */
    uint32_t worst_input_ms;        /* longest time from a change of tilt to the panel, in Dance */
    uint32_t presses;               /* USER button presses, bounces removed */
    uint32_t pauses;                /* presses that stopped the song */
    uint32_t resumes;               /* presses that let it go on */
    uint32_t paused;                /* 1 while it stands still */
    uint32_t worst_press_ms;        /* longest time from a press's first contact to its effect: the
                                     * last frame before a pause, or the song running again */
    uint32_t stalled;               /* 1 while the cat glares: no sound for longer than STALL_MS */
    uint32_t gyro_reads;            /* 100 more every second, or the angle is wrong */
} demo_stats;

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
    /* One table lookup per pixel; two pixels go out in one word, since each access to the SDRAM
     * costs far more than the lookup. Indices never pass the Palette's size. */
    uint32_t *out = (uint32_t *)dst;
    for (uint32_t i = 0; i < PIXELS; i += 2)
        *out++ = lut565[src[i]] | (uint32_t)lut565[src[i + 1]] << 16;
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
    /* VBR clears once the LTDC took the address; look again every millisecond. */
    const uint32_t t0 = HAL_GetTick();
    while ((LtdcHandler.Instance->SRCR & LTDC_SRCR_VBR) && HAL_GetTick() - t0 < VBLANK_WAIT_MS)
        osDelay(1);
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
static void add_dance(const stage_t *dance, uint32_t ms, const tempo_stats_t *run)
{
    volatile tempo_stats_t *s = &demo_stats.tempo[dance->song % TEMPOS];
    s->bpm = dance->bpm;
    s->dances += 1;
    s->ms += ms;
    s->flips += run->flips;
    s->missed += run->missed;
    if (run->worst_gap_ms > s->worst_gap_ms)
        s->worst_gap_ms = run->worst_gap_ms;
}

static uint32_t last; /* tick of the last step */

/** @brief Starts the display, the inputs and the stage (see uc1.h). */
void uc1_init(void)
{
    /* The idle task sleeps between frames; without the debug bit, SWD could then read demo_stats
     * only when it happens to catch the core awake. */
    HAL_DBGMCU_EnableDBGSleepMode();

    /* SDRAM, ILI9341 and LTDC through the BSP, then our layer; the polar tables need SDRAM. */
    make_lut();
    BSP_LCD_Init();
    layer_565((uint32_t)fbs[0]);
    BSP_LCD_DisplayOn();
    scene_draw_init(&WORK);
    io_init();
    demo_stats.gyro_id = io_gyro_id();

    last = HAL_GetTick();
    stage_init(last);
    demo_stats.magic = 0x44314355u; /* "UC1D" in memory order */
}

/** @brief One turn of the screen task (see uc1.h). */
void uc1_step(void)
{
    static tempo_stats_t run;
    static uint32_t drawn, back = 1, next_flip, shown_at;
    static uint32_t waiting_ms;
    static bool waiting;    /* an input the panel does not show yet, since waiting_ms */
    static show_in_t in;    /* what the Dance is drawn with */
    static show_in_t shown; /* what it was drawn with last */
    static stall_t stall;

    static stage_t stage;   /* what to show; before each look, what was shown */

    const uint32_t now = HAL_GetTick();
    const io_input_t kit = io_take();
    for (uint32_t began; io_next_press(&began);) {
        demo_stats.presses += 1;
        if (!stage_press(now))
            continue;
        /* From here on the old Flip stays, so the press has reached the panel. */
        if (stage.paused)
            demo_stats.resumes += 1;
        else
            demo_stats.pauses += 1;
        stage.paused = !stage.paused;
        if (now - began > demo_stats.worst_press_ms)
            demo_stats.worst_press_ms = now - began;
    }

    /* A Dance that just ended goes into the statistics, under the song it belonged to. */
    const stage_t before = stage;
    stage_look(now, &stage);
    if (stage.began) {
        if (before.scene == SCENE_DANCE)
            add_dance(&before, stage.dance_ms, &run);
        run = (tempo_stats_t){0};
        next_flip = 0;
    }
    if (stage.paused) {
        shown_at = now; /* a Flip held by a pause is not a slow Flip */
        io_beat(false);
    }
    /* A song that stands still, paused or with an empty Playout buffer, brings the cat down
     * after 1.0 s and makes it glare at 1.2 s. */
    const uint8_t fall = stall_step(&stall, stage.scene == SCENE_DANCE && stage.still, now - last);
    last = now;
    demo_stats.paused = stage.paused;
    /* Tilt and fall move a hundred times a second and more; they are taken over at the pace of
     * the frames. */
    if (now - drawn >= FRAME_MS) {
        in.stall = fall;
        in.lean = kit.lean;
        in.panic = kit.panic;
    }
    demo_stats.stalled = in.stall == STALL_DONE;
    if (stage.scene != SCENE_DANCE || in.stall)
        waiting = false; /* nothing leans here: the tilt is not late, it is not wanted */
    else if (kit.changed && !waiting) {
        waiting = true;
        waiting_ms = kit.change_ms;
    }
    /* A trembling hand can bring the lean back before a frame took it: then none is owed. */
    if (kit.lean == shown.lean && kit.panic == shown.panic)
        waiting = false;
    demo_stats.gyro_ready = io_gyro_ready();
    demo_stats.gyro_reads = io_gyro_reads();
    demo_stats.mdeg = kit.mdeg;
    demo_stats.lean = kit.lean;
    const int32_t size = kit.mdeg < 0 ? -kit.mdeg : kit.mdeg;
    if (size > demo_stats.max_mdeg)
        demo_stats.max_mdeg = size;

    /* Moving scenes run at FRAME_MS. An open Dance is asked every tick, so a Flip is drawn
     * within a millisecond of its time; most answers are "no change". */
    const bool open_dance = stage.scene == SCENE_DANCE && stage.t_ms >= SCENE_RELEASE_MS;
    const uint8_t *frame = NULL;
    if (open_dance || now - drawn >= FRAME_MS)
        frame = scene_draw(stage.scene, stage.t_ms, stage.beat ? &stage.at : NULL, stage.meter, &in,
                           stage.tag, stage.arc_q16);
    if (frame == NULL)
        return; /* nothing new: the task sleeps until the next tick */

    /* Into the back buffer, on to the panel, and swap. */
    expand(fbs[back], frame);
    const uint32_t cost = HAL_GetTick() - now;
    present((uint32_t)fbs[back]);
    back ^= 1u;
    drawn = now;
    shown = in;

    /* Count what the panel shows now, and blink the green LED on the first Flip of a beat. */
    const uint32_t part = stage.scene == SCENE_DANCE && !open_dance ? PART_OPENING : stage.scene;
    demo_stats.frames[part] += 1;
    if (cost > demo_stats.worst_frame_ms[part])
        demo_stats.worst_frame_ms[part] = cost;
    if (waiting && in.lean == kit.lean && in.panic == kit.panic) {
        const uint32_t delay = HAL_GetTick() - waiting_ms;
        if (delay > demo_stats.worst_input_ms)
            demo_stats.worst_input_ms = delay;
        waiting = false;
    }
    if (stage.beat)
        count_flip(&run, &stage.at, &next_flip, &shown_at, HAL_GetTick());
    io_beat(stage.beat && stage.at.flip == 0);
}
