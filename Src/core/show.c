#include "show.h"

#include <stddef.h> /* NULL: newlib's stdint.h does not bring it in */

#include "../art/damdam.h"
#include "input.h" /* STALL_DONE */

/* Roles on screen, as aliases of Theme slots (CONTEXT.md "Theme"). */
enum {
    BG = THEME_ESPRESSO,
    FLOOR = THEME_MOCHA,
    SHADOW = THEME_INK,
    DOT_ON = THEME_SNOW,
    DOT_OFF = THEME_STONE,
    DOT_DOWN = THEME_HOLLY,
    SEG_ON = THEME_SAND,
    SEG_OFF = THEME_ASH,
};

/* Slots 0..7 are the Theme by rank; the App's style.css mirrors them. 8..15 are the fade ramps. */
const uint32_t show_palette[SHOW_PALETTE_SIZE] = {
    [THEME_ESPRESSO] = 0x2A201B, [THEME_MOCHA] = 0x3D312A, [THEME_SNOW] = 0xFBF8F1,
    [THEME_SAND] = 0xC9B9A3,     [THEME_STONE] = 0x907E6D, [THEME_ASH] = 0x6D5D4F,
    [THEME_INK] = 0x0F0B09,      [THEME_HOLLY] = 0xFF6B6B,
    [SHOW_FADE_SNOW] = 0xD1CDC6, 0xA7A29B, 0x7E7671, 0x544B46,
    [SHOW_FADE_HOLLY] = 0xD45C5B, 0xAA4D4B, 0x7F3E3B, 0x552F2B,
    [SHOW_ART_BASE] = ART_PALETTE_LIST,
};
_Static_assert(THEME_COUNT <= SHOW_FADE_SNOW, "Theme overflows into the fade ramps");
_Static_assert(SHOW_FADE_SNOW + SHOW_FADE_STEPS <= SHOW_FADE_HOLLY, "fade ramps overlap");
_Static_assert(SHOW_FADE_HOLLY + SHOW_FADE_STEPS <= SHOW_ART_BASE, "fade ramps overflow the UI slots");
_Static_assert(SHOW_ART_BASE + ART_COLORS <= SHOW_PALETTE_SIZE, "cat tones overflow the Palette");

/* Screen layout: a compact footer (half the screen wide, 34 px tall) sits at the bottom
 * centre and holds the bar dots and Flip segments; the 64x72 art at 2.7x (172x194) stands on
 * the ground line above it, with its shadow on that line. */
#define FOOT_W (SHOW_W / 2)
#define FOOT_H 34
#define FOOT_X ((SHOW_W - FOOT_W) / 2)
#define FOOT_Y (SHOW_H - FOOT_H)
#define GROUND_Y (FOOT_Y - 27) /* feet bottom at rest, the shadow on it: the cat's height (user, 30-12-2026) */
#define SHADOW_RX 47 /* shadow half-width at rest, px: about the body's base, tuned by eye */
#define SHADOW_RY 5  /* shadow half-height at rest, px */
#define DOTS_Y (FOOT_Y + 12)
#define DOT_R 4
#define DOT_PITCH 20       /* px between bar dots, up to 5 beats */
#define DOT_PITCH_LONG 16  /* for 6 and 7 beats, so that they fit the footer */
#define SEG_Y (FOOT_Y + 24)
#define SEG_H 4
#define SEG_W_TOTAL 100
#define SEG_GAP 2
#define SEG_MAX 20
#define GLOW_BAND 2     /* rows per brightness step of the glow line */
#define GLOW_STEP 48    /* glow units per brightness step */
#define GLOW_END 3      /* steps dimmer at the glow's two ends: still visible, so its length reads as the box's */
#define NOTE_RISE 28    /* px a note climbs per beat */
#define NOTE_HOP 14     /* px of the hop on top of the climb, over its first beat */
#define NOTE_SWING 2    /* px it swings left and right, once per beat */
_Static_assert(SHOW_GLOW_Y + SHOW_GLOW_H == FOOT_Y, "the glow ends on the footer");
_Static_assert(SHOW_GLOW_X == FOOT_X && SHOW_GLOW_W == FOOT_W, "the glow is as long as the footer");
_Static_assert(SHOW_GLOW_H == GLOW_BAND * (SHOW_FADE_STEPS + 1), "one band per brightness step");
#define HEAD_GAP 2   /* px that stay free between the head and either side of the screen */
#define HEAD_FIRST 9 /* the head art's leftmost column; column 54, its mirror image, is the last */
#define HEAD_LAST (ART_HEAD_H - 1) /* the head's ruff row; the head hangs on the body here */

/* ------------------------------------------------------------------ choreography */

#define METER_MIN 2 /* Meters with a Dance of their own */
#define METER_MAX 7

/** One pose of a Dance, reached on its beat, in pixels at SHOW_ZOOM. */
typedef struct {
    int8_t body_x, body_y, lean, head_x, head_y;
    int8_t hop; /* height of the jump that leaves this Node and lands on the next beat */
} node_t;

