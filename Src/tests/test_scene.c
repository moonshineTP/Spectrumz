/**
 * @file test_scene.c
 * @brief Host tests for scene.h: Ready's warm-up, Begin's nod and z stream, the period, the wordmark's z,
 *        the Outro's nap and the ring arcs.
 *
 * Optional argv[1] = dump prefix: writes <prefix>_begin.bin (Begin, 0 to 5.9 s every 100 ms)
 * and <prefix>_ready.bin (Ready, one bar every 77 ms), ARGB8888 strips of 240 x 320 frames for
 * Sim/tools/strip_preview.py. That raster is a sketch for eyes, not a port: Font12 belongs to the
 * Board's BSP, so the wordmark's letters are Ash cells and the z is a hand-drawn 7 x 12 glyph.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "scene.h"

#include "../art/damdam.h"

#define CHECK(cond) (void)((cond) || (fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond), ++failures))

static int failures;

/** @brief True when two z's match field by field. */
static bool same_z(const scene_z_t *a, const scene_z_t *b)
{
    return a->x == b->x && a->y == b->y && a->zoom_q6 == b->zoom_q6 && a->slot == b->slot && a->on == b->on;
}

/** @brief True when two poses match in rig, every z and word_z. */
static bool same_pose(const scene_pose_t *a, const scene_pose_t *b)
{
    /* show_rig_t is six int16_t with no padding, so memcmp is exact. */
    bool same = memcmp(&a->rig, &b->rig, sizeof a->rig) == 0 && a->word_z == b->word_z;
    for (int i = 0; i < SCENE_Z_COUNT; ++i)
        same = same && same_z(&a->z[i], &b->z[i]);
    return same;
}

/** @brief Ready's rig straight from 64-bit time, no wrap: the reference scene_pose must match. */
static show_rig_t ref_rig(uint64_t t_ms)
{
    /* Same beat grid as scene.c, but beats count up from 0 without ever wrapping. */
    uint64_t q = t_ms * SCENE_IDLE_BPM;
    beat_pos_t p = {0};
    p.beat = (uint32_t)(q / 60000u);
    p.count = (int32_t)(q / 60000u);
    p.flips = 60000u;
    p.flip = (uint32_t)(q % 60000u);
    p.bar_beat = (uint8_t)(q / 60000u % SCENE_IDLE_METER);
    show_rig_t r = show_rig(&p, SCENE_IDLE_METER);
    /* Scale to zoom 2 the same way. */
    r.body.x = (int16_t)(r.body.x / 2);
    r.body.y = (int16_t)(r.body.y / 2);
    r.body.lean = (int16_t)(r.body.lean / 2);
    r.head.x = (int16_t)(r.head.x / 2);
    r.head.y = (int16_t)(r.head.y / 2);
    return r;
}

/** @brief Ready is warming up: small hops on every beat, the head inside the zoom-2 slack 8 / 8 / 4. */
static void test_warmup(void)
{
    /* The idle dance is Hào Hứng, and the zoom-2 slack is the art's slack doubled. */
    CHECK(SCENE_IDLE_METER == 4);
    CHECK(ART_SLACK_X * SCENE_IDLE_ZOOM == 8 && ART_SLACK_Y * SCENE_IDLE_ZOOM == 8 &&
          ART_SLACK_DOWN * SCENE_IDLE_ZOOM == 4);
    int lean_lo = 0, lean_hi = 0, hx_lo = 0, hx_hi = 0, up = 0, top = SHOW_H;
    for (uint32_t t = 0; t < SCENE_IDLE_PERIOD_MS; ++t) {
        show_rig_t r = scene_pose(SCENE_READY, t).rig;
        CHECK(r.head.x >= -8 && r.head.x <= 8 && r.head.y >= -8 && r.head.y <= 4 && r.head.lean == 0);
        /* Track the range: both sides, the highest hop, and the top of the head. */
        lean_lo = r.body.lean < lean_lo ? r.body.lean : lean_lo;
        lean_hi = r.body.lean > lean_hi ? r.body.lean : lean_hi;
        hx_lo = r.head.x < hx_lo ? r.head.x : hx_lo;
        hx_hi = r.head.x > hx_hi ? r.head.x : hx_hi;
        up = r.body.y < up ? r.body.y : up;
        const int y = SCENE_CAT_TOP + r.body.y + r.head.y;
        top = y < top ? y : top;
    }
    /* Hào Hứng at half size: it leans and looks both ways, the highest hop is about 21 / 2 px, and
     * the ears stay under the status line (15 px tall). */
    CHECK(lean_lo == -3 && lean_hi == 3 && hx_lo < 0 && hx_hi > 0);
    CHECK(up >= -11 && up <= -7 && top > SCENE_STATUS_Y + 15);
    /* Between two beats it is in the air, on every beat its feet are down. */
    for (uint32_t beat = 0; beat < 52; ++beat) {
        CHECK(scene_pose(SCENE_READY, (beat * 60000u + 103) / 104).rig.body.y >= -1);
        CHECK(scene_pose(SCENE_READY, (beat * 60000u + 30000u) / 104).rig.body.y <= -5);
    }
}

