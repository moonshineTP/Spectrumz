#include "show.h"

#include <stddef.h> /* NULL: newlib's stdint.h does not bring it in */

#include "../art/damdam.h"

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
#define GROUND_Y (FOOT_Y - 17) /* feet bottom at rest; the shadow stays on it */
#define SHADOW_RX 47 /* shadow half-width at rest, px: about the body's base, tuned by eye */
#define SHADOW_RY 5  /* shadow half-height at rest, px */
#define DOTS_Y (FOOT_Y + 12)
#define DOT_R 4
#define DOT_PITCH 20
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
#define HEAD_FIRST 9 /* the head art's leftmost column; column 54, its mirror image, is the last */
#define HEAD_LAST (ART_HEAD_H - 1) /* the head's ruff row; the head hangs on the body here */

/* ------------------------------------------------------------------ choreography */

enum { WAVE_NONE, WAVE_SIN, WAVE_HOP };

/** One motion term: amp * wave(u + lag), u = place in a cycle of `period` beats. */
typedef struct {
    uint8_t wave;   /* WAVE_SIN: sin(2 pi u); WAVE_HOP: |sin(pi u)|, 0 at the cycle start */
    uint8_t period; /* cycle length in beats */
    int8_t amp;     /* peak in screen pixels; negative y is up */
    int32_t lag;    /* phase shift in Q16 turns of the cycle; negative trails */
} motion_t;

/** A Dance: separate terms for body and head, so the two move on different breadths.
 *  The head moves as one block: shearing it would bend the eyes. */
typedef struct {
    motion_t body_x, body_y, body_lean, head_x, head_y;
    uint8_t accent_q4; /* scales body_y on the Downbeat; 16 = none */
} dance_t;

#define TURN(f) ((int32_t)((f) * 65536.0))