/* The Nodes of one bar, by Meter (docs/scenes.md "Dance path"): change a number there and here. */
static const node_t NODES[METER_MAX + 1][METER_MAX] = {
    /* body x, body y, lean, head x, head y, hop */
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

/* sin(pi/2 * i/64) in Q14, i = 0..64: one quarter wave. */
static const int16_t SINQ[65] = {
    0,     402,   804,   1205,  1606,  2006,  2404,  2801,  3196,  3590,  3981,  4370,  4756,
    5139,  5520,  5897,  6270,  6639,  7005,  7366,  7723,  8076,  8423,  8765,  9102,  9434,
    9760,  10080, 10394, 10702, 11003, 11297, 11585, 11866, 12140, 12406, 12665, 12916, 13160,
    13395, 13623, 13842, 14053, 14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426, 15557,
    15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379, 16384,
};

/** @brief sin(2 pi turn) in Q14 for turn in Q16 of a cycle, 256 steps per cycle. */
static int32_t isin(uint32_t turn)
{
    /* Fold the quarter wave into the four quadrants. */
    uint32_t i = (turn >> 8) & 0xFFu, q = i >> 6, k = i & 63u;
    int32_t v = (q & 1u) ? SINQ[64 - k] : SINQ[k];
    return (q & 2u) ? -v : v;
}

/* Largest head-minus-body offset the art allows with no gap at the ruff, in pixels at SHOW_ZOOM. */
const int16_t show_slack_x = ART_SLACK_X * SHOW_ZOOM;
const int16_t show_slack_up = ART_SLACK_Y * SHOW_ZOOM;
const int16_t show_slack_down = ART_SLACK_DOWN * SHOW_ZOOM;

/** @brief Clamps v into [lo, hi]. */
static int16_t clamp16(int32_t v, int32_t lo, int32_t hi)
{
    return (int16_t)(v < lo ? lo : v > hi ? hi : v);
}

/** @brief n / d to the nearest integer, halves away from zero, so -n gives exactly minus the result. */
static int round_div(int64_t n, int64_t d)
{
    return (int)((n < 0 ? n - d / 2 : n + d / 2) / d);
}

/** @brief The Meter if it has a Dance of its own, else 0: unknown. */
static uint8_t known_meter(uint8_t meter)
{
    return meter >= METER_MIN && meter <= METER_MAX ? meter : 0;
}

/** @brief How many Nodes the Dance of a known Meter (or 0) has: one per beat, or the two an unknown Meter takes in turn. */
static uint32_t node_count(uint8_t meter)
{
    return meter ? meter : 2u;
}

/** @brief The Node this beat dances to: its place in the bar, or without a Meter the parity of its count. */
static uint32_t node_of(const beat_pos_t *p, uint8_t meter)
{
    return meter ? p->bar_beat % meter : (uint32_t)p->count & 1u;
}

/**
 * @brief One coordinate on the way from Node value b to c, t / 1024 of the beat later.
 *
 * a and d are the Nodes before and after them. This is the cubic Bezier curve from b to c with
 * the inner control points b + (c - a) / 6 and c - (d - b) / 6, so it meets the next beat's curve
 * with no corner. `hop` lifts it by the parabola 4 * hop * t * (1 - t), which is 0 on both beats.
 */
static int32_t curve(int64_t a, int64_t b, int64_t c, int64_t d, int64_t hop, int64_t t)
{
    /* One numerator over 2^31 and one rounding. Below 2^53, so JavaScript numbers agree. */
    const int64_t n = 2 * b * (1 << 30) + (c - a) * t * (1 << 20) + (2 * a - 5 * b + 4 * c - d) * t * t * (1 << 10) +
                      (3 * b - a - 3 * c + d) * t * t * t - 4 * hop * t * (1024 - t) * (1 << 11);
    return round_div(n, (int64_t)1 << 31);
}

/** @brief Rig pose at one Flip, sampled at Beat phase j/k; NULL gives the rest pose (see show.h). */
show_rig_t show_rig(const beat_pos_t *p, uint8_t meter)
{
    show_rig_t r = {0};
    /* Outside the Beat map the cat stands still. */
    if (!p)
        return r;
    /* The Nodes around this beat, in the closed bar. Without a Meter two Nodes take turns. */
    meter = known_meter(meter);
    const uint32_t m = node_count(meter), b = node_of(p, meter);
    const node_t *n = NODES[meter];
    const node_t *n0 = &n[(b + m - 1) % m], *n1 = &n[b], *n2 = &n[(b + 1) % m], *n3 = &n[(b + 2) % m];
    /* Sample at the Flip's own phase j/k, so every target draws the same frame. */
    const uint32_t phi = p->flips ? (uint32_t)(((uint64_t)p->flip << 16) / p->flips) : 0;
    const int64_t t = phi >> 6;
    r.body.x = (int16_t)curve(n0->body_x, n1->body_x, n2->body_x, n3->body_x, 0, t);
    r.body.y = (int16_t)curve(n0->body_y, n1->body_y, n2->body_y, n3->body_y, n1->hop, t);
    r.body.lean = (int16_t)curve(n0->lean, n1->lean, n2->lean, n3->lean, 0, t);
    /* The curve may swing a little past a Node; the head stays inside the art's slack. */
    r.head.x = clamp16(curve(n0->head_x, n1->head_x, n2->head_x, n3->head_x, 0, t), -show_slack_x, show_slack_x);
    r.head.y = clamp16(curve(n0->head_y, n1->head_y, n2->head_y, n3->head_y, 0, t), -show_slack_up, show_slack_down);
    return r;
}

/* ------------------------------------------------------------------ on the screen */

/** @brief Screen x where canvas column col of the cat begins at rest; columns 32 +- k mirror. */
static int cat_x(int col)
{
    return SHOW_W / 2 + round_div((col - ART_W / 2) * SHOW_CAT_NUM, SHOW_CAT_DEN);
}

/** @brief Screen y where canvas row `row` of the cat begins at rest; the feet end on the ground line. */
static int cat_y(int row)
{
    return GROUND_Y + round_div((row - ART_H) * SHOW_CAT_NUM, SHOW_CAT_DEN);
}

/** @brief A rig in screen pixels of the drawn cat, from pixels at SHOW_ZOOM. */
static show_rig_t on_screen(const show_rig_t *rig)
{
    /* The body rounds to the nearest pixel; the head's own offset is cut towards 0, so the
     * art's slack at the neck is never used up by rounding. */
    const int32_t num = SHOW_CAT_NUM, den = SHOW_CAT_DEN * SHOW_ZOOM;
    show_rig_t r = {0};
    r.body.x = (int16_t)round_div(rig->body.x * num, den);
    r.body.y = (int16_t)round_div(rig->body.y * num, den);
    r.body.lean = (int16_t)round_div(rig->body.lean * num, den);
    r.head.x = (int16_t)(rig->head.x * num / den);
    r.head.y = (int16_t)(rig->head.y * num / den);
    return r;
}

/** @brief Screen top-left of the body and head layer images for a pose, lean/2 folded in (see show.h). */
void show_place(const show_rig_t *rig, int16_t *body_x, int16_t *body_y, int16_t *head_x,
                int16_t *head_y)
{
    /* Rigid images cannot shear, so both slide by half the lean: the body's mean shift. */
    const show_rig_t r = on_screen(rig);
    const int x = cat_x(0) + r.body.x + r.body.lean / 2;
    /* The body image starts ART_BODY_Y canvas rows down; the head image at the canvas top,
     * moved with the body and then by its own offset. */
    *body_x = (int16_t)x;
    *body_y = (int16_t)(cat_y(ART_BODY_Y) + r.body.y);
    *head_x = (int16_t)(x + r.head.x);
    *head_y = (int16_t)(cat_y(0) + r.body.y + r.head.y);
}

/** @brief Shadow ellipse for a pose: centre on the ground under the feet, shrinking as the cat rises (see show.h). */
void show_shadow(const show_rig_t *rig, int16_t *cx, int16_t *cy, int16_t *rx, int16_t *ry)
{
    /* Height above the ground; a dip (body.y > 0) keeps the full shadow. */
    const show_rig_t r = on_screen(rig);
    int h = r.body.y < 0 ? -r.body.y : 0;
    /* Centre under the body as the rigid images place it, on the fixed ground line. */
    *cx = (int16_t)(SHOW_W / 2 + r.body.x + r.body.lean / 2);
    *cy = (int16_t)GROUND_Y;
    /* The higher the hop, the smaller the shadow, never below one pixel. */
    *rx = (int16_t)(SHADOW_RX - h / 2 > 1 ? SHADOW_RX - h / 2 : 1);
    *ry = (int16_t)(SHADOW_RY - h / 8 > 1 ? SHADOW_RY - h / 8 : 1);
}

/* ------------------------------------------------------------------ glow and notes */

/* An eighth note, and the beamed pair a Downbeat sends up. */
const uint8_t show_note_art[2][SHOW_NOTE_H] = {
    {0x0C, 0x0E, 0x0B, 0x09, 0x09, 0x0A, 0x08, 0x78, 0xF8, 0xF8, 0x70},
    {0x3F, 0x3F, 0x21, 0x21, 0x21, 0x21, 0x21, 0xE7, 0xE7, 0xC6, 0x00},
};

/* Left-side flights in screen px: from the glow's end out beside the cat. Right ones mirror them. */
static const struct { int16_t from, to; } NOTE_PATH[2] = {{SHOW_GLOW_X, 8}, {SHOW_GLOW_X + 10, 26}};

/** @brief Slot of a colour after `step` fade steps: 0 = full, 1..SHOW_FADE_STEPS = its ramp. */
static int faded(int full, int ramp, int step)
{
    return step == 0 ? full : ramp + step - 1;
}

/** @brief Glow line: brightest on the footer's edge at the centre, fading upward and outward (see show.h). */
int show_glow(int x, int y)
{
    /* Outside its rows, or past the ends of the box, there is no glow. */
    if (y < SHOW_GLOW_Y || y >= SHOW_GLOW_Y + SHOW_GLOW_H || x < SHOW_GLOW_X || x >= SHOW_GLOW_X + SHOW_GLOW_W)
        return -1;
    /* One step dimmer per band upward; sideways it falls off as a parabola, so each step's
     * edge is a flat dome instead of a staircase. */
    int side = x < SHOW_W / 2 ? SHOW_W / 2 - 1 - x : x - SHOW_W / 2;
    int up = SHOW_GLOW_Y + SHOW_GLOW_H - 1 - y;
    const int end = SHOW_GLOW_W / 2 - 1; /* side at the outermost column */
    int step = (up * GLOW_STEP / GLOW_BAND + side * side * GLOW_END * GLOW_STEP / (end * end)) / GLOW_STEP;
    return step > SHOW_FADE_STEPS ? -1 : faded(THEME_HOLLY, SHOW_FADE_HOLLY, step);
}

/** @brief Notes in the air at p, one launched per beat (see show.h). */
void show_notes(const beat_pos_t *p, uint8_t meter, show_note_t out[SHOW_NOTES])
{
    /* Nothing flies until a launch below says so. */
    for (int i = 0; i < SHOW_NOTES; ++i)
        out[i] = (show_note_t){0, SHOW_GLOW_Y, 0, THEME_SNOW, false};
    if (p == NULL)
        return;
    meter = known_meter(meter);
    const int32_t phi = p->flips ? (int32_t)(((uint64_t)p->flip << 16) / p->flips) : 0;
    const int32_t life = SHOW_NOTES << 16, fade_from = life / 2;
    for (uint32_t back = 0; back < SHOW_NOTES && back <= p->beat; ++back) {
        /* The note launched `back` beats ago, on beat b; its age is in Q16 beats. */
        const uint32_t b = p->beat - back;
        const int32_t age = (int32_t)(back << 16) + phi;
        show_note_t *n = &out[b % SHOW_NOTES];
        /* A steady climb, plus one hop over the first beat. */
        int32_t rise = NOTE_RISE * age >> 16;
        if (age < 1 << 16)
            rise += NOTE_HOP * isin((uint32_t)age >> 1) >> 14;
        n->y = (int16_t)(SHOW_GLOW_Y - rise);
        /* Beats alternate left and right, outer and inner path. The note leaps outward, then
         * slows: 1 - (1 - age / life)^2, in Q14 after the shift. Swing and travel are summed
         * and rounded once, so they never step together. */
        const int32_t left = 256 - age / (life / 256), gone = (65536 - left * left) >> 2;
        const int32_t from = NOTE_PATH[b >> 1 & 1u].from, to = NOTE_PATH[b >> 1 & 1u].to;
        const int32_t x = from + (NOTE_SWING * isin((uint32_t)age & 0xFFFFu) + (to - from) * gone) / (1 << 14);
        n->x = (int16_t)((b & 1u) ? SHOW_W - SHOW_NOTE_W * SHOW_NOTE_ZOOM - x : x);
        /* A Downbeat sends a beamed pair in Holly; every other beat an eighth note in Snow. */
        const bool down = meter && (p->bar_beat + SHOW_NOTES * meter - back) % meter == 0;
        n->glyph = down;
        /* Full colour for half its life, then one ramp step at a time. */
        const int step = age < fade_from ? 0 : 1 + (int)((int64_t)(age - fade_from) * SHOW_FADE_STEPS / (life - fade_from));
        n->slot = (uint8_t)(down ? faded(THEME_HOLLY, SHOW_FADE_HOLLY, step) : faded(THEME_SNOW, SHOW_FADE_SNOW, step));
        n->on = true;
    }
}

/* --------------------------------------------------------------------- drawing */

/** @brief Fills a clipped rectangle with one Palette index. */
static void fill_rect(show_fb_t fb, int x, int y, int w, int h, uint8_t ink)
{
    /* Clip to the screen, then fill row by row. */
    for (int r = y < 0 ? 0 : y; r < y + h && r < SHOW_H; ++r)
        for (int c = x < 0 ? 0 : x; c < x + w && c < SHOW_W; ++c)
            fb[r][c] = ink;
}

/** @brief Fills a clipped disc with one Palette index. */
static void disc(show_fb_t fb, int cx, int cy, int radius, uint8_t ink)
{
    /* Plot every point inside the circle. */
    for (int dy = -radius; dy <= radius; ++dy)
        for (int dx = -radius; dx <= radius; ++dx)
            if (dx * dx + dy * dy <= radius * radius)
                fill_rect(fb, cx + dx, cy + dy, 1, 1, ink);
}

/** @brief Fills a clipped axis-aligned ellipse with one Palette index, one row span at a time. */
static void ellipse(show_fb_t fb, int cx, int cy, int rx, int ry, uint8_t ink)
{
    /* Test pixel centres against half-axes grown by half a pixel, in doubled integers, so
     * the top and bottom rows are flat caps rather than single-pixel spikes. */
    const int32_t ax = 2 * rx + 1, ay = 2 * ry + 1, lim = ax * ax * ay * ay;
    for (int dy = -ry; dy <= ry; ++dy) {
        int w = 0;
        while (w < rx && (int32_t)(2 * w + 2) * (2 * w + 2) * ay * ay + (int32_t)(4 * dy * dy) * ax * ax <= lim)
            ++w;
        fill_rect(fb, cx - w, cy + dy, 2 * w + 1, 1, ink);
    }
}

/** @brief Palette index of art char ch, or -1 for a transparent pixel. */
static int tone_of(char ch)
{
    /* Hex digit to tone, '.' to transparent. */
    if (ch == '.')
        return -1;
    return SHOW_ART_BASE + (ch <= '9' ? ch - '0' : ch - 'a' + 10);
}

/** @brief Draws canvas row r of one art layer, dx and dy screen pixels from its rest place. */
static void draw_art_row(show_fb_t fb, const char *row, int r, int dx, int dy)
{
    /* One block per opaque pixel, 2 or 3 px a side; '.' leaves what is behind it. */
    const int y = cat_y(r), h = cat_y(r + 1) - y;
    for (int c = 0; c < ART_W; ++c) {
        int t = tone_of(row[c]);
        if (t >= 0)
            fill_rect(fb, cat_x(c) + dx, y + dy, cat_x(c + 1) - cat_x(c), h, (uint8_t)t);
    }
}

/** @brief Shift of a row `dist` rows from the pivot when the farthest row (`span`) shifts by lean. */
static int lean_at(int lean, int dist, int span)
{
    return span ? lean * dist / span : 0;
}

/**
 * @brief Draws the rig as two overlapping layers: the body first, sheared about the feet,
 *        then the head as one block hung on the body's ruff row plus its own offset.
 * @param px the pose in screen pixels (on_screen)
 * @param body the body art to draw: the front or the back
 * @param head the head art to draw: the calm, the startled or the sulking face, or the back
 */
static void draw_cat(show_fb_t fb, const show_rig_t *px, const char (*body)[ART_W + 1], const char (*head)[ART_W + 1])
{
    /* Unlike the rigid images of show_place, the raster shears row by row, so the feet stay. */
    const int span = ART_H - 1 - HEAD_LAST;
    /* Body rows below the ruff shear about the feet; rows behind the head move with the ruff. */
    for (int r = 0; r < ART_BODY_H; ++r) {
        int row = ART_BODY_Y + r, dist = ART_H - 1 - (row < HEAD_LAST ? HEAD_LAST : row);
        draw_art_row(fb, body[r], row, px->body.x + lean_at(px->body.lean, dist, span), px->body.y);
    }
    /* Head on top, carried by the ruff row's full lean. */
    for (int r = 0; r < ART_HEAD_H; ++r)
        draw_art_row(fb, head[r], r, px->body.x + px->body.lean + px->head.x, px->body.y + px->head.y);
}

/** @brief Draws the glow line above the footer. */
static void draw_glow(show_fb_t fb)
{
    /* Every pixel of the band asks show_glow for its slot. */
    for (int y = SHOW_GLOW_Y; y < SHOW_GLOW_Y + SHOW_GLOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x) {
            int slot = show_glow(x, y);
            if (slot >= 0)
                fb[y][x] = (uint8_t)slot;
        }
}

/** @brief Draws the notes in the air, cut off where they are still inside the glow. */
static void draw_notes(show_fb_t fb, const show_note_t notes[SHOW_NOTES])
{
    /* One SHOW_NOTE_ZOOM block per set bit, only above the glow's top row. */
    for (int i = 0; i < SHOW_NOTES; ++i)
        for (int r = 0; notes[i].on && r < SHOW_NOTE_H * SHOW_NOTE_ZOOM && notes[i].y + r < SHOW_GLOW_Y; ++r)
            for (int c = 0; c < SHOW_NOTE_W; ++c)
                if (show_note_art[notes[i].glyph][r / SHOW_NOTE_ZOOM] & (0x80u >> c))
                    fill_rect(fb, notes[i].x + c * SHOW_NOTE_ZOOM, notes[i].y + r, SHOW_NOTE_ZOOM, 1, notes[i].slot);
}

/**
 * @brief Draws one dot per Node of the Dance (meter is known or 0); the lit dot is lit's Node, red
 *        only on a known Downbeat. The dots stand down px below their usual row.
 */
static void draw_bar(show_fb_t fb, int lit, uint8_t meter, int down)
{
    /* Dots centred in the footer; a long bar draws them closer together. */
    const int n = (int)node_count(meter), pitch = n > 5 ? DOT_PITCH_LONG : DOT_PITCH;
    for (int b = 0; b < n; ++b) {
        int cx = SHOW_W / 2 + (2 * b - (n - 1)) * pitch / 2;
        disc(fb, cx, DOTS_Y + down, DOT_R, b != lit ? DOT_OFF : b == 0 && meter ? DOT_DOWN : DOT_ON);
    }
}

/** @brief Draws k segments, one per Flip of this beat; segments 0..j are lit. */
static void draw_flips(show_fb_t fb, uint32_t j, uint32_t k)
{
    /* Nothing to show outside the Beat map. */
    if (k == 0)
        return;
    /* Split the bar width into at most SEG_MAX equal segments. */
    int n = k < SEG_MAX ? (int)k : SEG_MAX;
    int w = (SEG_W_TOTAL - (n - 1) * SEG_GAP) / n;
    int x0 = (SHOW_W - (n * w + (n - 1) * SEG_GAP)) / 2;
    for (int s = 0; s < n; ++s)
        fill_rect(fb, x0 + s * (w + SEG_GAP), SEG_Y, w, SEG_H, (uint32_t)s <= j ? SEG_ON : SEG_OFF);
}

/** @brief Brings a stalled cat down: feet to the ground, head to its lowest slack, at stall / 255 of the way. */
static void fall_rig(show_rig_t *rig, uint8_t stall)
{
    /* Falling speeds up evenly, so the way covered grows with the square of the time. */
    const int32_t way = stall * stall, all = STALL_DONE * STALL_DONE;
    rig->head.y = (int16_t)(rig->head.y + (show_slack_down - rig->head.y) * way / all);
    /* A cat that stands, or dips below the ground line, keeps its height. */
    if (rig->body.y < 0)
        rig->body.y = (int16_t)(rig->body.y - rig->body.y * way / all);
}

/* ------------------------------------------------------------------ the LED sign (user, 30-12-2026) */

#define SIGN_X SHOW_GLOW_X          /* as wide as the footer box */
#define SIGN_W SHOW_GLOW_W
#define SIGN_Y 6                    /* the case hangs on two cables from the top edge */
#define SIGN_H 29                   /* 2 px of rim, 2 px of black, 21 px of LEDs, 2 and 2 again */
#define SIGN_CABLE_L (SIGN_X + 22)
#define SIGN_CABLE_R (SIGN_X + SIGN_W - 24)
#define SIGN_COLS 56                /* LEDs across: over 9 letters, each 5 x 7 in 6 columns */
#define SIGN_PAD 2                  /* unlit LED rows above and below the text: 4 px each way (user, 30-12-2026) */
#define SIGN_ROWS (7 + 2 * SIGN_PAD) /* the 7 rows of a letter in the middle */
#define SIGN_PITCH 2                /* px from one LED to the next; each LED is 1 px: small text (user, 30-12-2026) */
#define SIGN_LED 1
#define SIGN_LX (SIGN_X + 4)        /* 2 px of black between the rim and the LEDs, on every side */
#define SIGN_LY (SIGN_Y + 4)
#define SIGN_GAP 8                  /* dark columns between two passes of the text */
#define SIGN_STEP 6                 /* columns the text moves per beat: one letter */
#define LAMP_X (SIGN_X + SIGN_W / 2) /* the light comes from the middle of the sign's bottom */
#define LAMP_Y (SIGN_Y + SIGN_H)
#define RAY_N 12                    /* rays round a full turn, 30 degrees apart */
#define RAY_HALF 896                /* half a ray's width in Q16 of a turn: 4.9 degrees */
#define RAY_TURN 2112               /* Q16 of a turn the rays turn per beat: 33/1024 */
#define RAY_END SHOW_GLOW_Y         /* the rays stop above the floor's glow */
#define RAY_NEAR 120                /* px from the lamp: every ray pixel lit, then every other one */
#define RAY_FAR 190                 /* px from the lamp: one ray pixel in four from here on */
#define RAY_CORE 80                 /* the middle of a ray is brighter this close to the lamp */
#define GLITTER 60                  /* Snow glints per beat */
#define GLITTER_NEAR 110            /* farther glints are one step dimmer */
_Static_assert(SIGN_LX + (SIGN_COLS - 1) * SIGN_PITCH + SIGN_LED <= SIGN_X + SIGN_W - 4, "the LEDs leave 2 px of black on the right");
_Static_assert(SIGN_LY + (SIGN_ROWS - 1) * SIGN_PITCH + SIGN_LED == SIGN_Y + SIGN_H - 4, "the LEDs leave 2 px of black below");
_Static_assert(SIGN_COLS >= 7 * 6 - 1, "seven letters fit on the sign at once");

/* 5 x 7 LED font: one byte per column, bit 0 on top; digits, then A to Z, then '.'. */
static const uint8_t SIGN_FONT[37][5] = {
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, {0x00, 0x42, 0x7F, 0x40, 0x00}, {0x42, 0x61, 0x51, 0x49, 0x46},
    {0x21, 0x41, 0x45, 0x4B, 0x31}, {0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39},
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03}, {0x36, 0x49, 0x49, 0x49, 0x36},
    {0x06, 0x49, 0x49, 0x29, 0x1E}, {0x7E, 0x11, 0x11, 0x11, 0x7E}, {0x7F, 0x49, 0x49, 0x49, 0x36},
    {0x3E, 0x41, 0x41, 0x41, 0x22}, {0x7F, 0x41, 0x41, 0x22, 0x1C}, {0x7F, 0x49, 0x49, 0x49, 0x41},
    {0x7F, 0x09, 0x09, 0x09, 0x01}, {0x3E, 0x41, 0x49, 0x49, 0x7A}, {0x7F, 0x08, 0x08, 0x08, 0x7F},
    {0x00, 0x41, 0x7F, 0x41, 0x00}, {0x20, 0x40, 0x41, 0x3F, 0x01}, {0x7F, 0x08, 0x14, 0x22, 0x41},
    {0x7F, 0x40, 0x40, 0x40, 0x40}, {0x7F, 0x02, 0x0C, 0x02, 0x7F}, {0x7F, 0x04, 0x08, 0x10, 0x7F},
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, {0x7F, 0x09, 0x09, 0x09, 0x06}, {0x3E, 0x41, 0x51, 0x21, 0x5E},
    {0x7F, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7F, 0x01, 0x01},
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, {0x1F, 0x20, 0x40, 0x20, 0x1F}, {0x3F, 0x40, 0x38, 0x40, 0x3F},
    {0x63, 0x14, 0x08, 0x14, 0x63}, {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43},
    {0x00, 0x60, 0x60, 0x00, 0x00},
};

