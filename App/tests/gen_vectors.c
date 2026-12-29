/**
 * @file gen_vectors.c
 * @brief Prints beat_locate, show_rig and show_shadow results, a hash of the whole frame
 *        show_update draws, and the Scenes' constants, poses and ring arcs, so the App's JS
 *        mirror (js/beat.js, js/show.js, js/scene.js) can be checked against the firmware
 *        core bit for bit.
 *
 * Build and run from the repo root (MSYS2 mingw64 gcc):
 *   gcc -std=c11 -O2 -ISrc/core App/tests/gen_vectors.c Src/core/beat.c Src/core/show.c Src/core/scene.c -o gen_vectors
 *   ./gen_vectors 4001 > App/tests/vectors.txt
 * The argument is the step between sampled Play positions; smaller is denser.
 * Tagged lines first, one tag each:
 *   marks    the Beat marks
 *   palette  show_palette[0..31] in hex
 *   consts   NAME=value for every SCENE_* constant in scene.h
 *   pose     scene t bx by bl hx hy zx zy zoom_q6 slot on word_z: scene_pose at sampled t
 *   posesum  scene fnv: the same fields for t = 0..29999, 30000, 31499 and 2^32 - 1
 *   ring     t buffered cap q16: scene_ring_q16 at edge cases
 *   ringsum  fnv: scene_ring_q16 over a dense grid of t, buffered and cap
 * Then one untagged line per show case:
 *   meter first_downbeat n valid beat count flip flips bar_beat phase bx by bl hx hy
 *   cx cy rx ry fnv
 * where cx..ry is the shadow ellipse and fnv the FNV-1a hash of the 240 x 320 L8 frame.
 */
#include <stdio.h>
#include <stdlib.h>

#include "beat.h"
#include "scene.h"
#include "show.h"

#define N_MARKS 48
#define FNV_BASIS 2166136261u
#define FNV_PRIME 16777619u

/** @brief FNV-1a over the framebuffer, row by row; js/show.js frameHash computes the same. */
static uint32_t fnv1a(const show_fb_t fb)
{
    /* Offset basis, then xor-multiply per byte */
    uint32_t h = FNV_BASIS;
    for (int y = 0; y < SHOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x)
            h = (h ^ fb[y][x]) * FNV_PRIME;
    return h;
}

/** @brief Folds one value into an FNV-1a hash as 4 bytes, little-endian; js/scene.js folds the same. */
static uint32_t fnv_i32(uint32_t h, int32_t v)
{
    /* Low byte first */
    for (int k = 0; k < 4; ++k)
        h = (h ^ (uint8_t)((uint32_t)v >> (8 * k))) * FNV_PRIME;
    return h;
}

/** @brief The scene_pose fields in print order: rig, flying z, wordmark z. */
static void pose_fields(scene_pose_t p, int32_t out[12])
{
    /* Rig in zoom-2 pixels, then the z, then the wordmark's z */
    int32_t v[12] = {p.rig.body.x, p.rig.body.y, p.rig.body.lean, p.rig.head.x, p.rig.head.y,
                     p.z.x, p.z.y, p.z.zoom_q6, (int32_t)p.z.slot, p.z.on, p.word_z, 0};
    for (int k = 0; k < 12; ++k) out[k] = v[k];
}