/** @brief Begin is asleep: only head.y moves, sinking for 2 s and lifting for 1 s, a pixel at a time. */
static void test_nod(void)
{
    /* Top of the nod at its start, bottom at the end of the droop. */
    CHECK(scene_pose(SCENE_BEGIN, 0).rig.head.y == SCENE_NOD_UP);
    CHECK(scene_pose(SCENE_BEGIN, SCENE_NOD_DROOP_MS).rig.head.y == SCENE_NOD_DOWN);
    int prev = SCENE_NOD_UP;
    for (uint32_t t = 0; t < 3 * SCENE_NOD_PERIOD_MS; ++t) {
        show_rig_t r = scene_pose(SCENE_BEGIN, t).rig;
        CHECK(r.body.x == 0 && r.body.y == 0 && r.body.lean == 0 && r.head.x == 0 && r.head.lean == 0);
        CHECK(r.head.y >= SCENE_NOD_UP && r.head.y <= SCENE_NOD_DOWN);
        /* Never a jump, and one direction per part; the seam between nods may close the last pixel. */
        uint32_t f = t % SCENE_NOD_PERIOD_MS;
        int step = r.head.y - prev;
        CHECK(step >= -1 && step <= 1);
        CHECK(f == 0 || (f <= SCENE_NOD_DROOP_MS ? step >= 0 : step <= 0));
        prev = r.head.y;
    }
}

/** @brief Poses repeat every 30 s once the first z has landed, and the wrap keeps the exact beat phase. */
static void test_period(void)
{
    /* Past the first landing, so the stream is full and word_z holds still. */
    for (int s = SCENE_BEGIN; s <= SCENE_READY; ++s)
        for (uint32_t t = SCENE_Z_FLIGHT_MS; t < SCENE_Z_FLIGHT_MS + SCENE_IDLE_PERIOD_MS; ++t) {
            scene_pose_t a = scene_pose((scene_t)s, t);
            scene_pose_t b = scene_pose((scene_t)s, t + SCENE_IDLE_PERIOD_MS);
            scene_pose_t c = scene_pose((scene_t)s, t + 100000u * SCENE_IDLE_PERIOD_MS);
            CHECK(same_pose(&a, &b) && same_pose(&a, &c));
        }
    /* The modulo wrap equals the unwrapped beat grid, up to the 32-bit tick's end. */
    for (uint64_t t = 0; t <= UINT32_MAX; t += 999983u) {
        show_rig_t want = ref_rig(t), got = scene_pose(SCENE_READY, (uint32_t)t).rig;
        CHECK(memcmp(&want, &got, sizeof want) == 0);
    }
    /* 30 s is 13 bars of 4/4 at 104 BPM and 10 nods, exactly. */
    CHECK(SCENE_IDLE_PERIOD_MS * SCENE_IDLE_BPM == 13u * 4u * 60000u);
    CHECK(SCENE_IDLE_PERIOD_MS == 10u * SCENE_NOD_PERIOD_MS);
}

