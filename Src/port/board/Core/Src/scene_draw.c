/**
 * @file scene_draw.c
 * @brief The five Scenes with the Theme (see scene_draw.h).
 *
 * Begin draws ART_HEAD_BACK over ART_BODY_BACK; Ready turns only the head, drawing ART_HEAD over
 * ART_BODY_BACK. The Hole swallows the Ready frame in a polar warp and holds the loading ring;
 * the Dance shows through the hole as its rim widens. The Outro is the core's show_after with the
 * z's over it, then the same warp and ring.
 */
#include "scene_draw.h"

#include <math.h>
#include <stddef.h> /* NULL: newlib's stdint.h does not bring it in */
#include <string.h>

#include "art/damdam.h"
#include "fonts.h"   /* BSP Font12: 7 x 12 ASCII, compiled into the BSP LCD driver */
#include "text_vi.h" /* Vietnamese lines baked by gen_text.py */

/* Port-only layout: text lines and the footer, which the core leaves to each port. */
#define WORD_Z (SCENE_ZSLOT_W / SCENE_GLYPH_W)     /* wordmark zoom: 3 */
#define WORD_X (SCENE_ZSLOT_X - 8 * SCENE_ZSLOT_W) /* 25: "Spectrum" before the z slot */
#define DOT_R 3
#define FOOT_H 34
#define FOOT_Y (SHOW_H - FOOT_H)

/* Hole geometry, centred on the screen. */
#define CX (SHOW_W / 2)
#define CY (SHOW_H / 2)
#define R_MAX 200 /* half-diagonal of 240 x 320 */
#define TAG_Y (CY - SCENE_INK_R - 36) /* the Song tag, 24 px tall, 12 px above the Ink disc */
#define PIXELS (SHOW_W * SHOW_H)

/* The Hole's work memory, in SDRAM. */
static uint32_t *polar; /* per pixel: distance from the screen centre in whole pixels << 16, and the
                         * angle around it, 1024 per turn, 0 = right, clockwise */
static uint8_t *loaded; /* the finished loading frame, behind the opening Dance */

static show_fb_t canvas;  /* the frame being drawn, in SRAM */
static show_fb_t spare;   /* a transition's second frame, in SRAM too: the spiral reads it at random */
static int16_t SIN[1024]; /* sin(2 pi a / 1024) in Q14 */

/** @brief Fills a rectangle with one Palette index, clipped to the screen. */
static void fill(show_fb_t fb, int x, int y, int w, int h, uint8_t ink)
{
    /* Clip once, then fill row by row. */
    int x1 = x + w > SHOW_W ? SHOW_W : x + w, y1 = y + h > SHOW_H ? SHOW_H : y + h;
    for (int r = y < 0 ? 0 : y; r < y1; ++r)
        for (int c = x < 0 ? 0 : x; c < x1; ++c)
            fb[r][c] = ink;
}

/** @brief Fills the ellipse with centre (cx, cy) and radii (rx, ry). */
static void ellipse(show_fb_t fb, int cx, int cy, int rx, int ry, uint8_t ink)
{
    /* For each row, the widest dx with (dx/rx)^2 + (dy/ry)^2 <= 1, in integers. */
    for (int dy = -ry; dy <= ry; ++dy) {
        int dx = rx;
        while (dx > 0 && (long)dx * dx * ry * ry + (long)dy * dy * rx * rx > (long)rx * rx * ry * ry)
            --dx;
        fill(fb, cx - dx, cy + dy, 2 * dx + 1, 1, ink);
    }
}

/** @brief Draws one Font12 glyph scaled by s_q8/256 (nearest neighbour), top-left at (x, y). */
static void glyph_q8(show_fb_t fb, char ch, int x, int y, int s_q8, uint8_t ink)
{
    /* Walk the destination box and sample the 7 x 12 source bit under each pixel. */
    const uint8_t *rows = &Font12.table[(ch - ' ') * Font12.Height];
    int w = Font12.Width * s_q8 / 256, h = Font12.Height * s_q8 / 256;
    for (int dy = 0; dy < h; ++dy)
        for (int dx = 0; dx < w; ++dx)
            if (rows[dy * 256 / s_q8] & (0x80u >> (dx * 256 / s_q8)))
                fill(fb, x + dx, y + dy, 1, 1, ink);
}

