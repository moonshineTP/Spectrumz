/**
 * @file test_core.c
 * @brief Host tests for the core: Flip rule, Beat phase, bar position, seek, dances.
 *
 * Optional argv[1] = dump prefix: writes <prefix>_m2.bin, <prefix>_m3.bin and
 * <prefix>_m4.bin, each an ARGB8888 strip (240 x 320 per frame) of every Flip over two
 * bars at 120 BPM, for Sim/tools/strip_preview.py. Same pixel format as the Renode dump.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beat.h"
#include "show.h"

#include "../art/damdam.h"

#define FS 22050u
#define CHECK(cond) (void)((cond) || (fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond), ++failures))

static int failures;

/** @brief Fills marks with a uniform grid from sample 1000 and returns its Beat map. */
static beat_map_t uniform(uint32_t *marks, uint32_t count, uint32_t span, uint8_t meter, uint32_t first_downbeat)
{
    /* One Beat mark every span samples. */
    for (uint32_t i = 0; i < count; ++i)
        marks[i] = 1000 + i * span;
    return (beat_map_t){marks, count, FS, meter, first_downbeat};
}

/** @brief Flip counts per beat at several tempos, and exact Flip boundaries at 120 BPM. */
static void test_flip_rule(void)
{
    /* k = ceil(6 * span / fs) for 60..180 BPM. */
    static const struct { uint32_t bpm, k; } cases[] = {{60, 6}, {90, 4}, {100, 4}, {120, 3}, {180, 2}};
    for (unsigned c = 0; c < sizeof cases / sizeof cases[0]; ++c) {
        uint32_t marks[8], cursor = 0, span = 60 * FS / cases[c].bpm;
        beat_map_t m = uniform(marks, 8, span, 4, 0);
        beat_pos_t p;
        CHECK(beat_locate(&m, marks[2] + span / 2, &cursor, &p));
        CHECK(p.beat == 2 && p.flips == cases[c].k);
        CHECK(p.flip == (uint32_t)((uint64_t)(span / 2) * cases[c].k / span));
    }
    /* 120 BPM: span 11,025, k = 3, so Flips start at offsets 0, 3,675 and 7,350. */
    uint32_t marks[8], cursor = 0;
    beat_map_t m = uniform(marks, 8, 11025, 4, 0);
    beat_pos_t p;
    beat_locate(&m, marks[1] + 3674, &cursor, &p), CHECK(p.flip == 0);
    beat_locate(&m, marks[1] + 3675, &cursor, &p), CHECK(p.flip == 1);
    beat_locate(&m, marks[1] + 11024, &cursor, &p), CHECK(p.flip == 2 && p.beat == 1);
    beat_locate(&m, marks[2], &cursor, &p), CHECK(p.flip == 0 && p.beat == 2 && p.phase_q16 == 0);
}

/** @brief Map edges, seeking back, pickup beats and an unknown Meter. */
static void test_edges_and_seek(void)
{
    uint32_t marks[8], cursor = 0;
    beat_map_t m = uniform(marks, 8, 11025, 3, 1);
    beat_pos_t p;
    /* No beat before the first mark or from the last mark on. */
    CHECK(!beat_locate(&m, marks[0] - 1, &cursor, &p));
    CHECK(!beat_locate(&m, marks[7], &cursor, &p));
    CHECK(beat_locate(&m, marks[7] - 1, &cursor, &p) && p.beat == 6 && cursor == 6);
    /* A seek back finds the beat by binary search. */
    CHECK(beat_locate(&m, marks[1] + 5, &cursor, &p) && p.beat == 1 && cursor == 1);
    /* Meter 3, first Downbeat at beat 1: beat 0 is a pickup, the last beat of a bar. */
    beat_locate(&m, marks[0], &cursor, &p), CHECK(p.bar_beat == 2 && p.count == -1);
    beat_locate(&m, marks[1], &cursor, &p), CHECK(p.bar_beat == 0 && p.count == 0);
    beat_locate(&m, marks[4], &cursor, &p), CHECK(p.bar_beat == 0);
    beat_locate(&m, marks[5], &cursor, &p), CHECK(p.bar_beat == 1);
    /* Meter unknown (Tier 1 START): no division by zero, bar_beat 0, count is the raw beat. */
    beat_map_t u = uniform(marks, 8, 11025, 0, 0);
    CHECK(beat_locate(&u, marks[5] + 7, &cursor, &p) && p.bar_beat == 0 && p.count == 5);
}