/** @brief Column col (0..4) of ch's LED letter, bit 0 on top; 0 for a character the font lacks. */
static uint8_t sign_column(char ch, int col)
{
    /* Digits first, then letters, then the dot; anything else is a blank. */
    const int i = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'A' && ch <= 'Z' ? 10 + ch - 'A' : ch == '.' ? 36 : -1;
    return i < 0 ? 0 : SIGN_FONT[i][col];
}

/** @brief Characters of the Song tag, at most 4. */
static int tag_length(const char *tag)
{
    int n = 0;
    while (n < 4 && tag[n])
        ++n;
    return n;
}

/** @brief How far the sign has come at p: scaled steps per beat, split evenly over its Flips; 0 off the map. */
static uint32_t sign_travel(const beat_pos_t *p, uint32_t per_beat)
{
    /* Only the beat position moves it, so a pause freezes it and it redraws only on a Flip. */
    if (!p)
        return 0;
    return per_beat * p->beat + (p->flips ? per_beat * p->flip / p->flips : 0);
}

/** @brief sin(2 pi turn) in Q14 for turn in Q16 of a cycle, between the table's 256 steps too. */
static int32_t sin_fine(uint32_t turn)
{
    /* isin at the step below and the one above, and the straight line between them. */
    const uint32_t i = (turn >> 8) & 0xFFu, f = turn & 0xFFu;
    const int32_t a = isin(i << 8), b = isin(((i + 1u) & 0xFFu) << 8);
    return a + (b - a) * (int32_t)f / 256;
}