/** @brief Blits a baked 1-bit line with its top-left at (x, y). */
static void text(show_fb_t fb, const text_bmp_t *t, int x, int y, uint8_t ink)
{
    /* One bit per pixel, MSB first, rows padded to whole bytes. */
    int stride = (t->w + 7) / 8;
    for (int r = 0; r < t->h; ++r)
        for (int c = 0; c < t->w; ++c)
            if (t->bits[r * stride + c / 8] & (0x80u >> (c % 8)))
                fill(fb, x + c, y + r, 1, 1, ink);
}

/** @brief Draws s centred in Snow at twice Font12's size, its top at y. */
static void big_text(show_fb_t fb, const char *s, int y)
{
    /* 14 px a letter. */
    const int n = (int)strlen(s);
    for (int k = 0; k < n; ++k)
        glyph_q8(fb, s[k], CX - n * 7 + k * 14, y, 512, THEME_SNOW);
}

/** @brief Draws the flying z's of a pose. */
static void draw_z(show_fb_t fb, const scene_pose_t *p)
{
    /* The caller draws them last: they pass in front of everything on their way up. */
    for (int i = 0; i < SCENE_Z_COUNT; ++i)
        if (p->z[i].on)
            glyph_q8(fb, 'z', p->z[i].x, p->z[i].y, p->z[i].zoom_q6 * 4, (uint8_t)p->z[i].slot);
}

/** @brief Draws rows of one art layer at zoom z, top-left at (x, y); '.' is transparent. */
static void layer(show_fb_t fb, const char (*rows)[ART_W + 1], int count, int x, int y, int z)
{
    /* One z x z block per opaque art pixel; a hex digit is a cat tone in the Palette. */
    for (int r = 0; r < count; ++r)
        for (int c = 0; c < ART_W; ++c) {
            char ch = rows[r][c];
            if (ch != '.')
                fill(fb, x + c * z, y + r * z, z, z,
                     (uint8_t)(SHOW_ART_BASE + (ch <= '9' ? ch - '0' : ch - 'a' + 10)));
        }
}

/** @brief Draws the small cat at rig r: shadow, back-view body, then the back or front head. */
static void small_cat(show_fb_t fb, const show_rig_t *r, bool head_back)
{
    /* Rigid layers slide by half the lean, as show_place does at zoom 3. */
    int half = r->body.lean / 2, z = SCENE_IDLE_ZOOM;
    int bx = SCENE_CAT_X + r->body.x + half, by = SCENE_CAT_TOP + ART_BODY_Y * z + r->body.y;
    int hx = bx + r->head.x, hy = SCENE_CAT_TOP + r->body.y + r->head.y;
    /* The shadow stays on the ground and shrinks as the body rises; never below 1 px. */
    int h = r->body.y < 0 ? -r->body.y : 0;
    int rx = SCENE_SHADOW_RX - h / 2 > 1 ? SCENE_SHADOW_RX - h / 2 : 1;
    int ry = SCENE_SHADOW_RY - h / 8 > 1 ? SCENE_SHADOW_RY - h / 8 : 1;
    ellipse(fb, SCENE_CAT_X + ART_W * z / 2 + r->body.x + half, SCENE_CAT_FEET, rx, ry, THEME_INK);
    layer(fb, ART_BODY_BACK, ART_BODY_H, bx, by, z);
    layer(fb, head_back ? ART_HEAD_BACK : ART_HEAD, ART_HEAD_H, hx, hy, z);
}

/** @brief Draws "Spectrum" in Snow and, if with_z, the "z" in Holly in its slot. */
static void wordmark(show_fb_t fb, bool with_z)
{
    /* Eight Snow glyphs, then the Holly z in its slot. */
    static const char WORD[] = "Spectrum";
    for (int i = 0; i < 8; ++i)
        glyph_q8(fb, WORD[i], WORD_X + i * SCENE_ZSLOT_W, SCENE_ZSLOT_Y, WORD_Z * 256, THEME_SNOW);
    if (with_z)
        glyph_q8(fb, 'z', SCENE_ZSLOT_X, SCENE_ZSLOT_Y, WORD_Z * 256, THEME_HOLLY);
}

