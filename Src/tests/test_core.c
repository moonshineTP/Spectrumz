/**
 * @file test_core.c
 * @brief Host tests for the core: Flip rule, Beat phase, bar position, seek, the Dances' Nodes and paths.
 *
 * Optional argv[1] = dump prefix: writes <prefix>_m2.bin to <prefix>_m7.bin,
 * each an ARGB8888 strip (240 x 320 per frame) of every Flip over two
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
#define GROUND 259 /* the ground line: the first row below the standing cat, GROUND_Y in show.c */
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

/* The Nodes as docs/scenes.md lists them: body x, body y, lean, head x, head y, hop. */
static const int DOC_NODES[8][7][6] = {
    /* unknown Meter: Hào Hứng with no Downbeat, by the parity of the beat count */
    [0] = {{ -2,   0,  -3,   0,   4,  14},
         {  2,   0,   3,   0,  -8,  14}},
    /* Vô Tư */
    [2] = {{ -3,   3,  -5, -12,   2,   6},
         {  3,   0,   5,  12,  -3,   3}},
    /* Du Dương */
    [3] = {{  0,   5,   0,  -9,   4,   0},
         {  4,  -2,  12,   8,  -3,   0},
         { -4,  -2, -12,   2,  -3,   0}},
    /* Hào Hứng */
    [4] = {{  0,   3,   0,   0,   6,  21},
         { -4,   0,  -6,  -5,  -9,  14},
         {  4,   1,   6,   5,   4,  17},
         {  0,   0,   0,   0, -11,  14}},
    /* 3 + 2: Du Dương, then Vô Tư */
    [5] = {{  0,   5,   0,  -9,   4,   0},
         {  4,  -2,  12,   8,  -3,   0},
         { -4,  -2, -12,   2,  -3,   5},
         { -3,   3,  -5, -12,   2,   6},
         {  3,   0,   5,  12,  -3,   3}},
    /* 3 + 3: Du Dương to the right, then to the left */
    [6] = {{  0,   5,   0,  -9,   4,   0},
         {  2,   0,   7,   0,  -1,   0},
         {  4,  -3,  12,   8,  -4,   0},
         {  0,   4,   0,   9,   3,   0},
         { -2,   0,  -7,   0,  -1,   0},
         { -4,  -3, -12,  -8,  -4,   0}},
    /* 2 + 2 + 3: Vô Tư twice, then Du Dương */
    [7] = {{ -3,   5,  -5, -12,   4,   8},
         {  3,   0,   5,  12,  -3,   3},
         { -2,   3,  -3,  -8,   2,   5},
         {  2,   0,   3,   8,  -3,   3},
         {  0,   4,   0,  -9,   4,   0},
         {  4,  -2,  12,   8,  -3,   0},
         { -4,  -2, -12,   2,  -3,   5}},
};

/** @brief Beat position on beat `count`, Flip j of k, in a bar of m beats (0: unknown). */
static beat_pos_t in_bar(int32_t count, uint32_t j, uint32_t k, int m)
{
    return (beat_pos_t){.beat = (uint32_t)(count < 0 ? 0 : count), .count = count, .flip = j, .flips = k,
                        .bar_beat = (uint8_t)(m ? (count % m + m) % m : 0)};
}

/** @brief True when the rig is Node b of Meter m. */
static bool is_node(const show_rig_t *r, int m, int b)
{
    const int *n = DOC_NODES[m][b];
    return r->body.x == n[0] && r->body.y == n[1] && r->body.lean == n[2] && r->head.x == n[3] && r->head.y == n[4] &&
           r->head.lean == 0;
}