/** A wedge of directions from the lamp, by its two edges' cos and sin in Q14; an edge at or past
 *  the horizontal is open, and the wedge then runs to that side of the screen. */
typedef struct {
    bool right_open, left_open;
    int32_t rc, rs, lc, ls; /* the right edge (the smaller direction) and the left one */
} wedge_t;

/**
 * @brief The wedge of directions lo..hi, in Q16 of a turn: 0 points right, a quarter down.
 * @return false when it does not reach below the lamp at all.
 */
static bool wedge_of(int32_t lo, int32_t hi, wedge_t *w)
{
    /* Below the lamp the directions run from 0 (right) to a half turn (left). */
    if (hi <= 0 || lo >= 32768)
        return false;
    /* Each edge's cos and sin once per ray, so a row costs two divisions. */
    w->right_open = lo <= 0;
    w->left_open = hi >= 32768;
    w->rc = w->right_open ? 0 : sin_fine((uint32_t)lo + 16384u);
    w->rs = w->right_open ? 1 : sin_fine((uint32_t)lo);
    w->lc = w->left_open ? 0 : sin_fine((uint32_t)hi + 16384u);
    w->ls = w->left_open ? 1 : sin_fine((uint32_t)hi);
    return true;
}

/** @brief The columns x0..x1 that wedge w covers dy rows below the lamp (dy >= 1); false for none. */
static bool wedge_row(const wedge_t *w, int32_t dy, int *x0, int *x1)
{
    /* The x of a direction a is LAMP_X + dy cos a / sin a; an open edge is the screen's side. */
    *x0 = w->left_open ? 0 : LAMP_X + dy * w->lc / w->ls;
    *x1 = w->right_open ? SHOW_W - 1 : LAMP_X + dy * w->rc / w->rs;
    *x0 = *x0 < 0 ? 0 : *x0;
    *x1 = *x1 > SHOW_W - 1 ? SHOW_W - 1 : *x1;
    return *x0 <= *x1;
}

