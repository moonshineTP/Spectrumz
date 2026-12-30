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
 *   pose     scene t bx by bl hx hy, then zx zy zoom_q6 slot on per z index, then word_z
 *   posesum  scene fnv: the same fields for t = 0..29999, 30000, 31499 and 2^32 - 1
 *   ring     t buffered cap q16: scene_ring_q16 at edge cases
 *   ringsum  fnv: scene_ring_q16 over a dense grid of t, buffered and cap
 *   showconsts NAME=value for the glow, note and fade constants of show.h
 *   noteart  show_note_art, both glyphs, one byte per row
 *   glowsum  fnv: show_glow over the band, 4 rows and 2 columns around it included
 *   notes    meter first_downbeat n, then x y glyph slot on per note index: show_notes at
 *            every 4th show case, interleaved with the case lines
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

/** Fields of one scene_pose: rig (5), then x, y, zoom_q6, slot, on of each z, then word_z. */
#define POSE_FIELDS (5 + 5 * SCENE_Z_COUNT + 1)

/** @brief The scene_pose fields in print order: rig, the flying z's by index, wordmark z. */
static void pose_fields(scene_pose_t p, int32_t out[POSE_FIELDS])
{
    /* Rig in zoom-2 pixels */
    int n = 0;
    out[n++] = p.rig.body.x, out[n++] = p.rig.body.y, out[n++] = p.rig.body.lean;
    out[n++] = p.rig.head.x, out[n++] = p.rig.head.y;
    /* Each z slot: the k-th z since Begin sits in z[k % SCENE_Z_COUNT] */
    for (int i = 0; i < SCENE_Z_COUNT; ++i) {
        out[n++] = p.z[i].x, out[n++] = p.z[i].y, out[n++] = p.z[i].zoom_q6;
        out[n++] = (int32_t)p.z[i].slot, out[n++] = p.z[i].on;
    }
    out[n++] = p.word_z;
}

