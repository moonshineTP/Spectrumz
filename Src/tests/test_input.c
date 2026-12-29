/**
 * @file test_input.c
 * @brief Host tests for input.h (tilt, startled face, button, stall) and for what show_update_in does
 *        with them.
 *
 * Optional argv[1] = dump prefix: writes <prefix>_tilt.bin, an ARGB8888 strip of 240 x 320 frames
 * for Sim/tools/strip_preview.py (--per-row 5): one row per Dance, tilted -30, -15, 0, 15, 30 degrees;
 * and <prefix>_stall.bin (--per-row 5): one row per Dance: playing, twice on the way down, down, playing.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"
#include "show.h"

#include "../art/damdam.h"

#define CHECK(cond) (void)((cond) || (fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond), ++failures))
#define MDEG 1000 /* thousandths per degree */
#define GROUND 259 /* the ground line: the first row below the standing cat, GROUND_Y in show.c */

static int failures;

/** @brief Feeds a constant turn rate for ms milliseconds, dt at a time. */
static void turn(tilt_t *t, int32_t rate_mdps, uint32_t ms, uint32_t dt)
{
    for (uint32_t k = 0; k < ms; k += dt)
        tilt_step(t, rate_mdps, dt);
}

/** @brief A tilt that stands at mdeg, with the startled face it would have on the way up. */
static tilt_t standing_at(int32_t mdeg)
{
    return (tilt_t){mdeg * 1000, abs(mdeg) >= TILT_PANIC_ON_MDEG};
}

/* ------------------------------------------------------------------ tilt */

/** @brief Integration: 90 deg/s for a third of a second is about 30 degrees, at any polling rate. */
static void test_turn(void)
{
    static const uint32_t steps[] = {1, 3, 9, 33};
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        tilt_t t = {0};
        turn(&t, 90 * MDEG, 333, steps[i]);
        /* The leak takes a little on the way: 270 * (1 - exp(-0.111)) = 28.4 degrees. */
        CHECK(tilt_mdeg(&t) > 28 * MDEG && tilt_mdeg(&t) <= 30 * MDEG);
    }
    /* A stalled port counts at most 100 ms of a turn. */
    tilt_t a = {0}, b = {0};
    tilt_step(&a, 50 * MDEG, 100);
    tilt_step(&b, 50 * MDEG, 60000);
    CHECK(a.udeg == b.udeg && a.udeg > 0);
    /* No time, no change. */
    tilt_step(&b, 50 * MDEG, 0);
    CHECK(a.udeg == b.udeg);
}

/** @brief The angle stops at 30 degrees both ways, even at the largest reading. */
static void test_clamp(void)
{
    static const int32_t rates[] = {90 * MDEG, 2000 * MDEG, INT32_MAX};
    for (unsigned i = 0; i < sizeof rates / sizeof rates[0]; ++i) {
        tilt_t r = {0}, l = {0};
        for (int k = 0; k < 1000; ++k) {
            tilt_step(&r, rates[i], 10);
            tilt_step(&l, -rates[i], 10);
            CHECK(tilt_mdeg(&r) <= TILT_MAX_MDEG && tilt_mdeg(&l) >= -TILT_MAX_MDEG);
        }
        CHECK(tilt_mdeg(&r) == TILT_MAX_MDEG && tilt_mdeg(&l) == -TILT_MAX_MDEG);
    }
    tilt_t t = {0};
    tilt_step(&t, INT32_MIN, 100);
    CHECK(tilt_mdeg(&t) == -TILT_MAX_MDEG);
}

/** @brief Left is the mirror image of right, step by step, in angle, lean and face. */
static void test_mirror(void)
{
    tilt_t r = {0}, l = {0};
    srand(1);
    for (int k = 0; k < 20000; ++k) {
        int32_t rate = (rand() % 400001) - 200000;
        uint32_t dt = (uint32_t)(rand() % 40);
        tilt_step(&r, rate, dt);
        tilt_step(&l, -rate, dt);
        CHECK(r.udeg == -l.udeg && r.panic == l.panic && tilt_lean(&r) == -tilt_lean(&l));
    }
}