/** @brief On every beat the cat is exactly in that beat's Node, all Nodes of a bar differ, and one bar is one cycle. */
static void test_nodes(void)
{
    /* Outside the Beat map every layer rests. */
    show_rig_t r = show_rig(NULL, 4);
    CHECK(!r.body.x && !r.body.y && !r.body.lean && !r.head.x && !r.head.y && !r.head.lean);
    for (int m = 0; m <= 7; ++m) {
        if (m == 1)
            continue;
        const int bar = m ? m : 2;
        for (int32_t count = -bar; count < 3 * bar; ++count) {
            const int b = ((count % bar) + bar) % bar;
            for (uint32_t k = 1; k <= 9; ++k) {
                beat_pos_t p = in_bar(count, 0, k, m);
                r = show_rig(&p, (uint8_t)m);
                CHECK(is_node(&r, m, b));
            }
            /* The same place in the next bar gives the same pose. */
            for (uint32_t j = 0; j < 64; ++j) {
                beat_pos_t p = in_bar(count, j, 64, m), q = in_bar(count + bar, j, 64, m);
                show_rig_t here = show_rig(&p, (uint8_t)m), later = show_rig(&q, (uint8_t)m);
                CHECK(memcmp(&here, &later, sizeof here) == 0);
            }
        }
        for (int b = 0; b < bar; ++b)
            for (int c = 0; c < b; ++c)
                CHECK(memcmp(DOC_NODES[m][b], DOC_NODES[m][c], 5 * sizeof(int)) != 0);
    }
}

/** @brief Between beats it follows the document's Bezier curve and jump, without a leap, lowest on the Downbeat. */
static void test_path(void)
{
    static const int slack_lo[] = {-99, -99, -99, -12, -12}, slack_hi[] = {99, 99, 99, 12, 6};
    for (int m = 0; m <= 7; ++m) {
        if (m == 1)
            continue;
        const int bar = m ? m : 2;
        int last[5] = {0}, lowest = -99;
        for (int i = 0; i <= bar * 64; ++i) {
            const int b = i / 64 % bar;
            beat_pos_t p = in_bar(i / 64, (uint32_t)(i % 64), 64, m);
            show_rig_t r = show_rig(&p, (uint8_t)m);
            const int got[5] = {r.body.x, r.body.y, r.body.lean, r.head.x, r.head.y};
            const double t = i % 64 / 64.0, s1 = 1 - t;
            for (int c = 0; c < 5; ++c) {
                /* The curve in floating point, from its control points, to within the rounding. */
                const double p0 = DOC_NODES[m][(b + bar - 1) % bar][c], p1 = DOC_NODES[m][b][c];
                const double p2 = DOC_NODES[m][(b + 1) % bar][c], p3 = DOC_NODES[m][(b + 2) % bar][c];
                double want = s1 * s1 * s1 * p1 + 3 * s1 * s1 * t * (p1 + (p2 - p0) / 6) +
                              3 * s1 * t * t * (p2 - (p3 - p1) / 6) + t * t * t * p2;
                if (c == 1)
                    want -= 4 * DOC_NODES[m][b][5] * t * s1;
                want = want < slack_lo[c] ? slack_lo[c] : want > slack_hi[c] ? slack_hi[c] : want;
                CHECK(fabs(got[c] - want) <= 0.5 + 1e-9);
                /* No leap from one sample to the next, the end of the bar included. */
                CHECK(i == 0 || abs(got[c] - last[c]) <= 6);
                last[c] = got[c];
            }
            /* Strictly lowest on beat 1 itself, never lower on the way. */
            lowest = got[1] > lowest ? got[1] : lowest;
            CHECK(m == 0 || i % 64 || b == 0 || got[1] < DOC_NODES[m][0][1]);
        }
        CHECK(m == 0 || lowest == DOC_NODES[m][0][1]);
    }
}

/** @brief A Meter without a Dance of its own is an unknown one, in every frame: two dots, no Downbeat. */
static void test_unknown_meters(void)
{
    static show_fb_t want, fb;
    static const uint8_t odd[] = {1, 8, 9, 255};
    for (unsigned i = 0; i < sizeof odd; ++i)
        for (int32_t count = 0; count < 6; ++count)
            for (uint32_t j = 0; j < 3; ++j) {
                beat_pos_t p = in_bar(count, j, 3, 0), q = in_bar(count, j, 3, odd[i]);
                show_t s = {0}, z = {0};
                show_update(&s, want, &p, 0);
                show_update(&z, fb, &q, odd[i]);
                CHECK(memcmp(want, fb, sizeof fb) == 0);
                /* A port may call show_notes by itself: no Downbeat pair there either. */
                show_note_t notes[SHOW_NOTES];
                show_notes(&q, odd[i], notes);
                CHECK(notes[0].glyph == 0 && notes[1].glyph == 0 && notes[2].glyph == 0);
            }
}