/** @brief Prints the scene lines: consts, pose, posesum, ring and ringsum (see the file comment). */
static void print_scenes(void)
{
    /* Every constant of scene.h, by name, so the App's table is locked to it */
    printf("consts HOLE_MIN_MS=%u SPIRAL_MS=%u RELEASE_MS=%u Z_PERIOD_MS=%u Z_FLIGHT_MS=%u Z_COUNT=%d"
           " NOD_PERIOD_MS=%u NOD_DROOP_MS=%u NOD_UP=%d NOD_DOWN=%d"
           " IDLE_BPM=%u IDLE_METER=%u IDLE_ZOOM=%d RIG_NUM=%d RIG_DEN=%d IDLE_PERIOD_MS=%u"
           " STAGE_W=%d RING_R=%d RING_W=%d INK_R=%d RIM_W=%d RIM_EDGE=%d SPIRAL_HALF_TURNS=%d"
           " TITLE_Y=%d STATUS_Y=%d CAT_X=%d CAT_TOP=%d CAT_FEET=%d SHADOW_RX=%d SHADOW_RY=%d"
           " GLYPH_W=%d GLYPH_H=%d ZSLOT_X=%d ZSLOT_Y=%d ZSLOT_W=%d ZSLOT_H=%d"
           " Z_FROM_X=%d Z_FROM_Y=%d Z_VIA_X=%d Z_VIA_Y=%d\n",
           SCENE_HOLE_MIN_MS, SCENE_SPIRAL_MS, SCENE_RELEASE_MS, SCENE_Z_PERIOD_MS, SCENE_Z_FLIGHT_MS,
           SCENE_Z_COUNT, SCENE_NOD_PERIOD_MS, SCENE_NOD_DROOP_MS, SCENE_NOD_UP, SCENE_NOD_DOWN,
           SCENE_IDLE_BPM, SCENE_IDLE_METER, SCENE_IDLE_ZOOM, SCENE_RIG_NUM, SCENE_RIG_DEN, SCENE_IDLE_PERIOD_MS,
           SCENE_STAGE_W, SCENE_RING_R, SCENE_RING_W, SCENE_INK_R, SCENE_RIM_W, SCENE_RIM_EDGE,
           SCENE_SPIRAL_HALF_TURNS, SCENE_TITLE_Y, SCENE_STATUS_Y, SCENE_CAT_X, SCENE_CAT_TOP, SCENE_CAT_FEET,
           SCENE_SHADOW_RX, SCENE_SHADOW_RY, SCENE_GLYPH_W, SCENE_GLYPH_H, SCENE_ZSLOT_X, SCENE_ZSLOT_Y,
           SCENE_ZSLOT_W, SCENE_ZSLOT_H, SCENE_Z_FROM_X, SCENE_Z_FROM_Y, SCENE_Z_VIA_X, SCENE_Z_VIA_Y);
    /* Sampled poses of every scene: a prime step through two periods, then the edges of the
     * nod, the z launches and landings, the period and the uint32 wrap */
    static const uint32_t edges[] = {999, 1000, 1001, 1999, 2000, 2001, 2499, 2500, 2501, 2999, 3000, 3001,
                                     29999, 30000, 31499, 4294967295u};
    static const uint32_t wrap[] = {30000, 31499, 4294967295u};
    const uint32_t n_edges = sizeof edges / sizeof edges[0];
    for (int s = SCENE_BEGIN; s <= SCENE_DANCE; ++s) {
        uint32_t step = s <= SCENE_READY ? 241u : 12347u;
        for (uint32_t i = 0, t = 0; i < 260 + n_edges; ++i) {
            /* Steps first, the edges after them; Hole and Dance only every 10th step */
            if (i < 260) t = i * step; else t = edges[i - 260];
            if (s > SCENE_READY && i % 10 != 0 && i < 260) continue;
            int32_t f[POSE_FIELDS];
            pose_fields(scene_pose((scene_t)s, t), f);
            printf("pose %d %u", s, t);
            for (int k = 0; k < POSE_FIELDS; ++k) printf(" %d", f[k]);
            printf("\n");
        }
    }
    /* Whole-period digests: every t of one period, plus the wrap edges */
    for (int s = SCENE_BEGIN; s <= SCENE_DANCE; ++s) {
        uint32_t h = FNV_BASIS;
        for (uint32_t i = 0; i < SCENE_IDLE_PERIOD_MS + 3; ++i) {
            uint32_t t = i < SCENE_IDLE_PERIOD_MS ? i : wrap[i - SCENE_IDLE_PERIOD_MS];
            int32_t f[POSE_FIELDS];
            pose_fields(scene_pose((scene_t)s, t), f);
            for (int k = 0; k < POSE_FIELDS; ++k) h = fnv_i32(h, f[k]);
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
    /* Every Meter with a Dance, the unknown one, and 1 and 8, which must draw as unknown */
    static const uint8_t meters[] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    uint32_t cases = 0;
    /* First line: the Beat marks themselves, so the JS side needs no copy of make_marks */
    printf("marks");
    for (int i = 0; i < N_MARKS; ++i) printf(" %u", marks[i]);
    printf("\n");
    /* Second line: the whole Palette in RGB888, so the App's colours are locked too */
    printf("palette");
    for (int i = 0; i < SHOW_PALETTE_SIZE; ++i) printf(" %06x", (unsigned)show_palette[i]);
    printf("\n");
    /* The show's glow, note and fade constants, the note art, and a digest of the glow line */
    printf("showconsts GLOW_X=%d GLOW_W=%d GLOW_Y=%d GLOW_H=%d NOTES=%d NOTE_W=%d NOTE_H=%d NOTE_ZOOM=%d"
           " FADE_STEPS=%d FADE_SNOW=%d FADE_HOLLY=%d\n",
           SHOW_GLOW_X, SHOW_GLOW_W, SHOW_GLOW_Y, SHOW_GLOW_H, SHOW_NOTES, SHOW_NOTE_W, SHOW_NOTE_H,
           SHOW_NOTE_ZOOM, SHOW_FADE_STEPS, SHOW_FADE_SNOW, SHOW_FADE_HOLLY);
    printf("noteart");
    for (int g = 0; g < 2; ++g)
        for (int r = 0; r < SHOW_NOTE_H; ++r) printf(" %02x", show_note_art[g][r]);
    printf("\n");
    uint32_t glow = FNV_BASIS;
    for (int y = SHOW_GLOW_Y - 4; y < SHOW_GLOW_Y + SHOW_GLOW_H + 4; ++y)
        for (int x = -2; x < SHOW_W + 2; ++x) glow = fnv_i32(glow, show_glow(x, y));
    printf("glowsum %u\n", glow);
    /* Then the Scenes: constants, poses, ring arcs */
    print_scenes();
    /* Every Meter, two first Downbeats, positions from before the first mark to past the last */
    for (size_t mi = 0; mi < sizeof meters / sizeof meters[0]; ++mi) {
        for (uint32_t fd = 0; fd < 2; ++fd) {
            beat_map_t map = {marks, N_MARKS, 22050, meters[mi], meters[mi] > 1 ? fd : 0};
            uint32_t cursor = 0;
            for (uint32_t n = 0; n < marks[N_MARKS - 1] + 3000; n += step) {
                beat_pos_t p = {0};
                bool ok = beat_locate(&map, n, &cursor, &p);
                show_rig_t r = show_rig(ok ? &p : NULL, map.meter);
                int16_t cx, cy, rx, ry;
                show_shadow(&r, &cx, &cy, &rx, &ry);
                /* A fresh show_t forces a full redraw of this frame */
                show_t s = {0};
                show_update(&s, fb, ok ? &p : NULL, map.meter);
                /* Every 4th case also names its notes field by field: x y glyph slot on, per index */
                if (++cases % 4 == 0) {
                    show_note_t notes[SHOW_NOTES];
                    show_notes(ok ? &p : NULL, map.meter, notes);
                    printf("notes %u %u %u", map.meter, map.first_downbeat, n);
                    for (int i = 0; i < SHOW_NOTES; ++i)
                        printf(" %d %d %u %u %d", notes[i].x, notes[i].y, notes[i].glyph, notes[i].slot, notes[i].on);
                    printf("\n");
                }
                printf("%u %u %u %d %u %d %u %u %u %u %d %d %d %d %d %d %d %d %d %u\n", map.meter, map.first_downbeat,
                       n, ok, p.beat, p.count, p.flip, p.flips, p.bar_beat, p.phase_q16, r.body.x, r.body.y,
                       r.body.lean, r.head.x, r.head.y, cx, cy, rx, ry, fnv1a(fb));
            }
        }
    }
    return 0;
}