static const dance_t DANCES[] = {
    /* Vô Tư, 2/4: the head shakes once per bar, the body drifts over two bars. */
    [DANCE_VO_TU] = {
        .head_x = {WAVE_SIN, 2, -12, TURN(0.25)}, /* left on beat 1, right on beat 2 */
        .head_y = {WAVE_HOP, 1, -3, 0},           /* small nod between beats */
        .body_x = {WAVE_SIN, 4, 5, 0},
        .body_lean = {WAVE_SIN, 4, 4, 0},
        .accent_q4 = 16,
    },
    /* Du Dương, 3/4: one sway per bar from the feet up, the head half a beat behind. */
    [DANCE_DU_DUONG] = {
        .body_lean = {WAVE_SIN, 3, 12, 0},
        .body_x = {WAVE_SIN, 3, 4, 0},
        .body_y = {WAVE_SIN, 3, 3, TURN(0.25)},        /* dip on the Downbeat: down-up-up */
        .head_x = {WAVE_SIN, 3, 10, TURN(-1.0 / 6)},   /* 1/6 bar = half a beat behind */
        .accent_q4 = 16,
    },
    /* Hào Hứng, 4/4: the body hops every beat, the head lifts on beats 2 and 4. */
    [DANCE_HAO_HUNG] = {
        .body_y = {WAVE_HOP, 1, -14, 0},  /* airborne mid-beat, lands on the beat */
        .body_lean = {WAVE_SIN, 2, 3, 0},
        .head_y = {WAVE_SIN, 2, -10, TURN(-0.25)}, /* lifts on beats 2 and 4, dips on 1 and 3 */
        .accent_q4 = 24,                  /* 1.5x hop on the Downbeat */
    },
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

/** @brief One motion term at beat count `count` and Beat phase `phi` (Q16), in screen pixels. */
static int32_t motion_px(const motion_t *m, int32_t count, uint32_t phi, int32_t boost_q4)
{
    /* Unused terms contribute nothing. */
    if (m->wave == WAVE_NONE || m->period == 0)
        return 0;
    /* Place in the cycle: (count mod period + phi) / period, in Q16 turns, plus the lag. */
    int32_t c = count % m->period;
    if (c < 0)
        c += m->period;
    uint32_t turn = ((((uint32_t)c << 16) + phi) / m->period + (uint32_t)m->lag) & 0xFFFFu;
    /* HOP takes half a sine wave, so it starts at 0 and never goes negative. */
    int32_t s = m->wave == WAVE_HOP ? isin(turn >> 1) : isin(turn);
    return m->amp * boost_q4 * s / (16 << 14);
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

/** @brief Picks the Dance for a Meter: 2 Vô Tư, 3 Du Dương, 4 or unknown Hào Hứng. */
show_dance_t show_dance(uint8_t meter)
{
    /* 2/4 and 3/4 have their own Dances; 4/4 and an unknown Meter hop. */
    switch (meter) {
    case 2: return DANCE_VO_TU;
    case 3: return DANCE_DU_DUONG;
    default: return DANCE_HAO_HUNG;
    }
}

/** @brief Rig pose at one Flip, sampled at Beat phase j/k; NULL gives the rest pose. */
show_rig_t show_rig(show_dance_t dance, const beat_pos_t *p, uint8_t meter)
{
    show_rig_t r = {0};
    /* Outside the Beat map the cat stands still. */
    if (!p)
        return r;
    /* Sample at the Flip's own phase j/k, so every target draws the same frame. */
    const dance_t *d = &DANCES[dance];
    uint32_t phi = p->flips ? (uint32_t)(((uint64_t)p->flip << 16) / p->flips) : 0;
    int32_t boost = (meter && p->bar_beat == 0) ? d->accent_q4 : 16;
    /* Body and head each follow their own terms. */
    r.body.x = (int16_t)motion_px(&d->body_x, p->count, phi, 16);
    r.body.y = (int16_t)motion_px(&d->body_y, p->count, phi, boost);
    r.body.lean = (int16_t)motion_px(&d->body_lean, p->count, phi, 16);
    /* The head stays inside the art's slack, so no gap opens at the ruff. */
    r.head.x = clamp16(motion_px(&d->head_x, p->count, phi, 16), -show_slack_x, show_slack_x);
    r.head.y = clamp16(motion_px(&d->head_y, p->count, phi, 16), -show_slack_up, show_slack_down);
    return r;
}

/* ------------------------------------------------------------------ on the screen */

/** @brief n / d to the nearest integer, halves away from zero, so -n gives exactly minus the result. */
static int round_div(int32_t n, int32_t d)
{
    return (int)((n < 0 ? n - d / 2 : n + d / 2) / d);
}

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

/* ------------------------------------------------------------------ L8 drawing */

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
 * @param head the head art to draw: the calm, the startled or the sulking face
 */
static void draw_cat(show_fb_t fb, const show_rig_t *px, const char (*head)[ART_W + 1])
{
    /* Unlike the rigid images of show_place, the raster shears row by row, so the feet stay. */
    const int span = ART_H - 1 - HEAD_LAST;
    /* Body rows below the ruff shear about the feet; rows behind the head move with the ruff. */
    for (int r = 0; r < ART_BODY_H; ++r) {
        int row = ART_BODY_Y + r, dist = ART_H - 1 - (row < HEAD_LAST ? HEAD_LAST : row);
        draw_art_row(fb, ART_BODY[r], row, px->body.x + lean_at(px->body.lean, dist, span), px->body.y);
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

/** @brief Draws one dot per beat of the bar; the lit dot is the current beat, red on the Downbeat. */
static void draw_bar(show_fb_t fb, int lit, uint8_t meter)
{
    /* Dots centred in the footer, DOT_PITCH apart. */
    for (int b = 0; b < meter; ++b) {
        int cx = SHOW_W / 2 + (2 * b - (meter - 1)) * DOT_PITCH / 2;
        disc(fb, cx, DOTS_Y, DOT_R, b != lit ? DOT_OFF : b == 0 ? DOT_DOWN : DOT_ON);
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

/** @brief Redraws fb on a Flip; returns true when fb changed (see show.h). */
bool show_update(show_t *s, show_fb_t fb, const beat_pos_t *p, uint8_t meter)
{
    return show_update_in(s, fb, p, meter, NULL);
}

/** @brief Redraws fb on a Flip or when an input changed; returns true when fb changed (see show.h). */
bool show_update_in(show_t *s, show_fb_t fb, const beat_pos_t *p, uint8_t meter, const show_in_t *in)
{
    /* No input means no tilt, the calm face and a song that runs. */
    show_in_t now = in ? *in : (show_in_t){0, false, false};
    /* A stalled cat is stiff: its lean stays as last drawn, and tilting cannot startle it. */
    if (now.stall && s->drawn)
        now = (show_in_t){s->in.lean, s->in.panic, true};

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
     * in front of them, then the bar dots (only with a known Meter) and the Flips. */
    show_rig_t rig = show_rig(show_dance(meter), p, meter);
    /* A stalled cat hangs its head as low as the neck allows. */
    if (now.stall)
        rig.head.y = show_slack_down;
    /* The kit's tilt adds to the Dance's lean. */
    rig.body.lean = clamp16(rig.body.lean + now.lean, INT16_MIN, INT16_MAX);
    show_rig_t px = on_screen(&rig);
    /* The head sits body.x + lean + head.x from its rest place; stop it at the screen's edge. */
    const int room = cat_x(HEAD_FIRST), off = px.body.x + px.head.x;
    px.body.lean = clamp16(px.body.lean, -room - off, room - off);
    show_note_t notes[SHOW_NOTES];
    show_notes(p, meter, notes);
    fill_rect(fb, 0, 0, SHOW_W, SHOW_H, BG);
    if (!now.stall)
        draw_glow(fb);
    fill_rect(fb, FOOT_X, FOOT_Y, FOOT_W, FOOT_H, FLOOR);
    /* The raster shears the body in place, so its feet, and the shadow, skip the lean/2
     * that the Board's rigid body image slides by. */
    int16_t sx, sy, srx, sry;
    rig.body.lean = 0;
    show_shadow(&rig, &sx, &sy, &srx, &sry);
    ellipse(fb, sx, sy, srx, sry, SHADOW);
    if (!now.stall)
        draw_notes(fb, notes);
    draw_cat(fb, &px, now.stall ? ART_HEAD_SULK : now.panic ? ART_HEAD_PANIC : ART_HEAD);
    if (meter)
        draw_bar(fb, valid ? p->bar_beat : -1, meter);
    draw_flips(fb, valid ? p->flip : 0, valid ? p->flips : 0);
    return true;
}