/**
 * @brief One dot per Node, all inside the footer box, for every Meter and beat: M dots, or two for
 *        an unknown Meter. The one lit dot is the Node the cat stands on at that beat, red only on
 *        a known Downbeat (user, 30-12-2026).
 */
static void test_dots(void)
{
    static show_fb_t fb;
    for (int m = 0; m <= 8; ++m)
        for (int32_t count = -2; count < 9; ++count) {
            const bool known = m >= 2 && m <= 7;
            const int nodes = known ? m : 2, node = known ? (count % m + m) % m : (count % 2 + 2) % 2;
            beat_pos_t p = in_bar(count, 0, 3, m);
            show_t s = {0};
            show_update(&s, fb, &p, (uint8_t)m);
            /* Runs of dot colour along the dots' middle row, y 298: count them and note the lit one. */
            int dots = 0, lit = 0, at = -1;
            uint8_t colour = 0;
            for (int x = 0; x < SHOW_W; ++x) {
                const uint8_t c = fb[298][x], was = x ? fb[298][x - 1] : THEME_MOCHA;
                const bool dot = c == THEME_STONE || c == THEME_SNOW || c == THEME_HOLLY;
                const bool was_dot = was == THEME_STONE || was == THEME_SNOW || was == THEME_HOLLY;
                CHECK(!dot || (x >= 62 && x < 178));
                if (!dot || was_dot)
                    continue;
                /* The first column of a dot: count it, and note it when it is lit. */
                if (c != THEME_STONE) {
                    ++lit;
                    at = dots;
                    colour = c;
                }
                ++dots;
            }
            CHECK(dots == nodes && lit == 1 && at == node);
            CHECK(colour == (known && node == 0 ? THEME_HOLLY : THEME_SNOW));
            /* At Flip 0 the cat stands on that same Node: the dots and the pose agree. */
            const show_rig_t r = show_rig(&p, (uint8_t)m);
            CHECK(is_node(&r, known ? m : 0, node));
        }
}

/** @brief Screen edge of canvas column c, or of canvas row r, of the resting cat at 2.7 px per art px. */
static int col_x(int c) { return 120 + (int)lround((c - ART_W / 2) * 2.7); }
static int row_y(int r) { return GROUND + (int)lround((r - ART_H) * 2.7); }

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

