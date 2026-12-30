/**
 * @file screen_stats.c
 * @brief The numbers behind N4, F7 and F8 (see screen_stats.h).
 */
#include "screen_stats.h"

#include "input.h"
#include "main.h"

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

/** Flips per second = flips * 1000 / ms. Sim/tools/run_uc1.py reads the words in this order. */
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
} screen_stats;

/* This turn, as stats_turn() was told. */
static stage_t stage;
static io_input_t kit;
static show_in_t in;

/* The Dance on stage. */
static tempo_stats_t run;
static uint32_t next_flip; /* number of the Flip due next; 0 before the first */
static uint32_t shown_at;  /* tick at which the last one came up */

/* The tilt: what the panel shows, and since when it has owed a newer one. */
static show_in_t shown;
static bool owed;
static uint32_t owed_since;

/** @brief Raises *worst to v. */
static void keep_worst(volatile uint32_t *worst, uint32_t v)
{
    if (v > *worst)
        *worst = v;
}

/** @brief Marks the numbers as valid (see screen_stats.h). */
void stats_start(void)
{
    /* The idle task sleeps between frames; without the debug bit, SWD could then read the numbers
     * only when it happens to catch the core awake. */
    HAL_DBGMCU_EnableDBGSleepMode();
    screen_stats.magic = 0x44314355u; /* "UC1D" in memory order */
}

/** @brief Counts a press (see screen_stats.h). */
void stats_press(bool acted, uint32_t took_ms)
{
    screen_stats.presses += 1;
    if (!acted)
        return;
    if (screen_stats.paused)
        screen_stats.resumes += 1;
    else
        screen_stats.pauses += 1;
    screen_stats.paused = !screen_stats.paused;
    keep_worst(&screen_stats.worst_press_ms, took_ms);
}

/** @brief Adds the finished Dance to the statistics of its tempo. */
static void add_dance(uint32_t song, uint32_t bpm, uint32_t ms)
{
    volatile tempo_stats_t *s = &screen_stats.tempo[song % TEMPOS];
    s->bpm = bpm;
    s->dances += 1;
    s->ms += ms;
    s->flips += run.flips;
    s->missed += run.missed;
    keep_worst(&s->worst_gap_ms, run.worst_gap_ms);
}

/** @brief Follows the tilt: from its first change until a frame shows it, the panel owes it. */
static void follow_tilt(void)
{
    if (stage.scene != SCENE_DANCE || in.stall)
        owed = false; /* nothing leans here: the tilt is not late, it is not wanted */
    else if (kit.changed && !owed) {
        owed = true;
        owed_since = kit.change_ms;
    }
    /* A trembling hand can bring the lean back before a frame took it: then none is owed. */
    if (kit.lean == shown.lean && kit.panic == shown.panic)
        owed = false;
}

/** @brief Takes over the turn (see screen_stats.h). */
void stats_turn(const stage_t *now_stage, const io_input_t *now_kit, const show_in_t *now_in)
{
    /* A Dance that just ended counts under the song it belonged to, the one of the turn before. */
    if (now_stage->began) {
        if (stage.scene == SCENE_DANCE)
            add_dance(stage.song, stage.bpm, now_stage->dance_ms);
        run = (tempo_stats_t){0};
        next_flip = 0;
    }
    stage = *now_stage;
    kit = *now_kit;
    in = *now_in;
    if (stage.paused)
        shown_at = HAL_GetTick(); /* a Flip held by a pause is not a slow Flip */
    follow_tilt();

    screen_stats.paused = stage.paused;
    screen_stats.stalled = in.stall == STALL_DONE;
    screen_stats.gyro_id = kit.gyro_id;
    screen_stats.gyro_ready = kit.gyro_ready;
    screen_stats.gyro_reads = kit.gyro_reads;
    screen_stats.mdeg = kit.mdeg;
    screen_stats.lean = kit.lean;
    const int32_t size = kit.mdeg < 0 ? -kit.mdeg : kit.mdeg;
    if (size > screen_stats.max_mdeg)
        screen_stats.max_mdeg = size;
}

/** @brief Counts the Flip that came up at tick now, and those that never did. */
static void count_flip(uint32_t now)
{
    /* Flips are numbered through the Dance; a jump in the number is a Flip nobody saw. */
    const uint32_t index = stage.at.beat * stage.at.flips + stage.at.flip;
    if (next_flip != 0 && index < next_flip)
        return;
    if (next_flip != 0 && now - shown_at > run.worst_gap_ms)
        run.worst_gap_ms = now - shown_at;
    run.flips += 1;
    run.missed += index - next_flip;
    next_flip = index + 1;
    shown_at = now;
}

/** @brief Counts what the panel shows now (see screen_stats.h). */
void stats_frame(uint32_t work_ms)
{
    const uint32_t now = HAL_GetTick();
    const bool opening = stage.scene == SCENE_DANCE && !stage_dance_open(&stage);
    const uint32_t part = opening ? PART_OPENING : stage.scene;
    screen_stats.frames[part] += 1;
    keep_worst(&screen_stats.worst_frame_ms[part], work_ms);

    shown = in;
    if (owed && in.lean == kit.lean && in.panic == kit.panic) {
        keep_worst(&screen_stats.worst_input_ms, now - owed_since);
        owed = false;
    }
    if (stage.beat)
        count_flip(now);
}
