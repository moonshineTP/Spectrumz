/**
 * @file input.c
 * @brief Tilt from the gyroscope, presses from the USER button, and a song that stands still
 *        (see input.h); integer math only.
 */
#include "input.h"

#define UDEG_PER_MDEG 1000
#define TILT_DT_CAP_MS 100u /* a longer gap is a stall, not a turn */
#define LEAN_STEP_MDEG 5000 /* spacing of the LEAN_Q8 table */

/* 72 * tan(angle) in Q8 px at 0, 5, ..., 30 degrees; straight lines between them are within 0.1 px. */
static const int32_t LEAN_Q8[] = {0, 1613, 3250, 4939, 6709, 8595, 10642};
_Static_assert((sizeof LEAN_Q8 / sizeof LEAN_Q8[0] - 1) * LEAN_STEP_MDEG == TILT_MAX_MDEG,
               "the lean table ends at the largest angle");
_Static_assert(TILT_PANIC_OFF_MDEG < TILT_PANIC_ON_MDEG && TILT_PANIC_ON_MDEG <= TILT_MAX_MDEG,
               "the startled face can appear, and lets go lower than it starts");

/** @brief Adds one gyroscope reading (see input.h). */
void tilt_step(tilt_t *t, int32_t rate_mdps, uint32_t dt_ms)
{
    const int64_t dt = dt_ms < TILT_DT_CAP_MS ? dt_ms : TILT_DT_CAP_MS;
    const int64_t max = (int64_t)TILT_MAX_MDEG * UDEG_PER_MDEG;
    int64_t a = t->udeg;

    /* Integrate the turn; inside the dead zone the kit stands still. */
    if (rate_mdps >= TILT_DEAD_MDPS || rate_mdps <= -TILT_DEAD_MDPS)
        a += rate_mdps * dt;

    /* Leak towards 0, rounded up so that the angle really gets there. */
    const int64_t size = a < 0 ? -a : a;
    const int64_t leak = (size * dt + TILT_TAU_MS - 1) / TILT_TAU_MS;
    a = a < 0 ? a + leak : a - leak;

    /* Never past the largest angle. */
    t->udeg = (int32_t)(a > max ? max : a < -max ? -max : a);

    /* The startled face comes on at one angle and goes off at a smaller one. */
    const int32_t m = tilt_mdeg(t), abs_m = m < 0 ? -m : m;
    if (abs_m >= TILT_PANIC_ON_MDEG)
        t->panic = true;
    else if (abs_m <= TILT_PANIC_OFF_MDEG)
        t->panic = false;
}

/** @brief The angle in thousandths of a degree. */
int32_t tilt_mdeg(const tilt_t *t)
{
    return t->udeg / UDEG_PER_MDEG;
}

/** @brief Sideways shift of the neck, 72 * tan(angle) px, cut towards 0 (see input.h). */
int16_t tilt_lean(const tilt_t *t)
{
    /* Work on the size of the angle, so left and right mirror exactly. */
    const int32_t m = tilt_mdeg(t), abs_m = m < 0 ? -m : m;
    const int32_t i = abs_m / LEAN_STEP_MDEG, part = abs_m % LEAN_STEP_MDEG;
    /* Straight line between two table entries; the last entry has nothing after it. */
    int32_t q8 = LEAN_Q8[i];
    if (part)
        q8 += (LEAN_Q8[i + 1] - LEAN_Q8[i]) * part / LEAN_STEP_MDEG;
    return (int16_t)(m < 0 ? -(q8 >> 8) : q8 >> 8);
}

/** @brief Debounces the raw level and reports each press once (see input.h). */
bool button_step(button_t *b, bool raw_down, uint32_t dt_ms)
{
    /* The raw level agrees with the accepted one: any bounce so far is forgotten. */
    if (raw_down == b->down) {
        b->held = 0;
        return false;
    }
    /* First sight of the other level: start counting now. How long it lasted before this call is
     * unknown, so one stray reading never counts as a press, however rarely the port polls. */
    if (b->held == 0) {
        b->held = 1;
        return false;
    }
    b->held += dt_ms;
    if (b->held <= BUTTON_STABLE_MS)
        return false;
    /* It has held long enough: accept it, and report only the way down. */
    b->down = raw_down;
    b->held = 0;
    return raw_down;
}

/** @brief Stops the song when the button is held, plays on at the next press (see input.h). */
bool pause_step(pause_t *p, bool song, bool pressed, bool down, uint32_t dt_ms)
{
    /* No song: nothing to stop. */
    if (!song) {
        *p = (pause_t){0};
        return false;
    }
    if (pressed) {
        /* A resting song plays on. This press is not timed, so holding it cannot stop the song again. */
        const bool resumed = p->paused;
        *p = (pause_t){.holding = !resumed};
        return resumed;
    }
    /* Let go too early: only a touch. */
    if (!down)
        p->holding = false;
    if (!p->holding)
        return false;
    p->ms += dt_ms;
    if (p->ms < PAUSE_HOLD_MS)
        return false;
    *p = (pause_t){.paused = true};
    return true;
}

/** @brief Follows whether the song stands still (see input.h). */
uint8_t stall_step(stall_t *s, bool stalled, uint32_t dt_ms)
{
    /* The song runs, or has only just stopped: the count starts at 0, for what came before this
     * call still sounded. */
    if (!stalled || !s->stalled) {
        *s = (stall_t){stalled, 0};
        return 0;
    }
    /* Count up to the limit and no further, so a long pause cannot overflow. */
    const uint32_t left = STALL_MS - s->ms;
    s->ms += dt_ms < left ? dt_ms : left;
    /* Nothing happens at first; then 1..STALL_DONE spread evenly over the fall. */
    if (s->ms < STALL_MS - STALL_FALL_MS)
        return 0;
    return (uint8_t)(1 + (s->ms - (STALL_MS - STALL_FALL_MS)) * (STALL_DONE - 1) / STALL_FALL_MS);
}
