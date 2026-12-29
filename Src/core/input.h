/**
 * @file input.h
 * @brief What the kit's gyroscope and USER button mean to Dam Dam (features F7 and F8).
 *
 * Integer math only and no HAL, so the kit, Renode and the App's virtual board run the same rules.
 *
 * Tilt. The kit has a gyroscope and no gravity sensor: it knows how fast it turns, never how far.
 * The angle is therefore the sum of the turn rates ("integration"). Two rules keep it honest:
 * rates inside a dead zone count as standing still, and the angle leaks back to 0 with time
 * constant TILT_TAU_MS. So sensor bias cannot make the cat drift, and a kit held tilted lets the
 * cat stand up again after a few seconds.
 *
 * Direction: turning the kit like a steering wheel, screen towards the viewer. Positive is
 * clockwise as the viewer sees it, and leans the cat to the right.
 */
#ifndef INPUT_H
#define INPUT_H

#include <stdbool.h>
#include <stdint.h>

#define TILT_MAX_MDEG 30000      /* the angle never goes past 30 degrees (user, 29-12-2026) */
#define TILT_DEAD_MDPS 2000      /* turn rates below 2 degrees a second are noise */
#define TILT_TAU_MS 3000         /* the angle leaks to 1/e in 3 s */
#define TILT_PANIC_ON_MDEG 20000 /* the startled face appears here ... */
#define TILT_PANIC_OFF_MDEG 15000 /* ... and stays until here, so it cannot flicker */
#define BUTTON_STABLE_MS 20      /* a level counts once it has held this long */
#define STALL_MS 1200            /* the song has stood still this long when the cat glares (user, 29-12-2026) */
#define STALL_FALL_MS 200        /* the last part of it: the cat comes down to the ground (user, 30-12-2026) */
#define STALL_DONE 255           /* stall_step's value once the cat is down and glares */
/* USER has to be held this long to stop the song (user, 30-12-2026): 1 s, so that the cat starts
 * to fall in the very moment the music stops. */
#define PAUSE_HOLD_MS (STALL_MS - STALL_FALL_MS)

/** The kit's tilt. The angle is in millionths of a degree, so one 1 ms step loses nothing:
 *  thousandths of a degree a second times milliseconds is exactly that unit. */
typedef struct {
    int32_t udeg;
    bool panic;
} tilt_t;

/** One debounced button. Start from all zeros: released. */
typedef struct {
    bool down;     /* the accepted level */
    uint32_t held; /* how long the raw level has disagreed with it, ms */
} button_t;

/** The pause made with the USER button (F7). Start from all zeros: the song runs. */
typedef struct {
    bool paused;
    bool holding; /* a press that began while the song ran is still down ... */
    uint32_t ms;  /* ... for this long */
} pause_t;

/** How long the song has stood still. Start from all zeros: it runs. */
typedef struct {
    bool stalled;
    uint32_t ms; /* since the first stalled call, at most STALL_MS */
} stall_t;

/**
 * @brief Adds one gyroscope reading.
 * @param rate_mdps turn rate about the axis out of the screen, thousandths of a degree a second,
 *        positive clockwise as the viewer sees it, zero offset already removed
 * @param dt_ms time since the previous reading; at most 100 ms is counted
 */
void tilt_step(tilt_t *t, int32_t rate_mdps, uint32_t dt_ms);

/** @brief The angle in thousandths of a degree, -TILT_MAX_MDEG..TILT_MAX_MDEG. */
int32_t tilt_mdeg(const tilt_t *t);

/**
 * @brief How far the cat's neck moves sideways at this angle, in screen pixels at SHOW_ZOOM.
 *
 * The neck sits 72 px above the feet, which stay put, so this is 72 * tan(angle): 41 px at 30
 * degrees. show_in_t takes it as its lean.
 */
int16_t tilt_lean(const tilt_t *t);

/**
 * @brief Feeds the raw button level; pause_step says what a press does.
 * @return true exactly once per press, when the pressed level has held BUTTON_STABLE_MS.
 */
bool button_step(button_t *b, bool raw_down, uint32_t dt_ms);

/**
 * @brief The USER button's rule: held for PAUSE_HOLD_MS it stops the song, and the next press, however
 *        short, plays on at once. A shorter touch of a running song changes nothing.
 * @param song a song is on (the Dance); without one the button does nothing
 * @param pressed button_step reported a press since the previous call
 * @param down the button's accepted level now, button_t.down
 * @param dt_ms time since the previous call
 * @return true when a pause began or ended in this call; p->paused says which
 */
bool pause_step(pause_t *p, bool song, bool pressed, bool down, uint32_t dt_ms);

/**
 * @brief Follows whether the song stands still, for whatever reason: a pause, or no data.
 * @param stalled no sample sounds now, although the song has not ended; also true while
 *        pause_t.holding, so that the cat's fall begins when the held button stops the song
 * @param dt_ms time since the previous call
 * @return how far the cat has come down, for show_in_t's stall. 0 while the song runs and for the
 *         first STALL_MS - STALL_FALL_MS (1 s) after the first stalled call; then rising from 1 to
 *         STALL_DONE over STALL_FALL_MS. Back to 0 as soon as the song runs again.
 */
uint8_t stall_step(stall_t *s, bool stalled, uint32_t dt_ms);

#endif