/** @brief show_place follows the rig at 90 %, keeps the head on the body, and matches the raster at rest. */
static void test_place(void)
{
    /* The cat is drawn at 90 % of the rig's zoom, its art columns mirrored about the centre. */
    CHECK(SHOW_CAT_NUM * 100 == 90 * SHOW_ZOOM * SHOW_CAT_DEN);
    for (int c = 0; c <= ART_W; ++c)
        CHECK(col_x(c) + col_x(ART_W - c) == SHOW_W);
    /* Rest pose: both images on the canvas grid, the feet on the ground line. */
    int16_t bx0, by0, hx0, hy0, bx, by, hx, hy;
    show_rig_t rest = show_rig(NULL, 4);
    show_place(&rest, &bx0, &by0, &hx0, &hy0);
    CHECK(bx0 == col_x(0) && hx0 == col_x(0) && by0 == row_y(ART_BODY_Y) && hy0 == row_y(0));
    CHECK(bx0 == 34 && by0 == GROUND - 103 && hx0 == 34 && hy0 == GROUND - 194);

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

/** @brief In every Dance the cat keeps at least 34 px from either side of the screen, 40 from the top, in one piece. */
static void test_margins(void)
{
    static show_fb_t fb;
    for (uint8_t meter = 2; meter <= 7; ++meter)
        for (uint32_t j = 0; j < 2 * 6u * meter; ++j) {
            beat_pos_t p = {.beat = j / 6, .count = (int32_t)(j / 6), .flip = j % 6, .flips = 6,
                            .bar_beat = (uint8_t)(j / 6 % meter)};
            show_t s = {0};
            show_update(&s, fb, &p, meter);
            int near = 0;
            for (int y = 0; y < SHOW_H; ++y)
                for (int x = 0; x < SHOW_W; ++x)
                    near += fb[y][x] >= SHOW_ART_BASE && (x < 34 || x >= SHOW_W - 34 || y < 40);
            CHECK(near == 0);
            CHECK(holes(fb) == 0);
            /* Neither does the sinking head open a gap, halfway or all the way down. */
            show_update_in(&s, fb, &p, meter, &(show_in_t){.stall = 180});
            CHECK(holes(fb) == 0);
            show_update_in(&s, fb, &p, meter, &(show_in_t){.stall = 255});
            CHECK(holes(fb) == 0);
        }
}

/** @brief show_shadow: rest place and size, shrinking with height down to 1 px, following body.x + lean/2. */
static void test_shadow(void)
{
    int16_t cx, cy, rx, ry, cx1, cy1, rx1 = 0, ry1 = 0;
    /* Rest: centred under the cat, on the ground line at the feet bottom. */
    show_rig_t rest = show_rig(NULL, 4);
    show_shadow(&rest, &cx, &cy, &rx, &ry);
    CHECK(cx == 120 && cy == GROUND && cy == row_y(ART_H));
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
    for (uint8_t meter = 0; meter <= 7; ++meter) {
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

/* ------------------------------------------------------------------ the LED sign */

/* The sign's numbers, as docs/scenes.md gives them: change one there and in show.c. */
#define DOC_LAMP_X 120  /* the light comes from the middle of the sign's bottom */
#define DOC_LAMP_Y 35
#define DOC_LED_X 64    /* the first LED; 1 px LEDs 2 px apart (user, 30-12-2026) */
#define DOC_LED_Y 14    /* the text's top row */
#define DOC_LED_COLS 56
#define DOC_LED_PAD 2   /* unlit LED rows above and below the text (user, 30-12-2026) */
#define DOC_HOP_TOP 44  /* the cat's highest row: 4/4, beat 2, at 16 or 19 Flips per beat */
#define DOC_RAY_HALF 896 /* Q16 of a turn: half a ray's width */
#define DOC_RAY_TURN 2112 /* Q16 of a turn per beat */
#define DOC_STALL_DONE 255

/** @brief A Meter 4 Dance frame from a fresh show_t with Song tag `tag`, at beat b, Flip j of k. */
static void sign_frame(show_fb_t fb, const char *tag, int32_t b, uint32_t j, uint32_t k, uint8_t stall)
{
    beat_pos_t p = in_bar(b, j, k, 4);
    show_t s = {0};
    for (int i = 0; i < 4 && tag[i]; ++i)
        s.tag[i] = tag[i];
    show_update_in(&s, fb, &p, 4, &(show_in_t){0, false, stall});
}

/** @brief The colour of LED (c, r) on the sign; r < 0 and r >= 7 are the rows above and below the text. */
static uint8_t led(const show_fb_t fb, int c, int r)
{
    return fb[DOC_LED_Y + 2 * r][DOC_LED_X + 2 * c];
}

/** @brief True when the LEDs of b are those of a moved `shift` columns to the left. */
static bool leds_moved(const show_fb_t a, const show_fb_t b, int shift)
{
    for (int c = 0; c + shift < DOC_LED_COLS; ++c)
        for (int r = 0; r < 7; ++r)
            if (led(b, c, r) != led(a, c + shift, r))
                return false;
    return true;
}

/** @brief Pixels of rows y0..y1 that are not the background. */
static int lit_in_rows(const show_fb_t fb, int y0, int y1)
{
    int n = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = 0; x < SHOW_W; ++x)
            n += fb[y][x] != THEME_ESPRESSO;
    return n;
}

/**
 * @brief The LED sign (user, 30-12-2026): none without a Song tag; the text moves 6 columns per
 *        beat, split over its Flips; the rays turn 2112/65536 of a turn per beat; a glare puts the
 *        light out and keeps the text; the Outro hangs the sign dark.
 */
static void test_sign(void)
{
    static show_fb_t a, b;
    /* No tag, no sign: above the highest hop (y 45) there is only background. */
    sign_frame(a, "", 5, 0, 3, 0);
    CHECK(lit_in_rows(a, 0, 44) == 0);
    /* With one, the case hangs there and its LEDs show the tag in Snow and ".SPZ" in Holly. */
    int snow = 0, holly = 0;
    for (int32_t beat = 0; beat < 12; ++beat) {
        sign_frame(a, "PINE", beat, 0, 3, 0);
        CHECK(a[6][60] == THEME_MOCHA && a[8][62] == THEME_INK);
        CHECK(a[DOC_LAMP_Y - 3][62] == THEME_INK && a[DOC_LAMP_Y - 1][60] == THEME_MOCHA);
        for (int c = 0; c < DOC_LED_COLS; ++c)
            for (int r = -DOC_LED_PAD; r < 7 + DOC_LED_PAD; ++r) {
                /* The margin above and below the text is LEDs too, every one unlit. */
                if (r < 0 || r >= 7) {
                    CHECK(led(a, c, r) == THEME_ESPRESSO);
                    continue;
                }
                snow += led(a, c, r) == THEME_SNOW;
                holly += led(a, c, r) == THEME_HOLLY;
            }
    }
    CHECK(snow > 0 && holly > 0);
    /* The text moves one letter (6 columns) per beat, 6 j / k of them at Flip j of k. */
    for (int32_t beat = 0; beat < 20; ++beat)
        for (uint32_t k = 1; k <= 6; ++k)
            for (uint32_t j = 0; j < k; ++j) {
                sign_frame(a, "PINE", beat, 0, k, 0);
                sign_frame(b, "PINE", beat, j, k, 0);
                CHECK(leds_moved(a, b, (int)(6 * j / k)));
                sign_frame(b, "PINE", beat + 1, 0, k, 0);
                CHECK(leds_moved(a, b, 6));
            }
    /* The rays: where each pixel beside the cat falls, against a float model of the turning fan. */
    int in_ray = 0, out_ray = 0;
    for (int32_t beat = 0; beat < 40; ++beat)
        for (uint32_t j = 0; j < 3; ++j) {
            sign_frame(a, "PINE", beat, j, 3, 0);
            const uint32_t turn = (DOC_RAY_TURN * (uint32_t)beat + DOC_RAY_TURN * j / 3) & 0xFFFFu;
            for (int y = 43; y <= 60; ++y)
                for (int x = 8; x <= 232; ++x) {
                    const uint8_t v = a[y][x];
                    /* Beside the cat only; glints are elsewhere tested by the vectors. */
                    if ((x > 48 && x < 192) || v == THEME_SNOW || v == SHOW_FADE_SNOW + 1 || v >= SHOW_ART_BASE)
                        continue;
                    const double dy = y - DOC_LAMP_Y + 1;
                    bool inside = false, near = false;
                    for (int i = 0; i < 12; ++i)
                        for (int wrap = 0; wrap < 2; ++wrap) {
                            const double c = (double)((turn + (uint32_t)i * 65536u / 12) & 0xFFFFu) - wrap * 65536.0;
                            const double lo = c - DOC_RAY_HALF, hi = c + DOC_RAY_HALF;
                            if (hi <= 0 || lo >= 32768)
                                continue;
                            const double k2 = 2 * 3.14159265358979323846 / 65536; /* -std=c11 has no M_PI */
                            const double xl = hi >= 32768 ? -1e9 : DOC_LAMP_X + dy * cos(hi * k2) / sin(hi * k2);
                            const double xr = lo <= 0 ? 1e9 : DOC_LAMP_X + dy * cos(lo * k2) / sin(lo * k2);
                            inside |= x > xl + 1.5 && x < xr - 1.5;
                            near |= x >= xl - 1.5 && x <= xr + 1.5;
                        }
                    if (inside) {
                        CHECK(v == THEME_MOCHA || v == SHOW_FADE_SNOW + 3);
                        ++in_ray;
                    } else if (!near) {
                        CHECK(v == THEME_ESPRESSO);
                        ++out_ray;
                    }
                }
        }
    CHECK(in_ray > 1000 && out_ray > 1000);
    /* Falling (stall 128) keeps the light; the glare puts it out and keeps the text where it was. */
    sign_frame(a, "PINE", 7, 1, 3, 128);
    CHECK(a[DOC_LAMP_Y][DOC_LAMP_X] == THEME_SNOW);
    sign_frame(a, "PINE", 7, 1, 3, 0);
    sign_frame(b, "PINE", 7, 1, 3, DOC_STALL_DONE);
    CHECK(b[DOC_LAMP_Y][DOC_LAMP_X] == THEME_ESPRESSO && lit_in_rows(b, DOC_LAMP_Y, 44) == 0);
    CHECK(memcmp(a, b, sizeof a[0] * DOC_LAMP_Y) == 0);
    /* The Outro: dark, every LED out, no light under it; without a tag, nothing hangs there. */
    const show_rig_t rest = show_rig(NULL, 4);
    show_after(a, &rest, 4, false, true, 0);
    CHECK(a[6][60] == THEME_MOCHA && lit_in_rows(a, DOC_LAMP_Y, 44) == 0);
    for (int c = 0; c < DOC_LED_COLS; ++c)
        for (int r = -DOC_LED_PAD; r < 7 + DOC_LED_PAD; ++r)
            CHECK(led(a, c, r) == THEME_ESPRESSO);
    show_after(a, &rest, 4, false, false, 0);
    CHECK(lit_in_rows(a, 0, 44) == 0);
    /* The footer box sinks as one piece, dots included: half way it is 17 px lower, at 256 it is gone. */
    show_after(b, &rest, 4, false, false, 128);
    CHECK(memcmp(a, b, sizeof a[0] * (SHOW_H - 34)) == 0);
    CHECK(memcmp(a[SHOW_H - 34], b[SHOW_H - 17], sizeof a[0] * 17) == 0);
    show_after(b, &rest, 4, false, false, 256);
    for (int y = SHOW_H - 34; y < SHOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x)
            CHECK(b[y][x] == THEME_ESPRESSO);
}

/**
 * @brief The cat's highest row (host, 30-12-2026): over every Meter, 2 to 20 Flips per beat and every
 *        Flip of two bars, the highest cat pixel is on DOC_HOP_TOP, so the sign's light must end above it.
 */
static void test_hop_top(void)
{
    static show_fb_t fb;
    int top = SHOW_H;
    for (uint8_t meter = 0; meter <= 7; ++meter)
        for (uint32_t k = 2; k <= 20; ++k)
            for (int32_t b = 0; b < 2 * (meter ? meter : 2); ++b)
                for (uint32_t j = 0; j < k; ++j) {
                    /* A fresh show_t and no Song tag, so every Flip is drawn whole and only the cat is up there. */
                    beat_pos_t p = in_bar(b, j, k, meter);
                    show_t s = {0};
                    show_update_in(&s, fb, &p, meter, NULL);
                    /* The first row with a cat tone, if it is above the best so far. */
                    for (int y = 0; y < top; ++y)
                        for (int x = 0; x < SHOW_W; ++x)
                            if (fb[y][x] >= SHOW_ART_BASE) {
                                top = y;
                                break;
                            }
                }
    CHECK(top == DOC_HOP_TOP);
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

/** @brief Dumps every Flip of two bars at 120 BPM for Meters 2 to 7 as ARGB8888 strips. */
static void dump_dances(const char *prefix)
{
    static show_fb_t fb;
    static uint32_t row[SHOW_W];
    for (uint8_t meter = 2; meter <= 7; ++meter) {
        /* Two bars of Beat marks plus the closing mark. */
        uint32_t marks[15], cursor = 0, frames = 0;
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
    test_nodes();
    test_path();
    test_unknown_meters();
    test_dots();
    test_place();
    test_margins();
    test_shadow();
    test_theme();
    test_notes();
    test_glow();
    test_sign();
    test_hop_top();
    /* Dumps are for eyes, not checks. */
    if (argc > 1)
        dump_dances(argv[1]);
    if (failures)
        printf("%d check(s) failed\n", failures);
    else
        printf("all core checks passed\n");
    return failures != 0;
}