/** @brief One ray of light from the lamp, centre at direction c: dimmer with distance, brighter in its middle near the lamp. */
static void draw_ray(show_fb_t fb, int32_t c)
{
    /* The ray and its middle as wedges; a ray that points up draws nothing. */
    wedge_t ray, core;
    if (!wedge_of(c - RAY_HALF, c + RAY_HALF, &ray))
        return;
    const bool has_core = wedge_of(c - RAY_HALF / 2, c + RAY_HALF / 2, &core);
    for (int y = LAMP_Y; y < RAY_END; ++y) {
        const int32_t dy = y - LAMP_Y + 1;
        int x0, x1, m0 = 1, m1 = 0;
        if (!wedge_row(&ray, dy, &x0, &x1))
            continue;
        /* The brighter middle only near the lamp. */
        if (has_core && dy < RAY_CORE)
            wedge_row(&core, dy, &m0, &m1);
        for (int x = x0; x <= x1; ++x) {
            /* Every pixel near the lamp, then every other one, then one in four. */
            const int32_t dx = x - LAMP_X, r2 = dx * dx + dy * dy;
            const bool on = r2 < RAY_NEAR * RAY_NEAR ? true
                          : r2 < RAY_FAR * RAY_FAR    ? ((x + y) & 1) == 0
                                                      : (x & 1) == 0 && (y & 1) == 0;
            if (on)
                fb[y][x] = x >= m0 && x <= m1 && r2 < RAY_CORE * RAY_CORE ? SHOW_FADE_SNOW + 3 : FLOOR;
        }
    }
}

