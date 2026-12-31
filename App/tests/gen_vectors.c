/**
 * @file gen_vectors.c
 * @brief Prints beat_locate, show_rig and show_shadow results, a hash of the whole frame
 *        show_update draws, the Scenes' constants, poses and ring arcs, and the kit's inputs
 *        (tilt, USER, show_update_in), so the App's JS mirror (js/beat.js, js/show.js,
 *        js/scene.js, js/input.js) can be checked against the firmware core bit for bit.
 *
 * Build and run from the repo root (MSYS2 mingw64 gcc):
 *   gcc -std=c11 -O2 -ISrc/core App/tests/gen_vectors.c Src/core/beat.c Src/core/show.c Src/core/scene.c Src/core/input.c -o gen_vectors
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
 *   outroring fnv: scene_outro_ring_q16 for t = 0..4000, and 2^32 - 1
 *   outrosunk fnv: scene_outro_sunk_q8 for t = 0..4000, and 2^32 - 1
 *   after    meter back t fnv: the frame of show_after for the Outro's pose and footer box at t
 *   showconsts NAME=value for the glow, note and fade constants of show.h
 *   noteart  show_note_art, both glyphs, one byte per row
 *   glowsum  fnv: show_glow over the band, 4 rows and 2 columns around it included
 *   notes    meter first_downbeat n, then x y glyph slot on per note index: show_notes at
 *            every 4th show case, interleaved with the case lines
 * Then one untagged line per show case:
 *   meter first_downbeat n valid beat count flip flips bar_beat phase bx by bl hx hy
 *   cx cy rx ry fnv
 * where cx..ry is the shadow ellipse and fnv the FNV-1a hash of the 240 x 320 frame.
 * Last, the kit's inputs, so every line above keeps its place:
 *   inputconsts NAME=value for every constant of input.h
 *   tilt     seq rate dt udeg panic mdeg lean: one tilt_step each, a new seq starts level
 *   tiltwalk seed steps fnv udeg: random readings around and past the dead zone and dt cap
 *   lean     udeg mdeg lean: tilt_mdeg and tilt_lean at the edges and the table's nodes
 *   leansum  fnv: tilt_mdeg and tilt_lean over the whole range, udeg step 333
 *   button   seq raw dt ret down held: one button_step each, a new seq starts released
 *   buttonwalk seed steps presses fnv: random bouncing levels and poll gaps
 *   stall    seq stalled dt ret ms: one stall_step each (ret 0..255), a new seq starts running
 *   stallwalk seed steps sum fnv: random runs and stops of the song, random gaps; sum of rets
 *   showin   meter n lean panic stall ret fnv: show_update_in from a fresh show_t, stall 0..255
 *   showseq  seq meter n lean panic stall ret fnv: show_update_in on one show_t that keeps
 *            what it drew, so the no-redraw rule and a stall's stiffness show
 * Last, the LED sign (a show_t with a Song tag):
 *   sign     meter tag n stall ret fnv: show_update_in from a fresh show_t
 *   signseq  n ret beat flip fnv: one show_t with tag PINE at Meter 4, 40 positions in a row
 *   signafter meter back t fnv: show_after with the dark sign
 */
#include <stdio.h>
#include <stdlib.h>

#include "beat.h"
#include "input.h"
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