/** @brief 72 * tan(angle), cut towards 0, over the whole range: 41 px at 30 degrees, no jumps. */
static void test_lean(void)
{
    CHECK(tilt_lean(&(tilt_t){0}) == 0);
    int16_t prev = 0;
    for (int32_t m = 0; m <= TILT_MAX_MDEG; m += 10) {
        tilt_t t = standing_at(m);
        double px = 72.0 * tan(m / 1000.0 * 3.14159265358979 / 180.0);
        CHECK(tilt_lean(&t) <= px + 0.15 && tilt_lean(&t) > px - 1.05);
        CHECK(tilt_lean(&t) >= prev && tilt_lean(&t) <= prev + 1);
        prev = tilt_lean(&t);
    }
    CHECK(prev == 41);
}

/** @brief A kit at rest: 60 s of +-0.5 deg/s noise on a 1 deg/s offset leaves the cat upright. */
static void test_no_drift(void)
{
    srand(2);
    for (int sign = -1; sign <= 1; sign += 2) {
        tilt_t t = {0};
        for (uint32_t ms = 0; ms < 60000; ++ms) {
            tilt_step(&t, sign * 1000 + rand() % 1001 - 500, 1);
            CHECK(tilt_lean(&t) == 0);
        }
        CHECK(tilt_mdeg(&t) == 0);
    }
}

/** @brief A kit held tilted lets the cat stand up again: 1/e after 3 s, then all the way to 0. */
static void test_leak(void)
{
    static const uint32_t steps[] = {1, 10, 100};
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        tilt_t t = standing_at(30 * MDEG);
        turn(&t, 0, TILT_TAU_MS, steps[i]);
        /* 30 / e = 11.04 degrees; the 100 ms steps are a little off the smooth curve. */
        CHECK(abs(tilt_mdeg(&t) - 11036) < 250);
        turn(&t, 0, 60000, steps[i]);
        CHECK(t.udeg == 0 && !t.panic);
    }
}

/** @brief The startled face: on at 20 degrees, off at 15, whatever it was in between. */
static void test_panic(void)
{
    /* Up, then down again, watching where the face changes. */
    tilt_t t = {0};
    while (!t.panic && tilt_mdeg(&t) < TILT_MAX_MDEG) {
        CHECK(tilt_mdeg(&t) < TILT_PANIC_ON_MDEG);
        tilt_step(&t, 60 * MDEG, 1);
    }
    CHECK(t.panic && tilt_mdeg(&t) >= TILT_PANIC_ON_MDEG && tilt_mdeg(&t) < TILT_PANIC_ON_MDEG + 100);
    while (t.panic && t.udeg) {
        CHECK(tilt_mdeg(&t) > TILT_PANIC_OFF_MDEG);
        tilt_step(&t, 0, 1);
    }
    CHECK(!t.panic && tilt_mdeg(&t) <= TILT_PANIC_OFF_MDEG && tilt_mdeg(&t) > TILT_PANIC_OFF_MDEG - 100);
    /* Shaking between the two angles changes nothing: calm stays calm, startled stays startled.
     * The mean of the two rates, 5.5 deg/s, makes up for the leak at 16.5 degrees. */
    tilt_t calm = {17000 * 1000, false}, startled = {17000 * 1000, true};
    for (int k = 0; k < 200; ++k) {
        tilt_step(&calm, k & 1 ? -35 * MDEG : 46 * MDEG, 10);
        tilt_step(&startled, k & 1 ? -35 * MDEG : 46 * MDEG, 10);
        CHECK(tilt_mdeg(&calm) > TILT_PANIC_OFF_MDEG && tilt_mdeg(&calm) < TILT_PANIC_ON_MDEG);
        CHECK(!calm.panic && startled.panic && calm.udeg == startled.udeg);
    }
}

/** @brief The cat visibly answers a sudden turn within 100 ms at 30 polls a second. */
static void test_quick(void)
{
    tilt_t t = {0};
    turn(&t, 30 * MDEG, 99, 33);
    CHECK(tilt_lean(&t) >= 3);
}

/* ------------------------------------------------------------------ button */

/** @brief Feeds a raw level for ms milliseconds, dt at a time; returns the presses reported. */
static int hold(button_t *b, bool level, uint32_t ms, uint32_t dt)
{
    int n = 0;
    for (uint32_t k = 0; k < ms; k += dt)
        n += button_step(b, level, dt);
    return n;
}