/** @brief The z stream: one launch a second, 2 or 3 in the air, each rising, growing, landing on the slot. */
static void test_z_stream(void)
{
    /* Take-off and exact landing of the k-th z, in its own index; the last k lands just before 2^32. */
    static const uint32_t ks[] = {0, 1, 2, 3, 29, 30, 4294964};
    for (unsigned i = 0; i < sizeof ks / sizeof ks[0]; ++i) {
        uint32_t t0 = ks[i] * SCENE_Z_PERIOD_MS, own = ks[i] % SCENE_Z_COUNT;
        scene_z_t lift = scene_pose(SCENE_BEGIN, t0).z[own];
        scene_z_t land = scene_pose(SCENE_BEGIN, t0 + SCENE_Z_FLIGHT_MS).z[own];
        CHECK(lift.on && lift.x == SCENE_Z_FROM_X && lift.y == SCENE_Z_FROM_Y && lift.zoom_q6 == 64);
        CHECK(land.on && land.x == SCENE_ZSLOT_X && land.y == SCENE_ZSLOT_Y && land.zoom_q6 == 192);
        CHECK(lift.slot == THEME_HOLLY && land.slot == THEME_HOLLY);
    }
    scene_pose_t prev = {0};
    for (uint32_t t = 0; t < SCENE_IDLE_PERIOD_MS; ++t) {
        scene_pose_t p = scene_pose(SCENE_BEGIN, t);
        uint32_t flying = 0;
        for (uint32_t i = 0; i < SCENE_Z_COUNT; ++i) {
            const scene_z_t *z = &p.z[i], *was = &prev.z[i];
            if (!z->on)
                continue;
            ++flying;
            /* Inside the screen at every size. */
            int w = (SCENE_GLYPH_W * z->zoom_q6 + 63) / 64, h = (SCENE_GLYPH_H * z->zoom_q6 + 63) / 64;
            CHECK(z->x >= 0 && z->y >= 0 && z->x + w <= SHOW_W && z->y + h <= SHOW_H);
            /* It only rises and grows, with no jump; its index rests between two flights. */
            if (was->on)
                CHECK(z->y <= was->y && was->y - z->y <= 2 && abs(z->x - was->x) <= 2 && z->zoom_q6 >= was->zoom_q6);
        }
        /* The stream fills up over the first two launches, then 2 or 3 are always in the air. */
        CHECK(flying == (t < 2000 ? t / 1000 + 1 : t % 1000 <= 500 ? 3u : 2u));
        prev = p;
    }
    /* Only Begin sleeps. */
    for (uint32_t t = 0; t < SCENE_IDLE_PERIOD_MS; t += 37)
        for (int s = SCENE_READY; s <= SCENE_DANCE; ++s) {
            scene_pose_t p = scene_pose((scene_t)s, t);
            CHECK(!p.z[0].on && !p.z[1].on && !p.z[2].on);
        }
}

/** @brief The wordmark's z: Begin from the first landing on, Ready always, Hole and Dance never. */
static void test_word_z(void)
{
    /* Begin flips it on when the first z lands and never off again within the tick. */
    for (uint32_t t = 0; t < SCENE_Z_FLIGHT_MS; ++t)
        CHECK(!scene_pose(SCENE_BEGIN, t).word_z);
    static const uint32_t on[] = {2500, 2501, 3000, 30000, 32499, UINT32_MAX};
    for (unsigned i = 0; i < sizeof on / sizeof on[0]; ++i)
        CHECK(scene_pose(SCENE_BEGIN, on[i]).word_z);
    /* The others do not depend on time. */
    static const show_rig_t rest = {{0, 0, 0}, {0, 0, 0}};
    for (uint32_t t = 0; t < 4000; t += 250) {
        CHECK(scene_pose(SCENE_READY, t).word_z);
        for (int s = SCENE_HOLE; s <= SCENE_DANCE; ++s) {
            scene_pose_t p = scene_pose((scene_t)s, t);
            CHECK(!p.word_z && memcmp(&p.rig, &rest, sizeof rest) == 0);
        }
    }
}