/** @brief Draws the status line under the wordmark: a dot, then the baked text, centred. */
static void status(show_fb_t fb, const text_bmp_t *t, uint8_t dot, bool hollow)
{
    /* Dot, 5 px gap, text; the whole group centred on the screen. */
    int w = 2 * DOT_R + 1 + 5 + t->w, x = (SHOW_W - w) / 2, cy = SCENE_STATUS_Y + t->h / 2;
    ellipse(fb, x + DOT_R, cy, DOT_R, DOT_R, dot);
    if (hollow)
        ellipse(fb, x + DOT_R, cy, DOT_R - 1, DOT_R - 1, THEME_ESPRESSO);
    text(fb, t, x + 2 * DOT_R + 1 + 5, SCENE_STATUS_Y, THEME_SAND);
}

/** @brief Draws the footer band with one hint line centred in it. */
static void footer(show_fb_t fb, const text_bmp_t *hint)
{
    /* Full-width Mocha band; the hint sits on its vertical middle. */
    fill(fb, 0, FOOT_Y, SHOW_W, FOOT_H, THEME_MOCHA);
    text(fb, hint, (SHOW_W - hint->w) / 2, FOOT_Y + (FOOT_H - hint->h) / 2, THEME_SAND);
}

/** @brief Begin, asleep: the cat from behind nods; z's rise from its head into the wordmark. */
static void draw_begin(show_fb_t fb, uint32_t t_ms)
{
    const scene_pose_t p = scene_pose(SCENE_BEGIN, t_ms);
    fill(fb, 0, 0, SHOW_W, SHOW_H, THEME_ESPRESSO);
    footer(fb, &TXT_BEGIN_HINT);
    small_cat(fb, &p.rig, true);
    wordmark(fb, p.word_z);
    status(fb, &TXT_BEGIN_STATUS, THEME_STONE, true);
    draw_z(fb, &p);
}

/** @brief Ready, awake: same layout; the head has turned to the front and the cat warms up. */
static void draw_ready(show_fb_t fb, uint32_t t_ms)
{
    const scene_pose_t p = scene_pose(SCENE_READY, t_ms);
    fill(fb, 0, 0, SHOW_W, SHOW_H, THEME_ESPRESSO);
    footer(fb, &TXT_READY_HINT);
    small_cat(fb, &p.rig, false);
    wordmark(fb, p.word_z);
    status(fb, &TXT_READY_CHIP, THEME_HOLLY, false);
}

/** @brief The nap that ends a song: the cat on the Dance stage, then from behind, asleep. There is
 *         no title here, so the z's leave at the top of the screen, in front of the dark LED sign
 *         that a song with a tag leaves hanging. */
static void draw_nap(show_fb_t fb, uint32_t t_ms, uint8_t meter, const char *tag)
{
    const scene_pose_t p = scene_pose(SCENE_OUTRO, t_ms);
    show_after(fb, &p.rig, meter, t_ms >= SCENE_OUTRO_TURN_MS, tag && tag[0], scene_outro_sunk_q8(t_ms));
    draw_z(fb, &p);
}

/** @brief Swallows src into the hole, t_ms into the spiral, writing dst. */
static void spiral(show_fb_t dst, const uint8_t *src, uint32_t t_ms)
{
    /* Ease in (u^2): slow at first, then everything rushes into the centre. */
    uint32_t u = t_ms * 256u / SCENE_SPIRAL_MS, e = u * u / 256u;
    int ink_r = (int)(SCENE_INK_R * e / 256u);
    /* Per radius: where the content there came from, and how far it has turned. The centre
     * turns most (SCENE_SPIRAL_HALF_TURNS / 2 turns), so straight lines bend into spiral arms. */
    static uint16_t from_r[R_MAX + 1], twist[R_MAX + 1];
    for (int r = 0; r <= R_MAX; ++r) {
        uint32_t d = (uint32_t)(R_MAX - r);
        from_r[r] = e >= 256u ? 0xFFFFu : (uint16_t)((uint32_t)r * 256u / (256u - e));
        twist[r] = (uint16_t)((uint64_t)e * SCENE_SPIRAL_HALF_TURNS * 512u * d * d
                              / (256ull * R_MAX * R_MAX));
    }
    /* Each destination pixel samples the source at its warped polar position. */
    uint8_t *out = &dst[0][0];
    for (uint32_t i = 0; i < PIXELS; ++i) {
        int r = (int)(polar[i] >> 16);
        if (r < ink_r) {
            out[i] = THEME_INK;
            continue;
        }
        uint32_t rs = from_r[r], a = (polar[i] - twist[r]) & 1023u;
        int xs = CX + (int)((int32_t)rs * SIN[(a + 256u) & 1023u] >> 14);
        int ys = CY + (int)((int32_t)rs * SIN[a] >> 14);
        out[i] = (rs > R_MAX || xs < 0 || xs >= SHOW_W || ys < 0 || ys >= SHOW_H)
                     ? THEME_ESPRESSO : src[ys * SHOW_W + xs];
    }
}