/** @brief 20 presses whose edges bounce for up to 12 ms are exactly 20 presses. */
static void test_bounce(void)
{
    button_t b = {0};
    int n = 0;
    srand(3);
    for (int press = 0; press < 20; ++press) {
        for (int k = 0; k < 12; ++k)
            n += button_step(&b, rand() & 1, 1);
        CHECK(n == press); /* not while it still bounces */
        n += hold(&b, true, 80 + (uint32_t)rand() % 200, 1);
        CHECK(n == press + 1 && b.down);
        for (int k = 0; k < 12; ++k)
            n += button_step(&b, rand() & 1, 1);
        n += hold(&b, false, 80 + (uint32_t)rand() % 200, 1);
        CHECK(n == press + 1 && !b.down);
    }
    CHECK(n == 20);
}

/** @brief Timing: 20 ms of a steady level, no answer to a glitch, and under 100 ms at a slow poll. */
static void test_press_timing(void)
{
    /* Polled every millisecond, the press lands when the level has held 20 ms. */
    button_t b = {0};
    CHECK(hold(&b, true, 20, 1) == 0);
    CHECK(button_step(&b, true, 1));
    CHECK(hold(&b, true, 5000, 1) == 0); /* a long hold is one press */
    /* A single stray reading is no press, even when the port polls rarely. */
    b = (button_t){0};
    CHECK(!button_step(&b, true, 100) && !button_step(&b, false, 100) && !b.down);
    /* At 30 polls a second the second reading already counts. */
    b = (button_t){0};
    CHECK(hold(&b, true, 66, 33) == 1);
}

/* ------------------------------------------------------------------ pause */

/** @brief Holds the accepted level for ms, dt at a time; returns how often the song stopped or went on. */
static int touch(pause_t *p, uint32_t ms, uint32_t dt)
{
    int n = pause_step(p, true, true, true, dt);
    for (uint32_t k = dt; k <= ms; k += dt)
        n += pause_step(p, true, false, true, dt);
    return n;
}

/** @brief F7: held for 1 s the button stops the song, any press plays on, a touch does nothing. */
static void test_pause(void)
{
    static const uint32_t steps[] = {1, 10, 33, 100};
    CHECK(PAUSE_HOLD_MS == 1000);
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        const uint32_t dt = steps[i];
        pause_t p = {0};
        /* Many touches, each let go just before 1 s, never add up. */
        for (int k = 0; k < 20; ++k) {
            CHECK(!touch(&p, 1000 - dt, dt) && !p.paused);
            CHECK(!pause_step(&p, true, false, false, dt) && !p.holding);
        }
        for (int k = 0; k < 10; ++k) {
            /* 1 s stops it, once, however long the button stays down after that. */
            CHECK(touch(&p, 1000 + dt - 1, dt) == 1 && p.paused);
            CHECK(!pause_step(&p, true, false, true, 5000) && p.paused);
            CHECK(!pause_step(&p, true, false, false, 5000) && p.paused);
            /* The next press plays on at once, and holding that same press never stops it again. */
            CHECK(pause_step(&p, true, true, true, dt) && !p.paused);
            for (uint32_t ms = 0; ms < 3000; ms += dt)
                CHECK(!pause_step(&p, true, false, true, dt) && !p.paused);
            CHECK(!pause_step(&p, true, false, false, dt) && !p.paused);
        }
    }
}

/** @brief Outside a song the button does nothing, and a press begun there does not reach into the song. */
static void test_pause_no_song(void)
{
    pause_t p = {0};
    CHECK(!pause_step(&p, false, true, true, 33));
    for (int k = 0; k < 100; ++k)
        CHECK(!pause_step(&p, false, false, true, 33) && !p.paused);
    for (int k = 0; k < 100; ++k)
        CHECK(!pause_step(&p, true, false, true, 33) && !p.paused);
    /* The song's end forgets a half finished hold. */
    CHECK(!pause_step(&p, true, true, true, 33) && p.holding);
    CHECK(!pause_step(&p, false, false, true, 900) && !p.holding);
    CHECK(!pause_step(&p, true, false, true, 900) && !p.paused);
}

