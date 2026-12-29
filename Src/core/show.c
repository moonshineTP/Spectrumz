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

/* Slots 0..7 are the Theme by rank; the App's style.css mirrors them. 8..15 stay free. */
const uint32_t show_palette[SHOW_PALETTE_SIZE] = {
    [THEME_ESPRESSO] = 0x2A201B, [THEME_MOCHA] = 0x3D312A, [THEME_SNOW] = 0xFBF8F1,
    [THEME_SAND] = 0xC9B9A3,     [THEME_STONE] = 0x907E6D, [THEME_ASH] = 0x6D5D4F,
    [THEME_INK] = 0x0F0B09,      [THEME_HOLLY] = 0xFF6B6B,
    [SHOW_ART_BASE] = ART_PALETTE_LIST,
};
_Static_assert(THEME_COUNT <= SHOW_ART_BASE, "Theme overflows the UI slots");
_Static_assert(SHOW_ART_BASE + ART_COLORS <= SHOW_PALETTE_SIZE, "cat tones overflow the Palette");

/* Screen layout: a compact footer (half the screen wide, 34 px tall) sits at the bottom
 * centre and holds the bar dots and Flip segments; the 64x72 art at 3x (192x216) stands
 * CAT_LIFT px above it, with its shadow on the ground in between. */
#define ZOOM SHOW_ZOOM
#define FOOT_W (SHOW_W / 2)
#define FOOT_H 34
#define FOOT_X ((SHOW_W - FOOT_W) / 2)
#define FOOT_Y (SHOW_H - FOOT_H)
#define CAT_LIFT 20
#define CAT_X ((SHOW_W - ART_W * ZOOM) / 2)
#define CAT_Y (FOOT_Y - (ART_H - 1) * ZOOM - CAT_LIFT)
#define GROUND_Y (CAT_Y + ART_H * ZOOM) /* feet bottom at rest; the shadow stays on it */
#define SHADOW_RX 52 /* shadow half-width at rest, px: about the body's base, tuned by eye */
#define SHADOW_RY 6  /* shadow half-height at rest, px */
#define DOTS_Y (FOOT_Y + 12)
#define DOT_R 4
#define DOT_PITCH 20
#define SEG_Y (FOOT_Y + 24)
#define SEG_H 4
#define SEG_W_TOTAL 100
#define SEG_GAP 2
#define SEG_MAX 20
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

/* Largest head-minus-body offset the art allows with no gap at the ruff, in screen pixels. */
const int16_t show_slack_x = ART_SLACK_X * ZOOM;
const int16_t show_slack_up = ART_SLACK_Y * ZOOM;
const int16_t show_slack_down = ART_SLACK_DOWN * ZOOM;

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

/** @brief Screen top-left of the body and head layer images for a pose, lean/2 folded in (see show.h). */
void show_place(const show_rig_t *rig, int16_t *body_x, int16_t *body_y, int16_t *head_x,
                int16_t *head_y)
{
    /* Rigid images cannot shear, so both slide by half the lean: the body's mean shift. */
    int half = rig->body.lean / 2;
    /* The body image starts ART_BODY_Y canvas rows down; the head image at the canvas top,
     * moved with the body and then by its own clamped offset. */
    *body_x = (int16_t)(CAT_X + rig->body.x + half);
    *body_y = (int16_t)(CAT_Y + rig->body.y + ART_BODY_Y * ZOOM);
    *head_x = (int16_t)(CAT_X + rig->body.x + half + rig->head.x);
    *head_y = (int16_t)(CAT_Y + rig->body.y + rig->head.y);
}

/** @brief Shadow ellipse for a pose: centre on the ground under the feet, shrinking as the cat rises (see show.h). */
void show_shadow(const show_rig_t *rig, int16_t *cx, int16_t *cy, int16_t *rx, int16_t *ry)
{
    /* Height above the ground; a dip (body.y > 0) keeps the full shadow. */
    int h = rig->body.y < 0 ? -rig->body.y : 0;
    /* Centre under the body as the rigid images place it, on the fixed ground line. */
    *cx = (int16_t)(CAT_X + ART_W * ZOOM / 2 + rig->body.x + rig->body.lean / 2);
    *cy = (int16_t)GROUND_Y;
    /* The higher the hop, the smaller the shadow, never below one pixel. */
    *rx = (int16_t)(SHADOW_RX - h / 2 > 1 ? SHADOW_RX - h / 2 : 1);
    *ry = (int16_t)(SHADOW_RY - h / 8 > 1 ? SHADOW_RY - h / 8 : 1);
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

/** @brief Draws one art row with its column 0 at screen x: a ZOOM x ZOOM block per opaque pixel. */
static void draw_art_row(show_fb_t fb, const char *row, int x, int y)
{
    /* Transparent pixels ('.') leave what is behind them. */
    for (int c = 0; c < ART_W; ++c) {
        int t = tone_of(row[c]);
        if (t >= 0)
            fill_rect(fb, x + c * ZOOM, y, ZOOM, ZOOM, (uint8_t)t);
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
 */
static void draw_cat(show_fb_t fb, const show_rig_t *rig)
{
    /* Same anchors as the Board's TouchGFX images; the raster takes back their lean/2 and
     * shears instead, so the PC preview keeps the true per-row lean. */
    int16_t bx, by, hx, hy;
    show_place(rig, &bx, &by, &hx, &hy);
    const int half = rig->body.lean / 2;
    const int span = ART_H - 1 - HEAD_LAST;
    /* Body rows below the ruff shear about the feet; rows behind the head move with the ruff. */
    for (int r = 0; r < ART_BODY_H; ++r) {
        int dist = ART_H - 1 - (ART_BODY_Y + r < HEAD_LAST ? HEAD_LAST : ART_BODY_Y + r);
        draw_art_row(fb, ART_BODY[r], bx - half + lean_at(rig->body.lean, dist, span), by + r * ZOOM);
    }
    /* Head on top, carried by the ruff row's full lean. */
    for (int r = 0; r < ART_HEAD_H; ++r)
        draw_art_row(fb, ART_HEAD[r], hx - half + rig->body.lean, hy + r * ZOOM);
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
    /* Same Flip as last time: nothing to draw. */
    bool valid = p != NULL;
    if (s->drawn && s->valid == valid && (!valid || (s->beat == p->beat && s->flip == p->flip)))
        return false;
    s->drawn = true;
    s->valid = valid;
    if (valid) {
        s->beat = p->beat;
        s->flip = p->flip;
    }

    /* Background, the footer stage, the shadow, the dancing cat, then the bar dots (only with
     * a known Meter) and the Flips inside the footer. */
    show_rig_t rig = show_rig(show_dance(meter), p, meter);
    fill_rect(fb, 0, 0, SHOW_W, SHOW_H, BG);
    fill_rect(fb, FOOT_X, FOOT_Y, FOOT_W, FOOT_H, FLOOR);
    /* The raster shears the body in place, so its feet, and the shadow, skip the lean/2
     * that the Board's rigid body image slides by. */
    int16_t sx, sy, srx, sry;
    show_shadow(&rig, &sx, &sy, &srx, &sry);
    ellipse(fb, sx - rig.body.lean / 2, sy, srx, sry, SHADOW);
    draw_cat(fb, &rig);
    if (meter)
        draw_bar(fb, valid ? p->bar_beat : -1, meter);
    draw_flips(fb, valid ? p->flip : 0, valid ? p->flips : 0);
    return true;
}