/** @brief The ring arc: min of time and fill, monotone in both, full only when both are full. */
static void test_ring(void)
{
    /* Full at the corners, empty at the start. */
    CHECK(scene_ring_q16(SCENE_HOLE_MIN_MS, 1000, 1000) == 65535);
    CHECK(scene_ring_q16(UINT32_MAX, UINT32_MAX, UINT32_MAX) == 65535);
    CHECK(scene_ring_q16(0, 1000, 1000) == 0 && scene_ring_q16(5000, 0, 1000) == 0);
    CHECK(scene_ring_q16(SCENE_HOLE_MIN_MS - 1, 1000, 1000) < 65535);
    CHECK(scene_ring_q16(SCENE_HOLE_MIN_MS, 999, 1000) < 65535);
    /* The slower term wins: half the time, a quarter of the buffer. */
    CHECK(scene_ring_q16(1500, 250, 1000) == 16384);
    CHECK(scene_ring_q16(750, 1000, 1000) == 16384);
    /* A large buffer does not overflow; cap 0 counts as full. */
    CHECK(scene_ring_q16(5000, 3000000, 4000000) == 49152);
    CHECK(scene_ring_q16(1500, 0, 0) == 32768);
    /* Monotone in time, and in the buffer. */
    uint16_t prev = 0;
    for (uint32_t t = 0; t <= SCENE_HOLE_MIN_MS + 100; ++t) {
        uint16_t v = scene_ring_q16(t, 1000, 1000);
        CHECK(v >= prev);
        prev = v;
    }
    prev = 0;
    for (uint32_t b = 0; b <= 1100; ++b) {
        uint16_t v = scene_ring_q16(SCENE_HOLE_MIN_MS, b, 1000);
        CHECK(v >= prev);
        prev = v;
    }
}

/* ---- Sketch raster for the strips (eyes only) ---- */

/* A lowercase z in a 7 x 12 cell, one byte per row, MSB = left column. */
static const uint8_t Z_GLYPH[SCENE_GLYPH_H] = {0, 0, 0, 0, 0xFC, 0x0C, 0x18, 0x30, 0x60, 0xC0, 0xFC, 0};

/** @brief Fills a rectangle with one Palette index, clipped to the screen. */
static void fill(show_fb_t fb, int x, int y, int w, int h, uint8_t ink)
{
    /* Clip, then fill row by row. */
    for (int r = y < 0 ? 0 : y; r < y + h && r < SHOW_H; ++r)
        for (int c = x < 0 ? 0 : x; c < x + w && c < SHOW_W; ++c)
            fb[r][c] = ink;
}

/** @brief Fills the ellipse with centre (cx, cy) and half-axes (rx, ry). */
static void ellipse(show_fb_t fb, int cx, int cy, int rx, int ry, uint8_t ink)
{
    /* Per row, the widest dx with (dx/rx)^2 + (dy/ry)^2 <= 1. */
    for (int dy = -ry; dy <= ry; ++dy) {
        int dx = rx;
        while (dx > 0 && (long)dx * dx * ry * ry + (long)dy * dy * rx * rx > (long)rx * rx * ry * ry)
            --dx;
        fill(fb, cx - dx, cy + dy, 2 * dx + 1, 1, ink);
    }
}

/** @brief Draws one art layer at the idle zoom, top-left at (x, y); '.' is transparent. */
static void layer(show_fb_t fb, const char (*rows)[ART_W + 1], int count, int x, int y)
{
    /* One 2 x 2 block per opaque art pixel; a hex digit is a cat tone. */
    for (int r = 0; r < count; ++r)
        for (int c = 0; c < ART_W; ++c) {
            char ch = rows[r][c];
            if (ch != '.')
                fill(fb, x + c * SCENE_IDLE_ZOOM, y + r * SCENE_IDLE_ZOOM, SCENE_IDLE_ZOOM, SCENE_IDLE_ZOOM,
                     (uint8_t)(SHOW_ART_BASE + (ch <= '9' ? ch - '0' : ch - 'a' + 10)));
        }
}