/** @brief Dance choice by Meter, the rest pose, and what each dance promises its head and body. */
static void test_dances(void)
{
    /* 2 Vô Tư, 3 Du Dương, 4 and unknown Hào Hứng. */
    CHECK(show_dance(2) == DANCE_VO_TU && show_dance(3) == DANCE_DU_DUONG);
    CHECK(show_dance(4) == DANCE_HAO_HUNG && show_dance(0) == DANCE_HAO_HUNG);
    /* Outside the Beat map every layer rests. */
    show_rig_t r = show_rig(DANCE_HAO_HUNG, NULL, 4);
    CHECK(!r.body.x && !r.body.y && !r.body.lean && !r.head.x && !r.head.y && !r.head.lean);

    /* Vô Tư: the head is left on beat 1 and right on beat 2. */
    beat_pos_t p = {.count = 0, .flip = 0, .flips = 3, .bar_beat = 0};
    CHECK(show_rig(DANCE_VO_TU, &p, 2).head.x < 0);
    p = (beat_pos_t){.count = 1, .flip = 0, .flips = 3, .bar_beat = 1};
    CHECK(show_rig(DANCE_VO_TU, &p, 2).head.x > 0);

    /* Hào Hứng: grounded on the beat with the head dipping, airborne mid-beat, higher on the Downbeat. */
    p = (beat_pos_t){.count = 0, .flip = 0, .flips = 3, .bar_beat = 0};
    CHECK(show_rig(DANCE_HAO_HUNG, &p, 4).body.y == 0 && show_rig(DANCE_HAO_HUNG, &p, 4).head.y > 0);
    p.flip = 1;
    int16_t down_hop = show_rig(DANCE_HAO_HUNG, &p, 4).body.y;
    p = (beat_pos_t){.count = 1, .flip = 1, .flips = 3, .bar_beat = 1};
    int16_t beat_hop = show_rig(DANCE_HAO_HUNG, &p, 4).body.y;
    CHECK(beat_hop < 0 && down_hop < beat_hop);
    /* ...and the head lifts on beat 2, a second breadth over the hop. */
    p.flip = 0;
    CHECK(show_rig(DANCE_HAO_HUNG, &p, 4).head.y < 0);
    /* Without a Meter there is no Downbeat accent. */
    p = (beat_pos_t){.count = 0, .flip = 1, .flips = 3, .bar_beat = 0};
    CHECK(show_rig(DANCE_HAO_HUNG, &p, 0).body.y == beat_hop);

    /* Du Dương: on the Downbeat the body is upright while the head still trails the last swing. */
    p = (beat_pos_t){.count = 0, .flip = 0, .flips = 3, .bar_beat = 0};
    r = show_rig(DANCE_DU_DUONG, &p, 3);
    CHECK(r.body.lean == 0 && r.head.x < 0);

    /* Every Dance, tempo and Flip keeps the head inside the art's slack and unsheared. */
    static const uint8_t meters[] = {0, 2, 3, 4};
    static const uint32_t ks[] = {2, 3, 4, 6};
    for (unsigned mi = 0; mi < sizeof meters; ++mi)
        for (unsigned ki = 0; ki < sizeof ks / sizeof ks[0]; ++ki)
            for (int32_t count = -1; count < 8; ++count)
                for (uint32_t j = 0; j < ks[ki]; ++j) {
                    uint8_t m = meters[mi];
                    p = (beat_pos_t){.count = count, .flip = j, .flips = ks[ki],
                                     .bar_beat = (uint8_t)(m ? (count % m + m) % m : 0)};
                    r = show_rig(show_dance(m), &p, m);
                    CHECK(r.head.x >= -show_slack_x && r.head.x <= show_slack_x);
                    CHECK(r.head.y >= -show_slack_up && r.head.y <= show_slack_down);
                    CHECK(r.head.lean == 0);
                }
}

/** @brief Screen edge of canvas column c, or of canvas row r, of the resting cat at 2.7 px per art px. */
static int col_x(int c) { return 120 + (int)lround((c - ART_W / 2) * 2.7); }
static int row_y(int r) { return 269 + (int)lround((r - ART_H) * 2.7); }