/**
 * @brief The sign's light, behind everything else: rays turning with the beat, glints that change
 *        every beat, and a white glow under the sign, the floor's glow turned over.
 */
static void sign_light(show_fb_t fb, const beat_pos_t *p)
{
    /* Rays 30 degrees apart, turned by the beat position; each one also tried a turn back, so a
     * ray across the right-hand horizontal is drawn whole. */
    const uint32_t turn = sign_travel(p, RAY_TURN) & 0xFFFFu;
    for (int i = 0; i < RAY_N; ++i) {
        const int32_t c = (int32_t)((turn + (uint32_t)i * 65536u / RAY_N) & 0xFFFFu);
        draw_ray(fb, c);
        draw_ray(fb, c - 65536);
    }
    /* Glints from a small LCG seeded by the beat, under the sign's glow and above the floor's. */
    uint32_t g = (p ? p->beat : 0u) * 2654435761u + 12345u;
    for (int i = 0; i < GLITTER; ++i) {
        g = g * 1664525u + 1013904223u;
        const int x = (int)((g >> 8) % SHOW_W);
        g = g * 1664525u + 1013904223u;
        const int y = LAMP_Y + SHOW_GLOW_H + (int)((g >> 8) % (RAY_END - LAMP_Y - SHOW_GLOW_H));
        const int32_t dx = x - LAMP_X, dy = y - LAMP_Y + 1;
        fb[y][x] = dx * dx + dy * dy < GLITTER_NEAR * GLITTER_NEAR ? THEME_SNOW : SHOW_FADE_SNOW + 1;
    }
    /* The glow under the sign: show_glow's rows upside down, Holly turned to Snow. */
    for (int y = 0; y < SHOW_GLOW_H; ++y)
        for (int x = SIGN_X; x < SIGN_X + SIGN_W; ++x) {
            const int slot = show_glow(x, SHOW_GLOW_Y + SHOW_GLOW_H - 1 - y);
            if (slot >= 0)
                fb[LAMP_Y + y][x] = (uint8_t)(slot == THEME_HOLLY ? THEME_SNOW : slot - SHOW_FADE_HOLLY + SHOW_FADE_SNOW);
        }
}