/** @brief Draws the z glyph scaled by zoom_q6 / 64 (nearest neighbour), top-left at (x, y). */
static void glyph_z(show_fb_t fb, int x, int y, int zoom_q6)
{
    /* Walk the destination box and sample the source bit under each pixel. */
    int w = SCENE_GLYPH_W * zoom_q6 / 64, h = SCENE_GLYPH_H * zoom_q6 / 64;
    for (int dy = 0; dy < h; ++dy)
        for (int dx = 0; dx < w; ++dx)
            if (Z_GLYPH[dy * 64 / zoom_q6] & (0x80u >> (dx * 64 / zoom_q6)))
                fill(fb, x + dx, y + dy, 1, 1, THEME_HOLLY);
}

/** @brief Draws one idle frame of scene s at pose p, the way the Board's rigid images place it. */
static void draw_idle(show_fb_t fb, scene_t s, const scene_pose_t *p)
{
    /* Ground, full-width footer band. */
    fill(fb, 0, 0, SHOW_W, SHOW_H, THEME_ESPRESSO);
    fill(fb, 0, SHOW_H - 34, SHOW_W, 34, THEME_MOCHA);
    /* Both images slide by half the lean; the shadow shrinks as the body rises. */
    const show_rig_t *r = &p->rig;
    int half = r->body.lean / 2, h = r->body.y < 0 ? -r->body.y : 0;
    int bx = SCENE_CAT_X + r->body.x + half, by = SCENE_CAT_TOP + ART_BODY_Y * SCENE_IDLE_ZOOM + r->body.y;
    int rx = SCENE_SHADOW_RX - h / 2 > 1 ? SCENE_SHADOW_RX - h / 2 : 1;
    int ry = SCENE_SHADOW_RY - h / 8 > 1 ? SCENE_SHADOW_RY - h / 8 : 1;
    ellipse(fb, SCENE_CAT_X + ART_W * SCENE_IDLE_ZOOM / 2 + r->body.x + half, SCENE_CAT_FEET, rx, ry, THEME_INK);
    layer(fb, ART_BODY_BACK, ART_BODY_H, bx, by);
    layer(fb, s == SCENE_BEGIN ? ART_HEAD_BACK : ART_HEAD, ART_HEAD_H, bx + r->head.x,
          SCENE_CAT_TOP + r->body.y + r->head.y);
    /* Wordmark: eight letter cells to the left of the z slot, then its z, then the flying ones. */
    for (int i = 1; i <= 8; ++i) {
        int x = SCENE_ZSLOT_X - i * SCENE_ZSLOT_W;
        fill(fb, x + 2, SCENE_ZSLOT_Y + 12, SCENE_ZSLOT_W - 4, 1, THEME_ASH);
        fill(fb, x + 2, SCENE_ZSLOT_Y + 32, SCENE_ZSLOT_W - 4, 1, THEME_ASH);
    }
    if (p->word_z)
        glyph_z(fb, SCENE_ZSLOT_X, SCENE_ZSLOT_Y, 192);
    for (int i = 0; i < SCENE_Z_COUNT; ++i)
        if (p->z[i].on)
            glyph_z(fb, p->z[i].x, p->z[i].y, p->z[i].zoom_q6);
}

/** @brief Writes n frames of scene s, every step_ms from 0, as an ARGB8888 strip. */
static void dump_scene(const char *path, scene_t s, int n, uint32_t step_ms)
{
    static show_fb_t fb;
    static uint32_t row[SHOW_W];
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        ++failures;
        return;
    }
    for (int i = 0; i < n; ++i) {
        scene_pose_t p = scene_pose(s, (uint32_t)i * step_ms);
        draw_idle(fb, s, &p);
        /* Expand Palette indices to little-endian ARGB8888 (bytes B, G, R, A). */
        for (int y = 0; y < SHOW_H; ++y) {
            for (int x = 0; x < SHOW_W; ++x)
                row[x] = 0xFF000000u | show_palette[fb[y][x]];
            fwrite(row, sizeof row, 1, f);
        }
    }
    fclose(f);
    printf("%s: %d frames\n", path, n);
}