/** @brief How many pixels of row y lie inside radius r on each side of the centre line. */
static int half_width(int r, int y)
{
    /* Pixel centres sit at half pixels: count the k with (k + 1/2)^2 + dy^2 < r^2. */
    const float dy = (float)y + 0.5f - CY, left = (float)(r * r) - dy * dy;
    if (left <= 0.0f)
        return 0;
    const int n = (int)ceilf(sqrtf(left) - 0.5f);
    return n < 0 ? 0 : n > CX ? CX : n;
}

/** @brief The loading hole: Ink disc, ring with a Holly arc of arc_q16 / 65536, the Song tag,
 *         percent, caption. */
static void loading(show_fb_t fb, uint16_t arc_q16, const char *tag)
{
    /* The disc row by row; then the ring, whose angle only its own pixels need. */
    const bool full = arc_q16 == 65535u;
    const uint32_t arc = (uint32_t)arc_q16 >> 6; /* 1024 per turn, like the polar table */
    memset(fb, THEME_ESPRESSO, PIXELS);
    for (int y = CY - SCENE_INK_R; y < CY + SCENE_INK_R; ++y) {
        const int disc = half_width(SCENE_INK_R, y);
        const int out = half_width(SCENE_RING_R + SCENE_RING_W / 2, y);
        const int in = half_width(SCENE_RING_R - SCENE_RING_W / 2, y);
        memset(&fb[y][CX - disc], THEME_INK, (size_t)(2 * disc));
        for (int k = 2 * in; k < 2 * out; ++k) {
            /* Outward from the ring's inner edge, left and right in turn; the arc runs
             * clockwise from the top. */
            const int x = k & 1 ? CX + k / 2 : CX - 1 - k / 2;
            const uint32_t from_top = (polar[y * SHOW_W + x] - 768u) & 1023u;
            fb[y][x] = full || from_top < arc ? THEME_HOLLY : THEME_STONE;
        }
    }
    /* The tag above the disc, the percent in the middle, the caption in Sand under the disc. */
    big_text(fb, tag, TAG_Y);
    char pct[5];
    int v = full ? 100 : (int)((uint32_t)arc_q16 * 100u >> 16), n = 0;
    if (v >= 100)
        pct[n++] = '1';
    if (v >= 10)
        pct[n++] = (char)('0' + v / 10 % 10);
    pct[n++] = (char)('0' + v % 10);
    pct[n++] = '%';
    pct[n] = '\0';
    big_text(fb, pct, CY - 12);
    text(fb, &TXT_HOLE, (SHOW_W - TXT_HOLE.w) / 2, CY + SCENE_INK_R + 10, THEME_SAND);
}

/** @brief Opens the Dance, t_ms into its release: Dance inside the hole, then the Ink rim with
 *         its Holly edge, then what lay outside. */
static void open_iris(show_fb_t out, show_fb_t dance, const uint8_t *outside, uint32_t t_ms)
{
    /* Ease out: a fast start and a soft landing past the corners. */
    const uint32_t u = t_ms * 256u / SCENE_RELEASE_MS, e = 256u - (256u - u) * (256u - u) / 256u;
    const int inner = (int)((R_MAX + SCENE_RIM_W) * e / 256u);
    const int outer = inner + SCENE_RIM_W > SCENE_INK_R ? inner + SCENE_RIM_W : SCENE_INK_R;
    /* Each row is up to four nested spans; the wider ones go first. */
    for (int y = 0; y < SHOW_H; ++y) {
        const int edge = half_width(outer, y), rim = half_width(outer - SCENE_RIM_EDGE, y);
        const int hole = half_width(inner, y);
        if (edge < CX)
            memcpy(out[y], &outside[y * SHOW_W], SHOW_W);
        memset(&out[y][CX - edge], THEME_HOLLY, (size_t)(2 * edge));
        memset(&out[y][CX - rim], THEME_INK, (size_t)(2 * rim));
        memcpy(&out[y][CX - hole], &dance[y][CX - hole], (size_t)(2 * hole));
    }
}