/**
 * @brief The sign itself: two cables, the case, and the LEDs. Lit, they show "<tag>.SPZ" coming in
 *        from the right, one letter per beat: the tag in Snow, ".SPZ" in Holly. Unlit, every LED is out.
 */
static void sign_case(show_fb_t fb, const char *tag, const beat_pos_t *p, bool lit)
{
    /* The cables, the case's rim and its black face. */
    for (int y = 0; y < SIGN_Y; ++y) {
        fb[y][SIGN_CABLE_L] = fb[y][SIGN_CABLE_R] = THEME_ASH;
        fb[y][SIGN_CABLE_L + 1] = fb[y][SIGN_CABLE_R + 1] = THEME_STONE;
    }
    fill_rect(fb, SIGN_X, SIGN_Y, SIGN_W, SIGN_H, FLOOR);
    fill_rect(fb, SIGN_X + 2, SIGN_Y + 2, SIGN_W - 4, SIGN_H - 4, THEME_INK);
    /* The text and SIGN_GAP dark columns make one pass; column c shows the pass SIGN_COLS
     * columns behind the travel, so the text enters on the right. */
    const int n = tag_length(tag), chars = n + 4;
    const uint32_t len = (uint32_t)(chars * 6 + SIGN_GAP), at0 = sign_travel(p, SIGN_STEP) % len;
    for (int c = 0; c < SIGN_COLS; ++c) {
        const uint32_t at = (at0 + (uint32_t)c + len - SIGN_COLS % len) % len;
        const int ch = (int)(at / 6), col = (int)(at % 6);
        const char letter = ch < n ? tag[ch] : ".SPZ"[ch < chars ? ch - n : 0];
        const uint8_t bits = lit && ch < chars && col < 5 ? sign_column(letter, col) : 0;
        for (int r = 0; r < SIGN_ROWS; ++r) {
            /* Row r shows the letter's bit r - SIGN_PAD; the SIGN_PAD rows above and below stay unlit. */
            const int bit = r - SIGN_PAD;
            const bool on = bit >= 0 && bit < 7 && (bits >> bit & 1u);
            fill_rect(fb, SIGN_LX + c * SIGN_PITCH, SIGN_LY + r * SIGN_PITCH, SIGN_LED, SIGN_LED,
                      on ? (ch < n ? THEME_SNOW : THEME_HOLLY) : THEME_ESPRESSO);
        }
    }
}