/** @brief Screen pixels of the resting cat's layer that differ from its art, from canvas row `top` + first_row on. */
static int layer_misses(const show_fb_t fb, const char (*layer)[ART_W + 1], int rows, int first_row, int top)
{
    int misses = 0;
    /* Every screen pixel of each opaque art pixel's block carries its tone. */
    for (int r = first_row; r < rows; ++r)
        for (int c = 0; c < ART_W; ++c) {
            char ch = layer[r][c];
            if (ch == '.')
                continue;
            int tone = SHOW_ART_BASE + (ch <= '9' ? ch - '0' : ch - 'a' + 10);
            for (int y = row_y(top + r); y < row_y(top + r + 1); ++y)
                for (int x = col_x(c); x < col_x(c + 1); ++x)
                    misses += fb[y][x] != tone;
        }
    return misses;
}

/** @brief show_place follows the rig at 90 %, keeps the head on the body, and matches the L8 raster at rest. */
static void test_place(void)
{
    /* The cat is drawn at 90 % of the rig's zoom, its art columns mirrored about the centre. */
    CHECK(SHOW_CAT_NUM * 100 == 90 * SHOW_ZOOM * SHOW_CAT_DEN);
    for (int c = 0; c <= ART_W; ++c)
        CHECK(col_x(c) + col_x(ART_W - c) == SHOW_W);
    /* Rest pose: both images on the canvas grid, the feet still on the ground line y 269. */
    int16_t bx0, by0, hx0, hy0, bx, by, hx, hy;
    show_rig_t rest = show_rig(DANCE_HAO_HUNG, NULL, 4);
    show_place(&rest, &bx0, &by0, &hx0, &hy0);
    CHECK(bx0 == col_x(0) && hx0 == col_x(0) && by0 == row_y(ART_BODY_Y) && hy0 == row_y(0));
    CHECK(bx0 == 34 && by0 == 166 && hx0 == 34 && hy0 == 75);

    /* A pose moves both images by body.x/y plus lean/2, and the head further by its offset, all at
     * 90 %: 5 -> 5, -7 -> -6, the leans to 8, -6, 11; the head's -12 and 6 are cut to -10 and 5. */
    static const int16_t leans[] = {0, 9, -7, 12}, halves[] = {0, 4, -3, 5};
    for (unsigned i = 0; i < sizeof leans / sizeof leans[0]; ++i) {
        show_rig_t rig = {.body = {.x = 5, .y = -7, .lean = leans[i]}, .head = {.x = -12, .y = 6}};
        show_place(&rig, &bx, &by, &hx, &hy);
        CHECK(bx - bx0 == 5 + halves[i] && by - by0 == -6);
        /* Lean never changes the head-minus-body offset, so the slack still holds. */
        CHECK((hx - bx) - (hx0 - bx0) == -10 && (hy - by) - (hy0 - by0) == 5);
    }
    /* The largest offsets show_rig allows stay inside the art's own slack at 2.7 px. */
    show_rig_t far = {.head = {.x = show_slack_x, .y = (int16_t)-show_slack_up}};
    show_place(&far, &bx, &by, &hx, &hy);
    CHECK(hx - bx <= ART_SLACK_X * 2.7 && hy0 - by0 - (hy - by) <= ART_SLACK_Y * 2.7);

    /* The raster at rest draws both layers exactly on that grid: the whole head, and the body
     * rows the head does not cover. */
    static show_fb_t fb;
    show_t s = {0};
    show_update(&s, fb, NULL, 4);
    CHECK(layer_misses(fb, ART_HEAD, ART_HEAD_H, 0, 0) == 0);
    CHECK(layer_misses(fb, ART_BODY, ART_BODY_H, ART_HEAD_H - ART_BODY_Y, ART_BODY_Y) == 0);
}