/** @brief Prints the consts, pose, posesum, ring and ringsum lines (see the file comment). */
static void print_scenes(void)
{
    /* Every constant of scene.h, by name, so the App's table is locked to it */
    printf("consts HOLE_MIN_MS=%u SPIRAL_MS=%u RELEASE_MS=%u Z_PERIOD_MS=%u Z_FLIGHT_MS=%u"
           " IDLE_BPM=%u IDLE_METER=%u IDLE_ZOOM=%d RIG_NUM=%d RIG_DEN=%d IDLE_PERIOD_MS=%u"
           " STAGE_W=%d RING_R=%d RING_W=%d INK_R=%d RIM_W=%d RIM_EDGE=%d SPIRAL_HALF_TURNS=%d"
           " CAT_X=%d CAT_TOP=%d CAT_FEET=%d SHADOW_RX=%d SHADOW_RY=%d GOLD_Y=%d GLYPH_W=%d GLYPH_H=%d"
           " ZSLOT_X=%d ZSLOT_Y=%d ZSLOT_W=%d ZSLOT_H=%d Z_FROM_X=%d Z_FROM_Y=%d Z_VIA_X=%d Z_VIA_Y=%d\n",
           SCENE_HOLE_MIN_MS, SCENE_SPIRAL_MS, SCENE_RELEASE_MS, SCENE_Z_PERIOD_MS, SCENE_Z_FLIGHT_MS,
           SCENE_IDLE_BPM, SCENE_IDLE_METER, SCENE_IDLE_ZOOM, SCENE_RIG_NUM, SCENE_RIG_DEN, SCENE_IDLE_PERIOD_MS,
           SCENE_STAGE_W, SCENE_RING_R, SCENE_RING_W, SCENE_INK_R, SCENE_RIM_W, SCENE_RIM_EDGE,
           SCENE_SPIRAL_HALF_TURNS, SCENE_CAT_X, SCENE_CAT_TOP, SCENE_CAT_FEET, SCENE_SHADOW_RX,
           SCENE_SHADOW_RY, SCENE_GOLD_Y, SCENE_GLYPH_W, SCENE_GLYPH_H, SCENE_ZSLOT_X, SCENE_ZSLOT_Y,
           SCENE_ZSLOT_W, SCENE_ZSLOT_H, SCENE_Z_FROM_X, SCENE_Z_FROM_Y, SCENE_Z_VIA_X, SCENE_Z_VIA_Y);
    /* Sampled poses of every scene: a prime step through two periods, then the edges */
    static const uint32_t edges[] = {1499, 1500, 1501, 2999, 3000, 3001, 29999, 30000, 31499, 4294967295u};
    for (int s = SCENE_BEGIN; s <= SCENE_DANCE; ++s) {
        uint32_t step = s <= SCENE_READY ? 241u : 12347u;
        for (uint32_t i = 0, t = 0; i < 260 + sizeof edges / sizeof edges[0]; ++i) {
            /* Steps first, the edges after them */
            if (i < 260) t = i * step; else t = edges[i - 260];
            if (s > SCENE_READY && i % 10 != 0 && i < 260) continue;
            int32_t f[12];
            pose_fields(scene_pose((scene_t)s, t), f);
            printf("pose %d %u %d %d %d %d %d %d %d %d %d %d %d\n", s, t, f[0], f[1], f[2], f[3], f[4],
                   f[5], f[6], f[7], f[8], f[9], f[10]);
        }
    }
    /* Whole-period digests: every t of one period, plus the wrap edges */
    for (int s = SCENE_BEGIN; s <= SCENE_DANCE; ++s) {
        uint32_t h = FNV_BASIS;
        for (uint32_t i = 0; i < SCENE_IDLE_PERIOD_MS + 3; ++i) {
            uint32_t t = i < SCENE_IDLE_PERIOD_MS ? i : edges[i - SCENE_IDLE_PERIOD_MS + 7];
            int32_t f[12];
            pose_fields(scene_pose((scene_t)s, t), f);
            for (int k = 0; k < 11; ++k) h = fnv_i32(h, f[k]);
        }
        printf("posesum %d %u\n", s, h);
    }
    /* Ring arc at the edges: empty and zero-size buffers, exact fills, the largest uint32 */
    static const uint32_t ts[] = {0, 1, 2, 100, 1499, 1500, 2999, 3000, 3001, 60000, 4294967295u};
    static const uint32_t bc[][2] = {{0, 0}, {5, 0}, {0, 65536}, {1, 65536}, {32767, 65536}, {65535, 65536},
                                     {65536, 65536}, {70000, 65536}, {1, 3}, {2, 3}, {12345, 100000},
                                     {1, 4294967295u}, {4294967294u, 4294967295u}, {4294967295u, 4294967295u}};
    for (size_t i = 0; i < sizeof ts / sizeof ts[0]; ++i)
        for (size_t j = 0; j < sizeof bc / sizeof bc[0]; ++j)
            printf("ring %u %u %u %u\n", ts[i], bc[j][0], bc[j][1], scene_ring_q16(ts[i], bc[j][0], bc[j][1]));
    /* Dense digest: t across the 3 s, buffered across three buffer sizes and past them */
    static const uint32_t caps[] = {65536, 40000, 1};
    uint32_t h = FNV_BASIS;
    for (size_t c = 0; c < sizeof caps / sizeof caps[0]; ++c)
        for (uint32_t t = 0; t < 3100; t += 13)
            for (uint32_t b = 0; b < 70000; b += 997)
                h = fnv_i32(h, scene_ring_q16(t, b, caps[c]));
    printf("ringsum %u\n", h);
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
    /* Then the Scenes: constants, poses, ring arcs */
    print_scenes();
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