/** @brief The Outro: at rest until the turn, then Begin's sleep on the Dance's bigger cat, and no title. */
static void test_outro(void)
{
    /* Before the turn nothing moves, as in the Hole. */
    const scene_pose_t rest = scene_pose(SCENE_HOLE, 0);
    int top = 0, bottom = 0;
    for (uint32_t t = 0; t <= SCENE_OUTRO_MS; ++t) {
        const scene_pose_t p = scene_pose(SCENE_OUTRO, t);
        CHECK(!p.word_z);
        if (t < SCENE_OUTRO_TURN_MS) {
            CHECK(same_pose(&p, &rest));
            continue;
        }
        /* From the turn on it is Begin at the same moment of its sleep, 3/2 as large. */
        const scene_pose_t b = scene_pose(SCENE_BEGIN, t - SCENE_OUTRO_TURN_MS);
        CHECK(p.rig.head.y == b.rig.head.y * 3 / 2);
        CHECK(p.rig.head.x == 0 && p.rig.body.x == 0 && p.rig.body.y == 0 && p.rig.body.lean == 0);
        for (int i = 0; i < SCENE_Z_COUNT; ++i) {
            CHECK(p.z[i].on == b.z[i].on);
            CHECK(!p.z[i].on || (p.z[i].x == b.z[i].x && p.z[i].y == b.z[i].y + SCENE_OUTRO_Z_DY));
        }
        top = p.rig.head.y < top ? p.rig.head.y : top;
        bottom = p.rig.head.y > bottom ? p.rig.head.y : bottom;
    }
    CHECK(top == -3 && bottom == 6);
    /* The z's lift is the way from the small cat's head to the big cat's. */
    int16_t bx, by, hx, hy;
    show_place(&rest.rig, &bx, &by, &hx, &hy);
    CHECK(hy - SCENE_CAT_TOP == SCENE_OUTRO_Z_DY);
}

/** @brief The Outro's ring starts empty after the spiral, only grows, and is full before Ready. */
static void test_outro_ring(void)
{
    uint16_t prev = 0;
    for (uint32_t t = 0; t <= SCENE_OUTRO_MS; ++t) {
        const uint16_t arc = scene_outro_ring_q16(t);
        CHECK(arc >= prev);
        CHECK((arc == 0) == (t <= SCENE_OUTRO_SLEEP_MS + SCENE_SPIRAL_MS));
        CHECK((arc == 65535u) == (t >= SCENE_OUTRO_MS - SCENE_OUTRO_FULL_MS));
        prev = arc;
    }
    CHECK(scene_outro_ring_q16(UINT32_MAX) == 65535u);
}

/** @brief The Outro's footer box stands until the turn, only sinks, and is gone well before the spiral. */
static void test_outro_sunk(void)
{
    uint16_t prev = 0;
    for (uint32_t t = 0; t <= SCENE_OUTRO_MS; ++t) {
        const uint16_t sunk = scene_outro_sunk_q8(t);
        CHECK(sunk >= prev);
        CHECK(t > SCENE_OUTRO_TURN_MS || sunk == 0);
        CHECK((sunk == 256u) == (t >= SCENE_OUTRO_TURN_MS + SCENE_OUTRO_SINK_MS));
        prev = sunk;
    }
    CHECK(scene_outro_sunk_q8(SCENE_OUTRO_TURN_MS + SCENE_OUTRO_SINK_MS / 2) == 128u);
    CHECK(scene_outro_sunk_q8(UINT32_MAX) == 256u);
    CHECK(SCENE_OUTRO_TURN_MS + SCENE_OUTRO_SINK_MS < SCENE_OUTRO_SLEEP_MS);
}

int main(int argc, char **argv)
{
    test_warmup();
    test_nod();
    test_period();
    test_z_stream();
    test_word_z();
    test_ring();
    test_outro();
    test_outro_ring();
    test_outro_sunk();
    /* Dumps are for eyes, not checks: Begin filling its stream, then a full nod; one Ready bar. */
    if (argc > 1) {
        char path[256];
        snprintf(path, sizeof path, "%s_begin.bin", argv[1]);
        dump_scene(path, SCENE_BEGIN, 60, 100);
        snprintf(path, sizeof path, "%s_ready.bin", argv[1]);
        dump_scene(path, SCENE_READY, 30, 77);
    }
    if (failures)
        printf("%d check(s) failed\n", failures);
    else
        printf("all scene checks passed\n");
    return failures != 0;
}