/** @brief Fills the polar table (see scene_draw.h). */
void scene_draw_init(void *work)
{
    polar = work;
    loaded = (uint8_t *)(polar + PIXELS);
    /* Distance and angle of every pixel centre from the screen centre, once. */
    for (int k = 0; k < 1024; ++k)
        SIN[k] = (int16_t)lrintf(16384.0f * sinf(6.2831853f * (float)k / 1024.0f));
    for (int y = 0; y < SHOW_H; ++y)
        for (int x = 0; x < SHOW_W; ++x) {
            float dx = (float)x + 0.5f - CX, dy = (float)y + 0.5f - CY;
            float r = sqrtf(dx * dx + dy * dy), a = atan2f(dy, dx);
            polar[y * SHOW_W + x] = (uint32_t)(r > R_MAX ? R_MAX : r) << 16
                                  | ((uint32_t)lrintf(a * 1024.0f / 6.2831853f) & 1023u);
        }
}

/** @brief The Hole: the Ready frame as it stood goes down the spiral, then the ring fills. */
static void draw_hole(const stage_t *s, bool entered, uint32_t ready_ms)
{
    if (entered)
        draw_ready(spare, ready_ms);
    if (s->t_ms < SCENE_SPIRAL_MS)
        spiral(canvas, &spare[0][0], s->t_ms);
    else
        loading(canvas, s->arc_q16, s->tag);
}

/** @brief The Outro: the nap, its last frame down the spiral, then a short ring that time alone fills. */
static void draw_outro(const stage_t *s, bool entered)
{
    static bool swallowed; /* spare holds the last frame of the nap */
    if (entered)
        swallowed = false;
    if (s->t_ms < SCENE_OUTRO_SLEEP_MS) {
        draw_nap(canvas, s->t_ms, s->meter, s->tag);
    } else if (s->t_ms < SCENE_OUTRO_SLEEP_MS + SCENE_SPIRAL_MS) {
        if (!swallowed)
            draw_nap(spare, SCENE_OUTRO_SLEEP_MS, s->meter, s->tag);
        swallowed = true;
        spiral(canvas, &spare[0][0], s->t_ms - SCENE_OUTRO_SLEEP_MS);
    } else {
        loading(canvas, scene_outro_ring_q16(s->t_ms), s->tag);
    }
}

/** @brief The Dance: the core draws it on each Flip and each input; the opening adds the hole's rim.
 *  @return the frame, or NULL when nothing changed */
static const uint8_t *draw_dance(const stage_t *s, const show_in_t *in, bool entered)
{
    static show_t show;
    static bool open; /* the Dance fills the screen */
    if (entered) {
        show = (show_t){0};
        /* The Song tag goes up on the LED sign before the first frame. */
        for (int i = 0; s->tag && i < 4 && s->tag[i]; ++i)
            show.tag[i] = s->tag[i];
        open = false;
        loading(*(show_fb_t *)loaded, 65535u, s->tag);
    }
    const bool changed = show_update_in(&show, canvas, s->beat ? &s->at : NULL, s->meter, in);
    if (!stage_dance_open(s)) {
        open_iris(spare, canvas, loaded, s->t_ms);
        return &spare[0][0];
    }
    /* The first frame after the opening goes out even without a Flip, to clear the rim. */
    const bool first = !open;
    open = true;
    return changed || first ? &canvas[0][0] : NULL;
}

/** @brief Draws what the stage asks for (see scene_draw.h). */
const uint8_t *scene_draw(const stage_t *stage, const show_in_t *in)
{
    static scene_t was = SCENE_DANCE;
    static uint32_t ready_ms; /* how far Ready's warm-up had come: the Hole swallows that pose */
    const bool entered = stage->scene != was;
    was = stage->scene;

    switch (stage->scene) {
    case SCENE_BEGIN:
        draw_begin(canvas, stage->t_ms);
        break;
    case SCENE_READY:
        draw_ready(canvas, stage->t_ms);
        ready_ms = stage->t_ms;
        break;
    case SCENE_HOLE:
        draw_hole(stage, entered, ready_ms);
        break;
    case SCENE_DANCE:
        return draw_dance(stage, in, entered);
    case SCENE_OUTRO:
        draw_outro(stage, entered);
        break;
    }
    return &canvas[0][0];
}
