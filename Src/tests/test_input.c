/**
 * @file test_input.c
 * @brief Host tests for input.h (tilt, startled face, button) and for what show_update_in does with them.
 *
 * Optional argv[1] = dump prefix: writes <prefix>_tilt.bin, an ARGB8888 strip of 240 x 320 frames
 * for Sim/tools/strip_preview.py (--per-row 5): one row per Dance, tilted -30, -15, 0, 15, 30 degrees.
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

/** @brief Without inputs every frame is show_update's; so it is with neutral or unknown ones. */
static void test_show_neutral(void)
{
    static show_fb_t want, got;
    static const show_in_t neutral[] = {{0, false, -1}, {0, false, -7}, {0, false, 3}, {0, false, 127}};
    for (uint8_t meter = 0; meter <= 4; ++meter)
        for (uint32_t j = 0; j < 24; ++j) {
            beat_pos_t p = at(j / 3, j % 3, meter);
            show_t s = {0};
            CHECK(show_update(&s, want, &p, meter));
            draw(got, &p, meter, NULL);
            CHECK(memcmp(want, got, sizeof want) == 0);
            for (unsigned i = 0; i < sizeof neutral / sizeof neutral[0]; ++i) {
                draw(got, &p, meter, &neutral[i]);
                CHECK(memcmp(want, got, sizeof want) == 0);
            }
        }
}

/** @brief It redraws on a Flip or when lean, panic or dance changed, and at no other time. */
static void test_show_redraw(void)
{
    static show_fb_t fb;
    show_t s = {0};
    beat_pos_t p = at(4, 1, 4), next = at(4, 2, 4);
    show_in_t in = {0, false, -1};
    CHECK(show_update_in(&s, fb, &p, 4, &in) && !show_update_in(&s, fb, &p, 4, &in));
    CHECK(!show_update_in(&s, fb, &p, 4, NULL) && !show_update(&s, fb, &p, 4));
    in.lean = 5;
    CHECK(show_update_in(&s, fb, &p, 4, &in) && !show_update_in(&s, fb, &p, 4, &in));
    in.panic = true;
    CHECK(show_update_in(&s, fb, &p, 4, &in) && !show_update_in(&s, fb, &p, 4, &in));
    in.dance = DANCE_VO_TU;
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
    for (int dance = 0; dance < 3; ++dance)
        for (uint32_t j = 0; j < 36; ++j) {
            beat_pos_t p = at(j / 3, j % 3, 4);
            draw(rest, &p, 4, &(show_in_t){0, false, (int8_t)dance});
            /* Rows above the body hold only the head: every one of its pixels must survive. */
            show_rig_t rig = show_rig((show_dance_t)dance, &p, 4);
            int16_t bx, by, hx, hy;
            show_place(&rig, &bx, &by, &hx, &hy);
            for (unsigned i = 0; i < sizeof leans / sizeof leans[0]; ++i) {
                draw(fb, &p, 4, &(show_in_t){leans[i], false, (int8_t)dance});
                CHECK(cat_pixels(fb, by) == cat_pixels(rest, by));
            }
        }
    /* At rest 41 px moves the ears by exactly 41 px, and the largest lean touches the edge. */
    int first[3] = {SHOW_W, SHOW_W, SHOW_W}, last[3] = {-1, -1, -1};
    static const int16_t three[] = {0, 41, 32767};
    for (int i = 0; i < 3; ++i) {
        draw(fb, NULL, 4, &(show_in_t){three[i], false, -1});
        for (int y = 0; y < 150; ++y)
            for (int x = 0; x < SHOW_W; ++x)
                if (fb[y][x] >= SHOW_ART_BASE) {
                    first[i] = x < first[i] ? x : first[i];
                    last[i] = x > last[i] ? x : last[i];
                }
    }
    CHECK(first[1] == first[0] + 41 && last[1] == last[0] + 41 && last[2] == SHOW_W - 1);
}