/** @brief The cat starts to fall in the very call that stops the song, and glares 0.2 s later. */
static void test_pause_fall(void)
{
    static const uint32_t steps[] = {1, 10, 33, 100};
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        pause_t p = {0};
        stall_t s = {0};
        uint32_t paused_at = 0, down_at = 0;
        for (uint32_t ms = 0; ms < 3000; ms += steps[i]) {
            if (pause_step(&p, true, ms == 0, true, steps[i]))
                paused_at = ms;
            const uint8_t fall = stall_step(&s, p.paused || p.holding, steps[i]);
            CHECK((fall > 0) == p.paused);
            if (fall == STALL_DONE && !down_at)
                down_at = ms;
        }
        CHECK(paused_at >= 1000 && paused_at < 1000 + steps[i]);
        CHECK(down_at >= 1200 && down_at < 1200 + steps[i]);
        /* Playing on brings it back up at once. */
        CHECK(pause_step(&p, true, true, true, steps[i]) && !p.paused);
        CHECK(!stall_step(&s, p.paused || p.holding, steps[i]));
    }
}

/* ------------------------------------------------------------------ stall */

/** @brief Nothing for 1 s, coming down for 0.2 s, down from 1.2 s on, over at once, at any polling rate. */
static void test_stall_time(void)
{
    static const uint32_t steps[] = {1, 10, 33, 100, 1199, 1200, 5000};
    CHECK(STALL_MS == 1200 && STALL_FALL_MS == 200 && STALL_DONE == 255);
    for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
        stall_t s = {0};
        CHECK(!stall_step(&s, false, steps[i]));
        /* The first stalled call starts at 0, however long ago the previous one was. */
        CHECK(!stall_step(&s, true, steps[i]));
        for (uint32_t ms = steps[i]; ms < 6000; ms += steps[i]) {
            int v = stall_step(&s, true, steps[i]);
            CHECK(ms < 1000 ? v == 0 : ms < 1200 ? v == 1 + (int)(ms - 1000) * 254 / 200 && v < 255 : v == 255);
        }
        CHECK(!stall_step(&s, false, steps[i]));
        /* The next stall starts from the beginning. */
        CHECK(!stall_step(&s, true, steps[i]));
    }
    /* Many short gaps never add up to a stall; an endless pause never wraps around. */
    stall_t s = {0};
    for (int k = 0; k < 100; ++k) {
        for (int j = 0; j < 30; ++j)
            CHECK(!stall_step(&s, true, 33));
        CHECK(!stall_step(&s, false, 33));
    }
    stall_step(&s, true, 33);
    for (int k = 0; k < 5; ++k)
        CHECK(stall_step(&s, true, UINT32_MAX) == 255 && stall_step(&s, true, 33) == 255 && stall_step(&s, true, 0) == 255);
}

/* ------------------------------------------------------------------ show_update_in */

/** @brief Beat position on beat `beat`, Flip `flip` of 3. */
static beat_pos_t at(uint32_t beat, uint32_t flip, uint8_t meter)
{
    return (beat_pos_t){.beat = beat, .count = (int32_t)beat, .flip = flip, .flips = 3,
                        .bar_beat = (uint8_t)(meter ? beat % meter : 0)};
}

/** @brief Draws one frame from scratch into fb. */
static void draw(show_fb_t fb, const beat_pos_t *p, uint8_t meter, const show_in_t *in)
{
    show_t s = {0};
    CHECK(show_update_in(&s, fb, p, meter, in));
}

/** @brief Cat pixels in the rows [0, y1). */
static int cat_pixels(const show_fb_t fb, int y1)
{
    int n = 0;
    for (int y = 0; y < y1; ++y)
        for (int x = 0; x < SHOW_W; ++x)
            n += fb[y][x] >= SHOW_ART_BASE;
    return n;
}

/** @brief Without inputs, or with all of them zero, every frame is show_update's. */
static void test_show_neutral(void)
{
    static show_fb_t want, got;
    for (uint8_t meter = 0; meter <= 8; ++meter)
        for (uint32_t j = 0; j < 24; ++j) {
            beat_pos_t p = at(j / 3, j % 3, meter);
            show_t s = {0};
            CHECK(show_update(&s, want, &p, meter));
            draw(got, &p, meter, NULL);
            CHECK(memcmp(want, got, sizeof want) == 0);
            draw(got, &p, meter, &(show_in_t){0});
            CHECK(memcmp(want, got, sizeof want) == 0);
        }
}