/** @brief Pixels enclosed by the cat that are not cat: a gap at the neck would show up here. */
static int holes(const show_fb_t fb)
{
    static uint8_t outside[SHOW_H][SHOW_W];
    static int todo[SHOW_W * SHOW_H];
    int top = 0, n = 0;
    memset(outside, 0, sizeof outside);
    /* Flood from the frame's corner; the cat never touches it. */
    outside[0][0] = 1;
    todo[top++] = 0;
    while (top) {
        static const int step[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int at = todo[--top];
        for (int k = 0; k < 4; ++k) {
            int y = at / SHOW_W + step[k][0], x = at % SHOW_W + step[k][1];
            if (y < 0 || x < 0 || y >= SHOW_H || x >= SHOW_W || outside[y][x] || fb[y][x] >= SHOW_ART_BASE)
                continue;
            outside[y][x] = 1;
            todo[top++] = y * SHOW_W + x;
        }
    }
    for (int y = 0; y < SHOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x)
            n += !outside[y][x] && fb[y][x] < SHOW_ART_BASE;
    return n;
}

/** @brief In every Dance the cat keeps at least 38 px from either side of the screen, 50 from the top, in one piece. */
static void test_margins(void)
{
    static show_fb_t fb;
    for (uint8_t meter = 2; meter <= 4; ++meter)
        for (uint32_t j = 0; j < 12 * 6; ++j) {
            beat_pos_t p = {.beat = j / 6, .count = (int32_t)(j / 6), .flip = j % 6, .flips = 6,
                            .bar_beat = (uint8_t)(j / 6 % meter)};
            show_t s = {0};
            show_update(&s, fb, &p, meter);
            int near = 0;
            for (int y = 0; y < SHOW_H; ++y)
                for (int x = 0; x < SHOW_W; ++x)
                    near += fb[y][x] >= SHOW_ART_BASE && (x < 38 || x >= SHOW_W - 38 || y < 50);
            CHECK(near == 0);
            CHECK(holes(fb) == 0);
            /* Neither does the lowered, sulking head open a gap. */
            show_update_in(&s, fb, &p, meter, &(show_in_t){.stall = true});
            CHECK(holes(fb) == 0);
        }
}

/** @brief show_shadow: rest place and size, shrinking with height down to 1 px, following body.x + lean/2. */
static void test_shadow(void)
{
    int16_t cx, cy, rx, ry, cx1, cy1, rx1 = 0, ry1 = 0;
    /* Rest: centred under the cat, on the ground line at the feet bottom. */
    show_rig_t rest = show_rig(DANCE_HAO_HUNG, NULL, 4);
    show_shadow(&rest, &cx, &cy, &rx, &ry);
    CHECK(cx == 120 && cy == 269 && cy == row_y(ART_H));
    CHECK(rx == 47 && ry == 5);

    /* Rising shrinks both half-axes, never below 1 px, and never moves the ground line. */
    int16_t prx = rx, pry = ry;
    for (int h = 1; h <= 400; ++h) {
        show_rig_t up = {.body = {.y = (int16_t)-h}};
        show_shadow(&up, &cx1, &cy1, &rx1, &ry1);
        CHECK(cy1 == cy && rx1 <= prx && ry1 <= pry && rx1 >= 1 && ry1 >= 1);
        prx = rx1, pry = ry1;
    }
    CHECK(rx1 == 1 && ry1 == 1);

    /* A dip keeps the full shadow. */
    show_rig_t dip = {.body = {.y = 6}};
    show_shadow(&dip, &cx1, &cy1, &rx1, &ry1);
    CHECK(rx1 == rx && ry1 == ry && cy1 == cy);

    /* The centre follows body.x + lean/2 at 90 %, as the Board's rigid body image does: 6 - 8/2. */
    show_rig_t slide = {.body = {.x = 7, .lean = -9}};
    show_shadow(&slide, &cx1, &cy1, &rx1, &ry1);
    CHECK(cx1 == cx + 6 - 4);
}

/** @brief The Theme sits in Palette slots 0..7 by rank, the fade ramps in 8..15, then the cat tones. */
static void test_theme(void)
{
    /* Rank 1..8 from CONTEXT.md "Theme": Espresso, Mocha, Snow, Sand, Stone, Ash, Ink, Holly. */
    static const uint32_t ranked[THEME_COUNT] = {0x2A201B, 0x3D312A, 0xFBF8F1, 0xC9B9A3,
                                                 0x907E6D, 0x6D5D4F, 0x0F0B09, 0xFF6B6B};
    for (int i = 0; i < THEME_COUNT; ++i)
        CHECK(show_palette[i] == ranked[i]);
    CHECK(THEME_ESPRESSO == 0 && THEME_HOLLY == 7 && THEME_COUNT == 8);
    /* Ramp step i holds (4 - i) / 5 of the colour over Espresso, rounded, per channel. */
    static const struct { int base; uint32_t from; } ramps[] = {{SHOW_FADE_SNOW, 0xFBF8F1}, {SHOW_FADE_HOLLY, 0xFF6B6B}};
    for (int r = 0; r < 2; ++r)
        for (uint32_t i = 0; i < SHOW_FADE_STEPS; ++i)
            for (int shift = 0; shift <= 16; shift += 8) {
                uint32_t c = ramps[r].from >> shift & 0xFF, bg = 0x2A201Bu >> shift & 0xFF;
                uint32_t want = (2 * (c * (4 - i) + bg * (1 + i)) + 5) / 10;
                CHECK((show_palette[ramps[r].base + i] >> shift & 0xFF) == want);
            }
    /* The cat's tones follow from SHOW_ART_BASE in art order. */
    static const uint32_t art[] = {ART_PALETTE_LIST};
    for (size_t i = 0; i < sizeof art / sizeof art[0]; ++i)
        CHECK(show_palette[SHOW_ART_BASE + i] == art[i]);
}

/** @brief Fade step of a note's slot: 0 = full colour, 1..4 = its ramp; -1 if the slot is not a note's. */
static int fade_step(const show_note_t *n)
{
    /* A Downbeat's pair uses Holly and its ramp, every other note Snow and its ramp. */
    int full = n->glyph ? THEME_HOLLY : THEME_SNOW, ramp = n->glyph ? SHOW_FADE_HOLLY : SHOW_FADE_SNOW;
    if (n->slot == full)
        return 0;
    return n->slot >= ramp && n->slot < ramp + SHOW_FADE_STEPS ? n->slot - ramp + 1 : -1;
}

/** @brief Notes: one per beat for 3 beats, out of the glow, hopping, beside the cat, fading, Holly on Downbeats. */
static void test_notes(void)
{
    enum { K = 64 };
    show_note_t n[SHOW_NOTES];
    /* Outside the Beat map nothing flies. */
    show_notes(NULL, 4, n);
    CHECK(!n[0].on && !n[1].on && !n[2].on);
    for (uint8_t meter = 0; meter <= 4; ++meter) {
        if (meter == 1)
            continue;
        show_note_t prev[SHOW_NOTES] = {{0}};
        for (uint32_t t = 0; t < 14 * K; ++t) {
            beat_pos_t p = {.beat = t / K, .count = (int32_t)(t / K), .flip = t % K, .flips = K,
                            .bar_beat = (uint8_t)(meter ? t / K % meter : 0)};
            show_notes(&p, meter, n);
            for (uint32_t i = 0; i < SHOW_NOTES; ++i) {
                /* The note of beat b owns index b % 3; before beat 3 some indices still wait. */
                uint32_t back = (p.beat + SHOW_NOTES - i) % SHOW_NOTES;
                CHECK(n[i].on == (back <= p.beat));
                if (!n[i].on)
                    continue;
                uint32_t b = p.beat - back, age = back * K + p.flip;
                CHECK(n[i].glyph == (meter && b % meter == 0));
                CHECK(fade_step(&n[i]) >= 0 && (age >= SHOW_NOTES * K / 2 || fade_step(&n[i]) == 0));
                /* On screen; launched within the glow's length; clear of the resting body
                 * (x 63..177) once its first beat is over. */
                int right = n[i].x + SHOW_NOTE_W * SHOW_NOTE_ZOOM;
                CHECK(n[i].x >= 0 && right <= SHOW_W);
                CHECK(age || (n[i].x >= SHOW_GLOW_X && right <= SHOW_GLOW_X + SHOW_GLOW_W));
                CHECK(age < K || right <= 63 || n[i].x >= 177);
                CHECK(n[i].y <= SHOW_GLOW_Y && n[i].y >= 188);
                if (age == 0) {
                    CHECK(n[i].y == SHOW_GLOW_Y);
                } else {
                    /* No jumps between frames, and it never brightens again. */
                    CHECK(abs(n[i].x - prev[i].x) <= 1 && abs(n[i].y - prev[i].y) <= 2);
                    CHECK(fade_step(&n[i]) >= fade_step(&prev[i]));
                }
                if (age == SHOW_NOTES * K - 1)
                    CHECK(fade_step(&n[i]) == SHOW_FADE_STEPS);
            }
            memcpy(prev, n, sizeof prev);
        }
    }
    /* The hop: two thirds into its first beat a note is higher than at the end of that beat. */
    beat_pos_t top = {.flip = 2, .flips = 3}, land = {.beat = 1, .count = 1, .flips = 3, .bar_beat = 1};
    show_notes(&top, 4, n);
    int16_t peak = n[0].y;
    show_notes(&land, 4, n);
    CHECK(peak < n[0].y);
}

/** @brief The glow line: full Holly on the footer's edge at the centre, dimmer up and outward, nothing else. */
static void test_glow(void)
{
    CHECK(show_glow(SHOW_W / 2, SHOW_GLOW_Y + SHOW_GLOW_H - 1) == THEME_HOLLY);
    CHECK(show_glow(SHOW_W / 2, SHOW_GLOW_Y) == SHOW_FADE_HOLLY + SHOW_FADE_STEPS - 1);
    CHECK(show_glow(SHOW_W / 2, SHOW_GLOW_Y - 1) == -1 && show_glow(SHOW_W / 2, SHOW_GLOW_Y + SHOW_GLOW_H) == -1);
    /* Exactly as long as the footer box: lit along its whole bottom row, dark past both ends. */
    for (int y = 0; y < SHOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x)
            if (x < 60 || x >= 180)
                CHECK(show_glow(x, y) == -1);
            else if (y == SHOW_GLOW_Y + SHOW_GLOW_H - 1)
                CHECK(show_glow(x, y) != -1);
    /* Symmetric, and never brighter further out. */
    for (int y = SHOW_GLOW_Y; y < SHOW_GLOW_Y + SHOW_GLOW_H; ++y)
        for (int x = 0; x < SHOW_W / 2; ++x) {
            int out = show_glow(x, y), in = show_glow(x + 1, y);
            CHECK(out == show_glow(SHOW_W - 1 - x, y));
            CHECK(out == -1 || in == THEME_HOLLY || (in >= SHOW_FADE_HOLLY && in <= out));
        }
}

/** @brief Dumps every Flip of two bars at 120 BPM for Meter 2, 3 and 4 as ARGB8888 strips. */
static void dump_dances(const char *prefix)
{
    static show_fb_t fb;
    static uint32_t row[SHOW_W];
    for (uint8_t meter = 2; meter <= 4; ++meter) {
        /* Two bars of Beat marks plus the closing mark. */
        uint32_t marks[9], cursor = 0, frames = 0;
        beat_map_t m = uniform(marks, 2u * meter + 1, 11025, meter, 0);
        char path[256];
        snprintf(path, sizeof path, "%s_m%u.bin", prefix, (unsigned)meter);
        FILE *f = fopen(path, "wb");
        if (!f) {
            perror(path);
            ++failures;
            return;
        }
        /* One frame per Flip: k = 3 at 120 BPM, Flips at offsets 0, 3,675 and 7,350. */
        show_t s = {0};
        for (uint32_t i = 0; i + 1 < m.count; ++i)
            for (uint32_t j = 0; j < 3; ++j) {
                beat_pos_t p;
                CHECK(beat_locate(&m, marks[i] + j * 3675, &cursor, &p) && p.flip == j);
                CHECK(show_update(&s, fb, &p, meter));
                /* Expand Palette indices to little-endian ARGB8888 (bytes B, G, R, A). */
                for (int y = 0; y < SHOW_H; ++y) {
                    for (int x = 0; x < SHOW_W; ++x)
                        row[x] = 0xFF000000u | show_palette[fb[y][x]];
                    fwrite(row, sizeof row, 1, f);
                }
                ++frames;
            }
        fclose(f);
        printf("%s: %u frames\n", path, (unsigned)frames);
    }
}

/** @brief Runs every test, then the optional dump; exits 1 on any failed check. */
int main(int argc, char **argv)
{
    test_flip_rule();
    test_edges_and_seek();
    test_dances();
    test_place();
    test_margins();
    test_shadow();
    test_theme();
    test_notes();
    test_glow();
    /* Dumps are for eyes, not checks. */
    if (argc > 1)
        dump_dances(argv[1]);
    if (failures)
        printf("%d check(s) failed\n", failures);
    else
        printf("all core checks passed\n");
    return failures != 0;
}