/** @brief Redraws fb on a Flip; returns true when fb changed (see show.h). */
bool show_update(show_t *s, show_fb_t fb, const beat_pos_t *p, uint8_t meter)
{
    return show_update_in(s, fb, p, meter, NULL);
}

/** @brief Redraws fb on a Flip or when an input changed; returns true when fb changed (see show.h). */
bool show_update_in(show_t *s, show_fb_t fb, const beat_pos_t *p, uint8_t meter, const show_in_t *in)
{
    meter = known_meter(meter);
    /* No input means no tilt, the calm face and a song that runs. */
    show_in_t now = in ? *in : (show_in_t){0, false, 0};
    /* A stalled cat is stiff: its lean stays as last drawn, and tilting cannot startle it. */
    if (now.stall && s->drawn)
        now = (show_in_t){s->in.lean, s->in.panic, now.stall};
    const bool glare = now.stall == STALL_DONE;

    /* Same Flip and same inputs as last time: nothing to draw. */
    bool valid = p != NULL;
    bool same_in = s->in.lean == now.lean && s->in.panic == now.panic && s->in.stall == now.stall;
    if (s->drawn && same_in && s->valid == valid && (!valid || (s->beat == p->beat && s->flip == p->flip)))
        return false;
    s->drawn = true;
    s->valid = valid;
    s->in = now;
    if (valid) {
        s->beat = p->beat;
        s->flip = p->flip;
    }

    /* Background, the glow line on the footer, the shadow, the notes over it, the dancing cat
     * in front of them, then one dot per Node (two for an unknown Meter) and the Flips. */
    show_rig_t rig = show_rig(p, meter);
    if (now.stall)
        fall_rig(&rig, now.stall);
    /* The kit's tilt adds to the Dance's lean. */
    rig.body.lean = clamp16(rig.body.lean + now.lean, INT16_MIN, INT16_MAX);
    show_rig_t px = on_screen(&rig);
    /* The head sits body.x + lean + head.x from its rest place; stop it short of the screen's edge. */
    const int room = cat_x(HEAD_FIRST) - HEAD_GAP, off = px.body.x + px.head.x;
    px.body.lean = clamp16(px.body.lean, -room - off, room - off);
    show_note_t notes[SHOW_NOTES];
    show_notes(p, meter, notes);
    fill_rect(fb, 0, 0, SHOW_W, SHOW_H, BG);
    /* With a Song tag the LED sign hangs over the cat, behind everything else; a glare puts its
     * light out with the floor's glow, and its text stands where it is. */
    if (s->tag[0]) {
        if (!glare)
            sign_light(fb, p);
        sign_case(fb, s->tag, p, true);
    }
    if (!glare)
        draw_glow(fb);
    fill_rect(fb, FOOT_X, FOOT_Y, FOOT_W, FOOT_H, FLOOR);
    /* The raster shears the body in place, so its feet, and the shadow, skip the lean/2
     * that the Board's rigid body image slides by. */
    int16_t sx, sy, srx, sry;
    rig.body.lean = 0;
    show_shadow(&rig, &sx, &sy, &srx, &sry);
    ellipse(fb, sx, sy, srx, sry, SHADOW);
    if (!glare)
        draw_notes(fb, notes);
    draw_cat(fb, &px, ART_BODY, glare ? ART_HEAD_SULK : now.panic ? ART_HEAD_PANIC : ART_HEAD);
    /* The lit dot is the Node the cat dances to, so the dots and the pose cannot disagree. */
    draw_bar(fb, valid ? (int)node_of(p, meter) : -1, meter, 0);
    draw_flips(fb, valid ? p->flip : 0, valid ? p->flips : 0);
    return true;
}

/** @brief Draws the Dance stage once the music is over (see show.h). */
void show_after(show_fb_t fb, const show_rig_t *rig, uint8_t meter, bool back, bool sign, uint16_t sunk_q8)
{
    /* The stage of show_update_in without what the music brings: glow, notes and Flips; the sign
     * still hangs there, dark. */
    fill_rect(fb, 0, 0, SHOW_W, SHOW_H, BG);
    if (sign)
        sign_case(fb, "", NULL, false);
    /* The footer box sinks as one piece; what passes the LCD's bottom edge is clipped. */
    const int down = FOOT_H * sunk_q8 / 256;
    fill_rect(fb, FOOT_X, FOOT_Y + down, FOOT_W, FOOT_H, FLOOR);
    int16_t sx, sy, srx, sry;
    show_shadow(rig, &sx, &sy, &srx, &sry);
    ellipse(fb, sx, sy, srx, sry, SHADOW);
    const show_rig_t px = on_screen(rig);
    draw_cat(fb, &px, back ? ART_BODY_BACK : ART_BODY, back ? ART_HEAD_BACK : ART_HEAD);
    /* The bar's dots are all out, and go down with their box. */
    draw_bar(fb, -1, known_meter(meter), down);
}