/** @brief It redraws on a Flip or when lean, panic or stall changed, and at no other time. */
static void test_show_redraw(void)
{
    static show_fb_t fb;
    show_t s = {0};
    beat_pos_t p = at(4, 1, 4), next = at(4, 2, 4);
    show_in_t in = {0};
    CHECK(show_update_in(&s, fb, &p, 4, &in) && !show_update_in(&s, fb, &p, 4, &in));
    CHECK(!show_update_in(&s, fb, &p, 4, NULL) && !show_update(&s, fb, &p, 4));
    in.lean = 5;
    CHECK(show_update_in(&s, fb, &p, 4, &in) && !show_update_in(&s, fb, &p, 4, &in));
    in.panic = true;
    CHECK(show_update_in(&s, fb, &p, 4, &in) && !show_update_in(&s, fb, &p, 4, &in));
    in.stall = 90;
    CHECK(show_update_in(&s, fb, &p, 4, &in) && !show_update_in(&s, fb, &p, 4, &in));
    in.stall = STALL_DONE;
    CHECK(show_update_in(&s, fb, &p, 4, &in) && !show_update_in(&s, fb, &p, 4, &in));
    CHECK(show_update_in(&s, fb, &next, 4, &in) && !show_update_in(&s, fb, &next, 4, &in));
    /* Letting go of all of them is a change too, also outside the Beat map. */
    CHECK(show_update_in(&s, fb, &next, 4, NULL) && show_update_in(&s, fb, NULL, 4, NULL));
    CHECK(show_update_in(&s, fb, NULL, 4, &in) && !show_update_in(&s, fb, NULL, 4, &in));
}

/** @brief The head never leaves the screen, in any Dance, at any lean; the lean mirrors at rest. */
static void test_show_head_room(void)
{
    static show_fb_t rest, fb;
    static const int16_t leans[] = {-32768, -60, -41, -20, 20, 41, 60, 32767};
    for (uint8_t meter = 2; meter <= 7; ++meter)
        for (uint32_t j = 0; j < 36; ++j) {
            beat_pos_t p = at(j / 3, j % 3, meter);
            draw(rest, &p, meter, NULL);
            /* Rows above the body hold only the head: every one of its pixels must survive. */
            show_rig_t rig = show_rig(&p, meter);
            int16_t bx, by, hx, hy;
            show_place(&rig, &bx, &by, &hx, &hy);
            for (unsigned i = 0; i < sizeof leans / sizeof leans[0]; ++i) {
                draw(fb, &p, meter, &(show_in_t){leans[i], false, false});
                CHECK(cat_pixels(fb, by) == cat_pixels(rest, by));
            }
        }
    /* At rest a lean of 41 moves the ears by 37 px, 90 % of it, and stays off the edge; even an
     * impossible lean stops 2 px short of it. */
    int first[3] = {SHOW_W, SHOW_W, SHOW_W}, last[3] = {-1, -1, -1};
    static const int16_t three[] = {0, 41, 32767};
    for (int i = 0; i < 3; ++i) {
        draw(fb, NULL, 4, &(show_in_t){three[i], false, false});
        for (int y = 0; y < 150; ++y)
            for (int x = 0; x < SHOW_W; ++x)
                if (fb[y][x] >= SHOW_ART_BASE) {
                    first[i] = x < first[i] ? x : first[i];
                    last[i] = x > last[i] ? x : last[i];
                }
    }
    CHECK(first[1] == first[0] + 37 && last[1] == last[0] + 37 && last[2] == SHOW_W - 3);
}

/** @brief Even at 30 degrees either way, in any Dance, the cat stays 2 px clear of the screen's sides. */
static void test_show_tilt_clear(void)
{
    static show_fb_t fb;
    for (int side = -1; side <= 1; side += 2) {
        tilt_t t = standing_at(side * TILT_MAX_MDEG);
        for (uint8_t meter = 2; meter <= 7; ++meter)
            for (uint32_t j = 0; j < 12 * 6; ++j) {
                beat_pos_t p = {.beat = j / 6, .count = (int32_t)(j / 6), .flip = j % 6, .flips = 6,
                                .bar_beat = (uint8_t)(j / 6 % meter)};
                draw(fb, &p, meter, &(show_in_t){tilt_lean(&t), t.panic, false});
                int edge = 0;
                for (int y = 0; y < SHOW_H; ++y)
                    edge += fb[y][0] >= SHOW_ART_BASE || fb[y][1] >= SHOW_ART_BASE || fb[y][SHOW_W - 2] >= SHOW_ART_BASE ||
                            fb[y][SHOW_W - 1] >= SHOW_ART_BASE;
                CHECK(edge == 0);
            }
    }
}