/** @brief Prints the scene lines: consts, pose, posesum, the rings and after (see the file comment). */
static void print_scenes(show_fb_t fb)
{
    /* Every constant of scene.h, by name, so the App's table is locked to it */
    printf("consts HOLE_MIN_MS=%u SPIRAL_MS=%u RELEASE_MS=%u"
           " OUTRO_TURN_MS=%u OUTRO_SINK_MS=%u OUTRO_SLEEP_MS=%u OUTRO_HOLE_MS=%u OUTRO_FULL_MS=%u OUTRO_MS=%u OUTRO_Z_DY=%d Z_PERIOD_MS=%u Z_FLIGHT_MS=%u Z_COUNT=%d"
           " NOD_PERIOD_MS=%u NOD_DROOP_MS=%u NOD_UP=%d NOD_DOWN=%d"
           " IDLE_BPM=%u IDLE_METER=%u IDLE_ZOOM=%d RIG_NUM=%d RIG_DEN=%d IDLE_PERIOD_MS=%u"
           " STAGE_W=%d RING_R=%d RING_W=%d INK_R=%d RIM_W=%d RIM_EDGE=%d SPIRAL_HALF_TURNS=%d"
           " TITLE_Y=%d STATUS_Y=%d CAT_X=%d CAT_TOP=%d CAT_FEET=%d SHADOW_RX=%d SHADOW_RY=%d"
           " GLYPH_W=%d GLYPH_H=%d ZSLOT_X=%d ZSLOT_Y=%d ZSLOT_W=%d ZSLOT_H=%d"
           " Z_FROM_X=%d Z_FROM_Y=%d Z_VIA_X=%d Z_VIA_Y=%d\n",
           SCENE_HOLE_MIN_MS, SCENE_SPIRAL_MS, SCENE_RELEASE_MS,
           SCENE_OUTRO_TURN_MS, SCENE_OUTRO_SINK_MS, SCENE_OUTRO_SLEEP_MS, SCENE_OUTRO_HOLE_MS, SCENE_OUTRO_FULL_MS, SCENE_OUTRO_MS,
           SCENE_OUTRO_Z_DY, SCENE_Z_PERIOD_MS, SCENE_Z_FLIGHT_MS,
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
    for (int s = SCENE_BEGIN; s <= SCENE_OUTRO; ++s) {
        const bool moves = s != SCENE_HOLE && s != SCENE_DANCE;
        uint32_t step = moves ? 241u : 12347u;
        for (uint32_t i = 0, t = 0; i < 260 + n_edges; ++i) {
            /* Steps first, the edges after them; Hole and Dance only every 10th step */
            if (i < 260) t = i * step; else t = edges[i - 260];
            if (!moves && i % 10 != 0 && i < 260) continue;
            int32_t f[POSE_FIELDS];
            pose_fields(scene_pose((scene_t)s, t), f);
            printf("pose %d %u", s, t);
            for (int k = 0; k < POSE_FIELDS; ++k) printf(" %d", f[k]);
            printf("\n");
        }
    }
    /* Whole-period digests: every t of one period, plus the wrap edges */
    for (int s = SCENE_BEGIN; s <= SCENE_OUTRO; ++s) {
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
    /* The Outro: its ring and its footer box at every ms, then the stage after the music, from the turn to the last
     * nap frame, for every Meter with dots and two without */
    h = FNV_BASIS;
    for (uint32_t t = 0; t <= 4000; ++t)
        h = fnv_i32(h, scene_outro_ring_q16(t));
    printf("outroring %u\n", fnv_i32(h, scene_outro_ring_q16(4294967295u)));
    h = FNV_BASIS;
    for (uint32_t t = 0; t <= 4000; ++t)
        h = fnv_i32(h, scene_outro_sunk_q8(t));
    printf("outrosunk %u\n", fnv_i32(h, scene_outro_sunk_q8(4294967295u)));
    static const uint32_t at[] = {0, 299, 300, 600, 800, 1300, 1700, 2199, 2200};
    static const uint8_t meters[] = {0, 1, 2, 3, 4, 5, 6, 7};
    for (size_t m = 0; m < sizeof meters; ++m)
        for (size_t i = 0; i < sizeof at / sizeof at[0]; ++i) {
            const scene_pose_t p = scene_pose(SCENE_OUTRO, at[i]);
            const bool back = at[i] >= SCENE_OUTRO_TURN_MS;
            show_after(fb, &p.rig, meters[m], back, false, scene_outro_sunk_q8(at[i]));
            printf("after %u %d %u %u\n", meters[m], back, at[i], fnv1a(fb));
        }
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

/** @brief One step of a 32-bit LCG (Numerical Recipes); the parity test steps the same one. */
static uint32_t lcg(uint32_t *x)
{
    *x = *x * 1664525u + 1013904223u;
    return *x;
}

/** @brief Feeds one gyroscope reading and prints it with the state it leaves. */
static void print_tilt(int seq, tilt_t *t, int32_t rate, uint32_t dt)
{
    tilt_step(t, rate, dt);
    printf("tilt %d %d %u %d %d %d %d\n", seq, rate, dt, t->udeg, t->panic, tilt_mdeg(t), tilt_lean(t));
}

/** @brief Feeds one raw button level and prints it with what button_step returned. */
static void print_button(int seq, button_t *b, bool raw, uint32_t dt)
{
    bool r = button_step(b, raw, dt);
    printf("button %d %d %u %d %d %u\n", seq, raw, dt, r, b->down, b->held);
}

/** @brief Feeds one stalled-or-not reading and prints it with what stall_step returned. */
static void print_stall(int seq, stall_t *st, bool stalled, uint32_t dt)
{
    uint8_t r = stall_step(st, stalled, dt);
    printf("stall %d %d %u %d %u\n", seq, stalled, dt, r, st->ms);
}

/** @brief Prints the input.c and show_update_in vectors (the tags after the show cases). */
static void print_inputs(const uint32_t *marks, show_fb_t fb)
{
    printf("inputconsts TILT_MAX_MDEG=%d TILT_DEAD_MDPS=%d TILT_TAU_MS=%d TILT_PANIC_ON_MDEG=%d"
           " TILT_PANIC_OFF_MDEG=%d BUTTON_STABLE_MS=%d STALL_MS=%d STALL_FALL_MS=%d STALL_DONE=%d\n",
           TILT_MAX_MDEG, TILT_DEAD_MDPS, TILT_TAU_MS, TILT_PANIC_ON_MDEG, TILT_PANIC_OFF_MDEG, BUTTON_STABLE_MS,
           STALL_MS, STALL_FALL_MS, STALL_DONE);

    /* Tilt: every dead-zone edge and extreme rate at every dt edge, each from a level kit */
    static const int32_t rates[] = {2000, -2000, 1999, -1999, 0, 100000, -100000, INT32_MAX, INT32_MIN};
    static const uint32_t dts[] = {0, 1, 99, 100, 101, 4294967295u};
    int seq = 0;
    for (size_t i = 0; i < sizeof rates / sizeof rates[0]; ++i)
        for (size_t j = 0; j < sizeof dts / sizeof dts[0]; ++j) {
            tilt_t t = {0};
            print_tilt(seq++, &t, rates[i], dts[j]);
        }
    /* A swing: right past 20 degrees to the stop, left through both panic edges, then let it leak */
    tilt_t t = {0};
    for (int k = 0; k < 40; ++k) print_tilt(seq, &t, 100000, 10);
    for (int k = 0; k < 70; ++k) print_tilt(seq, &t, -100000, 10);
    for (int k = 0; k < 40; ++k) print_tilt(seq, &t, 0, 100);
    ++seq;
    /* Slow turns right at the dead zone's edge: 2000 counts, 1999 only leaks */
    t = (tilt_t){0};
    for (int k = 0; k < 30; ++k) print_tilt(seq, &t, k < 15 ? 2000 : 1999, 100);
    ++seq;

    /* Long random walks: a quarter near the dead zone, half wide turns, a quarter still */
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        uint32_t x = seed, h = FNV_BASIS;
        const uint32_t steps = 100000;
        t = (tilt_t){0};
        for (uint32_t i = 0; i < steps; ++i) {
            uint32_t a = lcg(&x), b = lcg(&x);
            int32_t rate = (a & 3) == 0 ? (int32_t)((a >> 8) % 5001u) - 2500
                         : (a & 3) == 3 ? 0 : (int32_t)((a >> 8) % 1000001u) - 500000;
            tilt_step(&t, rate, b % 121u);
            h = fnv_i32(fnv_i32(fnv_i32(h, t.udeg), t.panic), tilt_lean(&t));
        }
        printf("tiltwalk %u %u %u %d\n", seed, steps, h, t.udeg);
    }

    /* tilt_lean at the table's nodes, just around them, and at both stops */
    static const int32_t udegs[] = {0, 999, -999, 1000, -1000, 1999, 255999, 256000, 4999999, 5000000,
                                    -5000000, 5000999, 10000000, 12345678, -12345678, 15000000, 20000000,
                                    25000000, 29999999, -29999999, 30000000, -30000000};
    for (size_t i = 0; i < sizeof udegs / sizeof udegs[0]; ++i) {
        tilt_t u = {udegs[i], false};
        printf("lean %d %d %d\n", udegs[i], tilt_mdeg(&u), tilt_lean(&u));
    }
    uint32_t h = FNV_BASIS;
    for (int32_t v = -30000000; v <= 30000000; v += 333) {
        tilt_t u = {v, false};
        h = fnv_i32(fnv_i32(h, tilt_mdeg(&u)), tilt_lean(&u));
    }
    printf("leansum %u\n", h);

    /* Button runs, each from released: clean 1 ms polling, bounces, slow polling, the 20 ms
     * edge, no time passing, and a held count that wraps */
    button_t b = {0};
    for (int k = 0; k < 25; ++k) print_button(seq, &b, true, 1);
    for (int k = 0; k < 25; ++k) print_button(seq, &b, false, 1);
    ++seq;
    b = (button_t){0};
    static const bool bounce[] = {1, 0, 1, 0, 1, 1, 0, 1};
    for (size_t k = 0; k < sizeof bounce / sizeof bounce[0]; ++k) print_button(seq, &b, bounce[k], 1);
    for (int k = 0; k < 25; ++k) print_button(seq, &b, true, 1);
    static const bool unbounce[] = {0, 1, 0};
    for (size_t k = 0; k < sizeof unbounce / sizeof unbounce[0]; ++k) print_button(seq, &b, unbounce[k], 1);
    for (int k = 0; k < 25; ++k) print_button(seq, &b, false, 1);
    ++seq;
    b = (button_t){0};
    print_button(seq, &b, true, 1000);
    print_button(seq, &b, true, 1000);
    print_button(seq, &b, false, 1000);
    print_button(seq, &b, false, 1000);
    ++seq;
    b = (button_t){0};
    print_button(seq, &b, true, 5);
    print_button(seq, &b, true, 19);
    print_button(seq, &b, true, 1);
    print_button(seq, &b, false, 0);
    print_button(seq, &b, false, 20);
    ++seq;
    b = (button_t){0};
    for (int k = 0; k < 5; ++k) print_button(seq, &b, true, 0);
    ++seq;
    b = (button_t){0};
    print_button(seq, &b, true, 7);
    print_button(seq, &b, true, 4294967295u);
    print_button(seq, &b, true, 3);
    print_button(seq, &b, true, 25);
    ++seq;

    /* Random levels that flip about every 16 readings, polled every 0..6 ms, now and then 50 ms */
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        uint32_t x = seed, presses = 0;
        const uint32_t steps = 100000;
        bool level = false;
        h = FNV_BASIS;
        b = (button_t){0};
        for (uint32_t i = 0; i < steps; ++i) {
            uint32_t a = lcg(&x);
            if ((a >> 4) % 16u == 0) level = !level;
            uint32_t dt = (a >> 20) % 97u == 0 ? 50u : (a >> 12) % 7u;
            bool r = button_step(&b, level, dt);
            presses += r;
            h = fnv_i32(fnv_i32(fnv_i32(h, r), b.down), (int32_t)b.held);
        }
        printf("buttonwalk %u %u %u %u\n", seed, steps, presses, h);
    }

    /* stall_step runs, each from a running song: the 1,200 ms edge at 1 ms, a gap that runs
     * past the limit, a restart of the count, 33 ms polling, and no time passing */
    stall_t st = {0};
    print_stall(seq, &st, true, 1);
    print_stall(seq, &st, true, 1);
    print_stall(seq, &st, true, 1198);
    print_stall(seq, &st, true, 1);
    print_stall(seq, &st, true, 4294967295u);
    print_stall(seq, &st, false, 5);
    print_stall(seq, &st, true, 1000);
    print_stall(seq, &st, true, 1199);
    print_stall(seq, &st, true, 1);
    print_stall(seq, &st, false, 0);
    print_stall(seq, &st, false, 7);
    ++seq;
    st = (stall_t){0};
    for (int k = 0; k < 40; ++k) print_stall(seq, &st, true, 33);
    ++seq;
    st = (stall_t){0};
    for (int k = 0; k < 4; ++k) print_stall(seq, &st, true, 0);
    ++seq;
    /* The fall: 0 up to 1,000 ms, then 1, 2, ... 255 at 1,200 ms */
    st = (stall_t){0};
    static const uint32_t fall[] = {0, 999, 1, 1, 100, 98, 1, 1};
    for (size_t k = 0; k < sizeof fall / sizeof fall[0]; ++k) print_stall(seq, &st, true, fall[k]);
    ++seq;
    /* Random runs and stops: the song stops about one reading in 8 and stays stopped a while */
    for (uint32_t seed = 1; seed <= 3; ++seed) {
        uint32_t x = seed, glares = 0;
        const uint32_t steps = 100000;
        bool stalled = false;
        h = FNV_BASIS;
        st = (stall_t){0};
        for (uint32_t i = 0; i < steps; ++i) {
            uint32_t a = lcg(&x);
            if ((a >> 4) % 8u == 0) stalled = !stalled;
            uint32_t dt = (a >> 20) % 61u == 0 ? 2000u : (a >> 12) % 41u;
            uint8_t r = stall_step(&st, stalled, dt);
            glares += r;
            h = fnv_i32(fnv_i32(h, r), (int32_t)st.ms);
        }
        printf("stallwalk %u %u %u %u\n", seed, steps, glares, h);
    }

    /* show_update_in from a fresh show_t: every Meter, outside and inside the Beat map, leans
     * that the clamp bites, the startled face, and a stall (which a fresh show_t draws as asked) */
    static const show_in_t ins[] = {{0, false, 0},   {41, false, 0},  {-41, true, 0},    {32767, false, 0},
                                    {-32768, true, 0}, {12, true, 0},  {0, false, 1},     {41, true, 128},
                                    {-41, false, 220}, {0, false, 254}, {20, true, 255}};
    static const uint8_t meters[] = {0, 2, 3, 4, 5, 6, 7};
    const int n_meters = sizeof meters / sizeof meters[0];
    const uint32_t ns[] = {0, marks[20] + 777, marks[31] + 5000, marks[N_MARKS - 1] + 2000};
    for (int mi = 0; mi < n_meters; ++mi)
        for (int ni = 0; ni < 4; ++ni)
            for (size_t k = 0; k < sizeof ins / sizeof ins[0]; ++k) {
                beat_map_t map = {marks, N_MARKS, 22050, meters[mi], 0};
                uint32_t cursor = 0;
                beat_pos_t p = {0};
                bool ok = beat_locate(&map, ns[ni], &cursor, &p);
                show_t sh = {0};
                bool r = show_update_in(&sh, fb, ok ? &p : NULL, map.meter, &ins[k]);
                printf("showin %u %u %d %d %d %d %u\n", map.meter, ns[ni], ins[k].lean, ins[k].panic, ins[k].stall,
                       r, fnv1a(fb));
            }

    /* show_update_in on one show_t per run: same frame twice (no redraw), a new lean, a stall
     * that keeps the drawn lean and face whatever the kit does, the next Flip while stalled,
     * the song running again; then a run whose very first frame is a stall */
    static const struct {
        int pos;
        show_in_t in;
    } script[] = {{0, {0, false, 0}},    {0, {0, false, 0}},     {0, {20, false, 0}},
                  {0, {20, false, 1}},    {0, {-30, true, 128}},  {1, {-30, true, 255}},
                  {1, {-30, true, 255}},  {1, {-30, true, 0}},    {1, {-30, true, 0}},
                  {2, {-30, true, 220}},  {2, {41, false, 220}},  {3, {5, false, 0}}};
    for (int mi = 0; mi < n_meters; ++mi) {
        beat_map_t map = {marks, N_MARKS, 22050, meters[mi], 0};
        const uint32_t at[] = {marks[20] + 777, marks[21] + 100, marks[22] + 100, marks[N_MARKS - 1] + 2000};
        show_t sh = {0};
        for (size_t k = 0; k < sizeof script / sizeof script[0]; ++k) {
            uint32_t cursor = 0;
            beat_pos_t p = {0};
            bool ok = beat_locate(&map, at[script[k].pos], &cursor, &p);
            bool r = show_update_in(&sh, fb, ok ? &p : NULL, map.meter, &script[k].in);
            printf("showseq %d %u %u %d %d %d %d %u\n", seq, map.meter, at[script[k].pos], script[k].in.lean,
                   script[k].in.panic, script[k].in.stall, r, fnv1a(fb));
        }
        ++seq;
        /* A stall on a show_t that has drawn nothing takes the call's lean and face */
        show_t fresh = {0};
        const show_in_t first = {33, true, 200};
        uint32_t cursor = 0;
        beat_pos_t p = {0};
        bool ok = beat_locate(&map, at[0], &cursor, &p);
        bool r = show_update_in(&fresh, fb, ok ? &p : NULL, map.meter, &first);
        printf("showseq %d %u %u %d %d %d %d %u\n", seq, map.meter, at[0], first.lean, first.panic, first.stall, r,
               fnv1a(fb));
        ++seq;
    }
}

/** @brief Copies a Song tag of up to 4 characters into s, as the caller of show_update_in does. */
static void set_tag(show_t *s, const char *tag)
{
    for (int i = 0; i < 4 && tag[i]; ++i)
        s->tag[i] = tag[i];
}

/**
 * @brief The LED sign: show_update_in with a Song tag from a fresh show_t, for every Meter with a
 *        Dance and the unknown one, tags of 3 and 4 characters and one with digits, outside and
 *        inside the Beat map, running, falling and glaring; then one show_t over 40 Play positions
 *        in a row, so the scroll and the rays move Flip by Flip; then show_after with the dark sign.
 */
static void print_sign(const uint32_t *marks, show_fb_t fb)
{
    static const char *const tags[] = {"PURR", "RAY", "R2D2"};
    static const uint8_t meters[] = {0, 2, 3, 4, 5, 6, 7};
    static const uint8_t stalls[] = {0, 128, STALL_DONE};
    const uint32_t ns[] = {0, marks[20] + 777, marks[31] + 5000, marks[N_MARKS / 2] + 3333, marks[N_MARKS - 1] + 2000};
    for (size_t mi = 0; mi < sizeof meters; ++mi)
        for (size_t ti = 0; ti < sizeof tags / sizeof tags[0]; ++ti)
            for (size_t ni = 0; ni < sizeof ns / sizeof ns[0]; ++ni)
                for (size_t si = 0; si < sizeof stalls; ++si) {
                    beat_map_t map = {marks, N_MARKS, 22050, meters[mi], 0};
                    uint32_t cursor = 0;
                    beat_pos_t p = {0};
                    const bool ok = beat_locate(&map, ns[ni], &cursor, &p);
                    show_t sh = {0};
                    set_tag(&sh, tags[ti]);
                    const show_in_t in = {0, false, stalls[si]};
                    const bool r = show_update_in(&sh, fb, ok ? &p : NULL, map.meter, &in);
                    printf("sign %u %s %u %u %d %u\n", map.meter, tags[ti], ns[ni], stalls[si], r, fnv1a(fb));
                }
    /* One show_t through 40 positions 1,500 samples apart: a redraw on each new Flip only */
    beat_map_t map = {marks, N_MARKS, 22050, 4, 0};
    show_t sh = {0};
    set_tag(&sh, "PINE");
    uint32_t cursor = 0;
    for (uint32_t k = 0; k < 40; ++k) {
        const uint32_t n = marks[10] + k * 1500u;
        beat_pos_t p = {0};
        const bool ok = beat_locate(&map, n, &cursor, &p);
        const bool r = show_update_in(&sh, fb, ok ? &p : NULL, map.meter, NULL);
        printf("signseq %u %d %u %u %u\n", n, r, p.beat, p.flip, fnv1a(fb));
    }
    /* The Outro with the dark sign, at the turn and in the nap */
    static const uint32_t at[] = {0, 300, 1300, 2200};
    for (size_t m = 0; m < 2; ++m)
        for (size_t i = 0; i < sizeof at / sizeof at[0]; ++i) {
            const scene_pose_t pose = scene_pose(SCENE_OUTRO, at[i]);
            const bool back = at[i] >= SCENE_OUTRO_TURN_MS;
            show_after(fb, &pose.rig, m ? 4 : 0, back, true, scene_outro_sunk_q8(at[i]));
            printf("signafter %u %d %u %u\n", m ? 4u : 0u, back, at[i], fnv1a(fb));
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
    print_scenes(fb);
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
    /* The kit's inputs, then the LED sign, so every line above keeps its place */
    print_inputs(marks, fb);
    print_sign(marks, fb);
    return 0;
}
