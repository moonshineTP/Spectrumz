/**
 * @file test_core.c
 * @brief Host tests for the core: Flip rule, Beat phase, bar position, seek, dances.
 *
 * Optional argv[1] = dump prefix: writes <prefix>_m2.bin, <prefix>_m3.bin and
 * <prefix>_m4.bin, each an ARGB8888 strip (240 x 320 per frame) of every Flip over two
 * bars at 120 BPM, for Sim/tools/strip_preview.py. Same pixel format as the Renode dump.
 */
#include <stdio.h>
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

/** @brief Counts opaque pixels of one art layer that the framebuffer does not hold where (x, y) puts it. */
static int layer_misses(const show_fb_t fb, const char (*layer)[ART_W + 1], int rows, int first_row,
                        int x, int y)
{
    int misses = 0;
    /* Compare each opaque art pixel with the top-left screen pixel of its ZOOM block. */
    for (int r = first_row; r < rows; ++r)
        for (int c = 0; c < ART_W; ++c) {
            char ch = layer[r][c];
            if (ch == '.')
                continue;
            int tone = SHOW_ART_BASE + (ch <= '9' ? ch - '0' : ch - 'a' + 10);
            misses += fb[y + r * SHOW_ZOOM][x + c * SHOW_ZOOM] != tone;
        }
    return misses;
}

/** @brief show_place follows the rig, keeps the head on the body, and matches the L8 raster at rest. */
static void test_place(void)
{
    /* Rest pose: the head image at the canvas top, the body image ART_BODY_Y rows below it. */
    int16_t bx0, by0, hx0, hy0, bx, by, hx, hy;
    show_rig_t rest = show_rig(DANCE_HAO_HUNG, NULL, 4);
    show_place(&rest, &bx0, &by0, &hx0, &hy0);
    CHECK(bx0 == hx0 && by0 - hy0 == ART_BODY_Y * SHOW_ZOOM);
    /* Absolute rest anchors, with the cat lifted 20 px off the footer. */
    CHECK(bx0 == 24 && by0 == 155 && hx0 == 24 && hy0 == 53);

    /* A pose moves both images by body.x/y plus lean/2, and the head further by its offset. */
    static const int16_t leans[] = {0, 9, -7, 12};
    for (unsigned i = 0; i < sizeof leans / sizeof leans[0]; ++i) {
        show_rig_t rig = {.body = {.x = 5, .y = -7, .lean = leans[i]}, .head = {.x = -12, .y = 6}};
        show_place(&rig, &bx, &by, &hx, &hy);
        CHECK(bx - bx0 == 5 + leans[i] / 2 && by - by0 == -7);
        CHECK(hx - hx0 == 5 + leans[i] / 2 - 12 && hy - hy0 == -7 + 6);
        /* Lean never changes the head-minus-body offset, so the slack still holds. */
        CHECK((hx - bx) - (hx0 - bx0) == -12 && (hy - by) - (hy0 - by0) == 6);
    }

    /* The raster at rest draws both layers exactly where show_place says: the whole head, and
     * the body rows the head does not cover. */
    static show_fb_t fb;
    show_t s = {0};
    show_update(&s, fb, NULL, 4);
    CHECK(layer_misses(fb, ART_HEAD, ART_HEAD_H, 0, hx0, hy0) == 0);
    CHECK(layer_misses(fb, ART_BODY, ART_BODY_H, ART_HEAD_H - ART_BODY_Y, bx0, by0) == 0);
}

/** @brief show_shadow: rest place and size, shrinking with height down to 1 px, following body.x + lean/2. */
static void test_shadow(void)
{
    int16_t cx, cy, rx, ry, cx1, cy1, rx1 = 0, ry1 = 0, bx, by, hx, hy;
    /* Rest: centred under the cat, on the ground line at the feet bottom. */
    show_rig_t rest = show_rig(DANCE_HAO_HUNG, NULL, 4);
    show_shadow(&rest, &cx, &cy, &rx, &ry);
    show_place(&rest, &bx, &by, &hx, &hy);
    CHECK(cx == 120 && cy == 269 && cy == hy + ART_H * SHOW_ZOOM);
    CHECK(rx == 52 && ry == 6);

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

    /* The centre follows body.x + lean/2, as the Board's rigid body image does. */
    show_rig_t slide = {.body = {.x = 7, .lean = -9}};
    show_shadow(&slide, &cx1, &cy1, &rx1, &ry1);
    CHECK(cx1 == cx + 7 + (-9) / 2);
}

/** @brief The Theme sits in Palette slots 0..7 by rank, slots 8..15 stay free, cat tones follow. */
static void test_theme(void)
{
    /* Rank 1..8 from CONTEXT.md "Theme": Espresso, Mocha, Snow, Sand, Stone, Ash, Ink, Holly. */
    static const uint32_t ranked[THEME_COUNT] = {0x2A201B, 0x3D312A, 0xFBF8F1, 0xC9B9A3,
                                                 0x907E6D, 0x6D5D4F, 0x0F0B09, 0xFF6B6B};
    for (int i = 0; i < THEME_COUNT; ++i)
        CHECK(show_palette[i] == ranked[i]);
    CHECK(THEME_ESPRESSO == 0 && THEME_HOLLY == 7 && THEME_COUNT == 8);
    /* Free slots stay zero; the cat's tones follow from SHOW_ART_BASE in art order. */
    for (int i = THEME_COUNT; i < SHOW_ART_BASE; ++i)
        CHECK(show_palette[i] == 0);
    static const uint32_t art[] = {ART_PALETTE_LIST};
    for (size_t i = 0; i < sizeof art / sizeof art[0]; ++i)
        CHECK(show_palette[SHOW_ART_BASE + i] == art[i]);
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
    test_shadow();
    test_theme();
    /* Dumps are for eyes, not checks. */
    if (argc > 1)
        dump_dances(argv[1]);
    if (failures)
        printf("%d check(s) failed\n", failures);
    else
        printf("all core checks passed\n");
    return failures != 0;
}