/** @brief Feet, shadow, glow and footer stay where they are, and so do the notes beside the cat. */
static void test_show_feet_stay(void)
{
    static show_fb_t rest, fb;
    for (uint8_t meter = 2; meter <= 7; ++meter)
        for (uint32_t j = 0; j < 36; ++j) {
            beat_pos_t p = at(j / 3, j % 3, meter);
            show_rig_t rig = show_rig(&p, meter);
            int16_t bx, by, hx, hy;
            show_place(&rig, &bx, &by, &hx, &hy);
            draw(rest, &p, meter, NULL);
            for (int lean = -41; lean <= 41; lean += 82) {
                draw(fb, &p, meter, &(show_in_t){(int16_t)lean, false, false});
                /* From the cat's last art row down, nothing moved. */
                int sole = by + 100; /* 37 art rows of 2.7 px */
                CHECK(memcmp(rest[sole], fb[sole], sizeof fb - (size_t)sole * SHOW_W) == 0);
                /* Elsewhere a pixel may differ only where the cat is, or was. */
                for (int y = 0; y < sole; ++y)
                    for (int x = 0; x < SHOW_W; ++x)
                        CHECK(rest[y][x] == fb[y][x] || rest[y][x] >= SHOW_ART_BASE || fb[y][x] >= SHOW_ART_BASE);
            }
        }
}

/** @brief The startled face changes the face and nothing else: same outline, same rest of the frame. */
static void test_show_panic(void)
{
    static show_fb_t calm, wide;
    int changed = 0;
    draw(calm, NULL, 4, &(show_in_t){30, false, false});
    draw(wide, NULL, 4, &(show_in_t){30, true, false});
    for (int y = 0; y < SHOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x) {
            changed += calm[y][x] != wide[y][x];
            CHECK((calm[y][x] >= SHOW_ART_BASE) == (wide[y][x] >= SHOW_ART_BASE));
            CHECK(calm[y][x] >= SHOW_ART_BASE || calm[y][x] == wide[y][x]);
        }
    CHECK(changed > 0);
}

/** @brief Pixels in [y0, y1) that carry any of the glow's and the notes' slots. */
static int glow_and_notes(const show_fb_t fb, int y0, int y1)
{
    int n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = 0; x < SHOW_W; ++x)
            n += fb[y][x] == THEME_SNOW || fb[y][x] == THEME_HOLLY ||
                 (fb[y][x] >= SHOW_FADE_SNOW && fb[y][x] < SHOW_FADE_HOLLY + SHOW_FADE_STEPS);
    return n;
}

/** @brief Lowest row of the frame that holds a cat pixel: its soles. */
static int sole_row(const show_fb_t fb)
{
    int sole = 0;
    for (int y = 0; y < SHOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x)
            sole = fb[y][x] >= SHOW_ART_BASE ? y : sole;
    return sole;
}

/** @brief Coming down: from the very pose of the Dance, only ever lower, a pixel at a time and faster and
 *         faster, stiff, with its own face, the glow and the notes, until it stands on the ground. */
