/**
 * @file gen_vectors.c
 * @brief Prints beat_locate, show_rig and show_shadow results, plus a hash of the whole
 *        frame show_update draws, so the App's JS mirror (js/beat.js, js/show.js) can be
 *        checked against the firmware core bit for bit.
 *
 * Build and run from the repo root (MSYS2 mingw64 gcc):
 *   gcc -std=c11 -O2 -ISrc/core App/tests/gen_vectors.c Src/core/beat.c Src/core/show.c -o gen_vectors
 *   ./gen_vectors 4001 > App/tests/vectors.txt
 * The argument is the step between sampled Play positions; smaller is denser.
 * First line: "marks" and the Beat marks. Second: "palette" and show_palette[0..31] in hex.
 * Then one line per case:
 *   meter first_downbeat n valid beat count flip flips bar_beat phase bx by bl hx hy
 *   cx cy rx ry fnv
 * where cx..ry is the shadow ellipse and fnv the FNV-1a hash of the 240 x 320 L8 frame.
 */
#include <stdio.h>
#include <stdlib.h>

#include "beat.h"
#include "show.h"

#define N_MARKS 48

/** @brief FNV-1a over the framebuffer, row by row; js/show.js frameHash computes the same. */
static uint32_t fnv1a(const show_fb_t fb)
{
    /* Offset basis, then xor-multiply per byte */
    uint32_t h = 2166136261u;
    for (int y = 0; y < SHOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x)
            h = (h ^ fb[y][x]) * 16777619u;
    return h;
}

/** @brief Fills marks with spans from a fixed tempo list, 70 to 180 BPM, at 22,050 Hz. */
static void make_marks(uint32_t *marks)
{
    /* Tempos chosen to hit every k from 2 to 6 and odd spans */
    static const double bpm[] = {70, 95, 120, 133, 150, 180, 61, 128.7};
    double t = 1000.0;
    for (int i = 0; i < N_MARKS; ++i) {
        marks[i] = (uint32_t)(t + 0.5);
        t += 22050.0 * 60.0 / bpm[i % 8];
    }
}

/** @brief Prints one vector line per sampled Play position for every Meter and Downbeat. */
int main(int argc, char **argv)
{
    uint32_t step = argc > 1 ? (uint32_t)atoi(argv[1]) : 4001u;
    uint32_t marks[N_MARKS];
    static show_fb_t fb;
    make_marks(marks);
    static const uint8_t meters[] = {0, 2, 3, 4};
    /* First line: the Beat marks themselves, so the JS side needs no copy of make_marks */
    printf("marks");
    for (int i = 0; i < N_MARKS; ++i) printf(" %u", marks[i]);
    printf("\n");
    /* Second line: the whole Palette in RGB888, so the App's colours are locked too */
    printf("palette");
    for (int i = 0; i < SHOW_PALETTE_SIZE; ++i) printf(" %06x", (unsigned)show_palette[i]);
    printf("\n");
    /* Every Meter, two first Downbeats, positions from before the first mark to past the last */
    for (int mi = 0; mi < 4; ++mi) {
        for (uint32_t fd = 0; fd < 2; ++fd) {
            beat_map_t map = {marks, N_MARKS, 22050, meters[mi], meters[mi] ? fd : 0};
            uint32_t cursor = 0;
            for (uint32_t n = 0; n < marks[N_MARKS - 1] + 3000; n += step) {
                beat_pos_t p = {0};
                bool ok = beat_locate(&map, n, &cursor, &p);
                show_rig_t r = show_rig(show_dance(map.meter), ok ? &p : NULL, map.meter);
                int16_t cx, cy, rx, ry;
                show_shadow(&r, &cx, &cy, &rx, &ry);
                /* A fresh show_t forces a full redraw of this frame */
                show_t s = {0};
                show_update(&s, fb, ok ? &p : NULL, map.meter);
                printf("%u %u %u %d %u %d %u %u %u %u %d %d %d %d %d %d %d %d %d %u\n", map.meter, map.first_downbeat,
                       n, ok, p.beat, p.count, p.flip, p.flips, p.bar_beat, p.phase_q16, r.body.x, r.body.y,
                       r.body.lean, r.head.x, r.head.y, cx, cy, rx, ry, fnv1a(fb));
            }
        }
    }
    return 0;
}