/** @brief Feet, shadow, glow and footer stay where they are, and so do the notes beside the cat. */
static void test_show_feet_stay(void)
{
    static show_fb_t rest, fb;
    for (uint8_t meter = 2; meter <= 4; ++meter)
        for (uint32_t j = 0; j < 36; ++j) {
            beat_pos_t p = at(j / 3, j % 3, meter);
            show_rig_t rig = show_rig(show_dance(meter), &p, meter);
            int16_t bx, by, hx, hy;
            show_place(&rig, &bx, &by, &hx, &hy);
            draw(rest, &p, meter, NULL);
            for (int lean = -41; lean <= 41; lean += 82) {
                draw(fb, &p, meter, &(show_in_t){(int16_t)lean, false, -1});
                /* From the cat's last art row down, nothing moved. */
                int sole = by + (ART_BODY_H - 1) * SHOW_ZOOM;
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
    draw(calm, NULL, 4, &(show_in_t){30, false, -1});
    draw(wide, NULL, 4, &(show_in_t){30, true, -1});
    for (int y = 0; y < SHOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x) {
            changed += calm[y][x] != wide[y][x];
            CHECK((calm[y][x] >= SHOW_ART_BASE) == (wide[y][x] >= SHOW_ART_BASE));
            CHECK(calm[y][x] >= SHOW_ART_BASE || calm[y][x] == wide[y][x]);
        }
    CHECK(changed > 0);
}

/** @brief The button's Dance moves the cat; the bar dots, Flips and notes still follow the Meter. */
static void test_show_dance_choice(void)
{
    static show_fb_t meter_picks, chosen;
    beat_pos_t p = at(3, 1, 4);
    draw(meter_picks, &p, 4, NULL);
    /* Choosing the Dance the Meter would pick changes nothing; another one moves the cat only. */
    draw(chosen, &p, 4, &(show_in_t){0, false, DANCE_HAO_HUNG});
    CHECK(memcmp(meter_picks, chosen, sizeof chosen) == 0);
    draw(chosen, &p, 4, &(show_in_t){0, false, DANCE_VO_TU});
    CHECK(memcmp(meter_picks, chosen, sizeof chosen) != 0);
    CHECK(memcmp(meter_picks[SHOW_GLOW_Y], chosen[SHOW_GLOW_Y], sizeof chosen - SHOW_GLOW_Y * SHOW_W) == 0);
}

/* ------------------------------------------------------------------ dump */

/** @brief Writes the tilt strip: one row per Meter's Dance, five angles each, face included. */
static void dump_tilt(const char *path)
{
    static show_fb_t fb;
    static uint32_t row[SHOW_W];
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        ++failures;
        return;
    }
    for (uint8_t meter = 2; meter <= 4; ++meter)
        for (int32_t deg = -30; deg <= 30; deg += 15) {
            /* Angle to lean and face through input.c, as the kit does it. */
            tilt_t t = standing_at(deg * MDEG);
            beat_pos_t p = at(5, 1, meter);
            draw(fb, &p, meter, &(show_in_t){tilt_lean(&t), t.panic, -1});
            /* Expand Palette indices to little-endian ARGB8888 (bytes B, G, R, A). */
            for (int y = 0; y < SHOW_H; ++y) {
                for (int x = 0; x < SHOW_W; ++x)
                    row[x] = 0xFF000000u | show_palette[fb[y][x]];
                fwrite(row, sizeof row, 1, f);
            }
        }
    fclose(f);
    printf("%s: 15 frames\n", path);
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
    test_show_neutral();
    test_show_redraw();
    test_show_head_room();
    test_show_feet_stay();
    test_show_panic();
    test_show_dance_choice();
    /* The dump is for eyes, not a check. */
    if (argc > 1) {
        char path[256];
        snprintf(path, sizeof path, "%s_tilt.bin", argv[1]);
        dump_tilt(path);
    }
    if (failures)
        printf("%d check(s) failed\n", failures);
    else
        printf("all input checks passed\n");
    return failures != 0;
}