static void test_show_fall(void)
{
    static show_fb_t before, fb, want;
    /* The Downbeat's highest hop, tilted; the Flip lies in the middle of the beat. */
    beat_pos_t p = {.beat = 4, .count = 4, .flip = 1, .flips = 2, .bar_beat = 0};
    show_t s = {0};
    CHECK(show_update_in(&s, before, &p, 4, &(show_in_t){-20, false, 0}));
    const int top = sole_row(before);
    CHECK(top == GROUND - 1 - 17);
    int prev = top, half = 0;
    for (int stall = 1; stall < STALL_DONE; ++stall) {
        /* The kit turns wildly meanwhile; the cat takes no notice. */
        CHECK(show_update_in(&s, fb, &p, 4, &(show_in_t){(int16_t)(stall % 41), stall & 1, (uint8_t)stall}));
        int sole = sole_row(fb);
        CHECK(sole >= prev && sole <= prev + 1 && sole < GROUND);
        prev = sole;
        half = stall == 128 ? sole - top : half;
        /* It starts exactly where the Dance left it. */
        CHECK(stall > 1 || memcmp(before, fb, sizeof fb) == 0);
        /* The lean and the face are those from before the stall; the glow and the notes are still there. */
        draw(want, &p, 4, &(show_in_t){-20, false, (uint8_t)stall});
        CHECK(memcmp(want, fb, sizeof fb) == 0);
        CHECK(glow_and_notes(fb, 0, SHOW_GLOW_Y + SHOW_GLOW_H) > 0);
    }
    /* A quarter of the way at half time, as things fall; on the ground, or a pixel above it, at the end. */
    CHECK(half >= 3 && half <= 6 && prev >= GROUND - 2);
    CHECK(show_update_in(&s, fb, &p, 4, &(show_in_t){0, false, STALL_DONE}) && sole_row(fb) == GROUND - 1);
    /* A tilt from before the stall is kept to the end. */
    draw(want, &p, 4, &(show_in_t){-20, false, STALL_DONE});
    CHECK(memcmp(want, fb, sizeof fb) == 0);
    /* The glare waits for the ground: a cat that stands still looks as calm as ever early on. */
    draw(want, NULL, 4, NULL);
    draw(fb, NULL, 4, &(show_in_t){.stall = 100});
    CHECK(memcmp(want, fb, sizeof fb) == 0);
}

/** @brief Stalled: glaring face 5 px lower, no glow, no notes, feet on the ground; dots and Flips as they were. */
static void test_show_stall(void)
{
    static show_fb_t before, fb;
    static const int16_t leans[] = {0, -41, 25};
    int highest = 0;
    for (uint8_t meter = 2; meter <= 7; ++meter)
        for (uint32_t j = 0; j < 36; ++j) {
            beat_pos_t p = at(j / 3, j % 3, meter);
            show_in_t in = {leans[j % 3], j % 3 == 1, false};
            show_t s = {0};
            CHECK(show_update_in(&s, fb, &p, meter, &in));
            memcpy(before, fb, sizeof fb);
            /* It goes stiff in the pose it had, and nothing the kit does redraws it. */
            CHECK(show_update_in(&s, fb, &p, meter, &(show_in_t){7, false, STALL_DONE}));
            CHECK(!show_update_in(&s, fb, &p, meter, &(show_in_t){-41, true, STALL_DONE}));
            CHECK(!show_update_in(&s, fb, &p, meter, &(show_in_t){33, false, STALL_DONE}));
            CHECK(glow_and_notes(before, 0, SHOW_GLOW_Y + SHOW_GLOW_H) > 0);
            CHECK(glow_and_notes(fb, 0, SHOW_GLOW_Y + SHOW_GLOW_H) == 0);
            /* The footer with its dots and Flips is untouched. */
            int foot = SHOW_GLOW_Y + SHOW_GLOW_H;
            CHECK(memcmp(before[foot], fb[foot], sizeof fb - (size_t)foot * SHOW_W) == 0);

            /* How far it falls: from its place in the Dance to the ground.
             * A cat that stands, or dips below, keeps its height. */
            show_rig_t rig = show_rig(&p, meter);
            int16_t bx, by, hx, hy;
            show_place(&rig, &bx, &by, &hx, &hy);
            const int stand = GROUND - 103; /* the body image of a standing cat */
            const int fall = by < stand ? stand - by : 0;
            highest = fall > highest ? fall : highest;
            /* Below the lowered head the body is the very same one, only that much lower. */
            const int chin = by + fall - stand + (GROUND - 194) + 5 + 130;
            for (int y = chin; y < SHOW_GLOW_Y; ++y)
                for (int x = 0; x < SHOW_W; ++x) {
                    const uint8_t was = before[y - fall][x];
                    CHECK((fb[y][x] >= SHOW_ART_BASE || was >= SHOW_ART_BASE) ? fb[y][x] == was : true);
                }
            /* Its soles are on the ground line, and the shadow under them has its full width. */
            int ink = 0, sole = 0;
            for (int y = 0; y < SHOW_GLOW_Y; ++y)
                for (int x = 0; x < SHOW_W; ++x) {
                    sole = fb[y][x] >= SHOW_ART_BASE ? y : sole;
                    ink += y == GROUND && fb[y][x] == THEME_INK;
                }
            CHECK(sole == GROUND - 1 + by + fall - stand);
            CHECK(sole >= GROUND || ink == 2 * 47 + 1);

            /* Playing on from the same place gives the very same frame as before. */
            CHECK(show_update_in(&s, fb, &p, meter, &in));
            CHECK(memcmp(before, fb, sizeof fb) == 0);
        }
    CHECK(highest >= 14); /* the sweep did catch the cat well up in the air */
    /* At rest the head is ART_HEAD_SULK, pixel for pixel, 5 px below its usual place. */
    draw(fb, NULL, 4, &(show_in_t){.stall = STALL_DONE});
    int misses = 0;
    for (int r = 0; r < ART_HEAD_H; ++r)
        for (int c = 0; c < ART_W; ++c) {
            char ch = ART_HEAD_SULK[r][c];
            int x = 120 + (int)lround((c - 32) * 2.7), y = GROUND + (int)lround((r - 72) * 2.7) + 5;
            misses += ch != '.' && fb[y][x] != SHOW_ART_BASE + (ch <= '9' ? ch - '0' : ch - 'a' + 10);
        }
    CHECK(misses == 0);
}

/* ------------------------------------------------------------------ dump */

/** @brief Appends fb to f, Palette indices expanded to little-endian ARGB8888 (bytes B, G, R, A). */
static void write_frame(FILE *f, const show_fb_t fb)
{
    static uint32_t row[SHOW_W];
    for (int y = 0; y < SHOW_H; ++y) {
        for (int x = 0; x < SHOW_W; ++x)
            row[x] = 0xFF000000u | show_palette[fb[y][x]];
        fwrite(row, sizeof row, 1, f);
    }
}

/** @brief Writes the stall strip: per Dance, playing, twice on the way down, down, playing again. */
static void dump_stall(const char *path)
{
    static show_fb_t fb;
    static const uint8_t stalls[] = {0, 150, 220, STALL_DONE, 0};
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        ++failures;
        return;
    }
    for (uint8_t meter = 2; meter <= 7; ++meter) {
        show_t s = {0};
        beat_pos_t p = at(5, 1, meter);
        for (int k = 0; k < 5; ++k) {
            show_update_in(&s, fb, &p, meter, &(show_in_t){.stall = stalls[k]});
            write_frame(f, fb);
        }
    }
    fclose(f);
    printf("%s: 30 frames\n", path);
}

/** @brief Writes the tilt strip: one row per Meter's Dance, five angles each, face included. */
static void dump_tilt(const char *path)
{
    static show_fb_t fb;
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        ++failures;
        return;
    }
    for (uint8_t meter = 2; meter <= 7; ++meter)
        for (int32_t deg = -30; deg <= 30; deg += 15) {
            /* Angle to lean and face through input.c, as the kit does it. */
            tilt_t t = standing_at(deg * MDEG);
            beat_pos_t p = at(5, 1, meter);
            draw(fb, &p, meter, &(show_in_t){tilt_lean(&t), t.panic, false});
            write_frame(f, fb);
        }
    fclose(f);
    printf("%s: 30 frames\n", path);
}

int main(int argc, char **argv)
{
    test_turn();
    test_clamp();
    test_mirror();
    test_lean();
    test_no_drift();
    test_leak();
    test_panic();
    test_quick();
    test_bounce();
    test_press_timing();
    test_pause();
    test_pause_no_song();
    test_pause_fall();
    test_stall_time();
    test_show_neutral();
    test_show_redraw();
    test_show_head_room();
    test_show_tilt_clear();
    test_show_feet_stay();
    test_show_panic();
    test_show_fall();
    test_show_stall();
    /* The dumps are for eyes, not checks. */
    if (argc > 1) {
        char path[256];
        snprintf(path, sizeof path, "%s_tilt.bin", argv[1]);
        dump_tilt(path);
        snprintf(path, sizeof path, "%s_stall.bin", argv[1]);
        dump_stall(path);
    }
    if (failures)
        printf("%d check(s) failed\n", failures);
    else
        printf("all input checks passed\n");
    return failures != 0;
}
