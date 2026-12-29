/**
 * @file scene.c
 * @brief Pose of the Begin and Ready scenes and the Hole's ring arc (see scene.h); integer math only.
 *
 * Numbers lifted from the Board session's approved preview (.tmp/board-scenes/scene.c). One change:
 * the idle beat is exact, 54 beats per 60,000 ms, not a rounded 1,111 ms, so the 3/4 bar
 * (10,000/3 ms) and the 3 s z cycle meet every SCENE_IDLE_PERIOD_MS.
 */
#include "scene.h"

#include "../art/damdam.h"

#define MS_PER_MIN 60000u
#define Z_ZOOM_TO 3 /* the flying z lands at the wordmark's zoom */

/* The layout numbers in scene.h follow from the art, the screen and each other. */
_Static_assert(SCENE_STAGE_W == SHOW_W, "ratios are of the 240 px screen width");
_Static_assert(SCENE_CAT_X == (SHOW_W - ART_W * SCENE_IDLE_ZOOM) / 2, "small cat is centred");
_Static_assert(SCENE_CAT_FEET == SCENE_CAT_TOP + ART_H * SCENE_IDLE_ZOOM, "feet sit on the ground");
_Static_assert(SCENE_RIG_NUM * SHOW_ZOOM == SCENE_IDLE_ZOOM * SCENE_RIG_DEN, "rig scale = zoom ratio");
_Static_assert(SCENE_ZSLOT_W == SCENE_GLYPH_W * Z_ZOOM_TO && SCENE_ZSLOT_H == SCENE_GLYPH_H * Z_ZOOM_TO,
               "the z slot holds one glyph at the wordmark's zoom");
_Static_assert(SCENE_ZSLOT_Y == SCENE_GOLD_Y - SCENE_ZSLOT_H / 2, "wordmark centred on the golden line");
_Static_assert(SCENE_Z_FLIGHT_MS <= SCENE_Z_PERIOD_MS, "a flight ends before the next one");
_Static_assert(SCENE_IDLE_PERIOD_MS % SCENE_Z_PERIOD_MS == 0, "period holds whole z cycles");
_Static_assert(SCENE_IDLE_PERIOD_MS * SCENE_IDLE_BPM % (MS_PER_MIN * SCENE_IDLE_METER) == 0,
               "period holds whole bars");

/** @brief Du Dương at t_ms (< SCENE_IDLE_PERIOD_MS) on the synthetic 3/4 clock, in zoom-2 pixels. */
static show_rig_t idle_rig(uint32_t t_ms)
{
    /* Beats elapsed = t_ms * BPM / 60,000, exactly: whole beats and the remainder as the phase. */
    uint32_t q = t_ms * SCENE_IDLE_BPM;
    beat_pos_t p = {0};
    p.beat = q / MS_PER_MIN;
    p.count = (int32_t)p.beat;
    p.flips = MS_PER_MIN;
    p.flip = q % MS_PER_MIN;
    p.bar_beat = (uint8_t)(p.beat % SCENE_IDLE_METER);
    p.phase_q16 = (uint16_t)(((uint64_t)p.flip << 16) / p.flips);
    show_rig_t r = show_rig(show_dance(SCENE_IDLE_METER), &p, SCENE_IDLE_METER);
    /* Zoom 3 to zoom 2; C division truncates toward zero, so the head stays inside the slack. */
    r.body.x = (int16_t)(r.body.x * SCENE_RIG_NUM / SCENE_RIG_DEN);
    r.body.y = (int16_t)(r.body.y * SCENE_RIG_NUM / SCENE_RIG_DEN);
    r.body.lean = (int16_t)(r.body.lean * SCENE_RIG_NUM / SCENE_RIG_DEN);
    r.head.x = (int16_t)(r.head.x * SCENE_RIG_NUM / SCENE_RIG_DEN);
    r.head.y = (int16_t)(r.head.y * SCENE_RIG_NUM / SCENE_RIG_DEN);
    return r;
}

/** @brief The flying z at f_ms (< SCENE_Z_PERIOD_MS) into its cycle: on for the closed flight [0, 1500]. */
static scene_z_t flying_z(uint32_t f_ms)
{
    /* Off between landing and the next take-off. */
    scene_z_t z = {0, 0, 0, THEME_HOLLY, false};
    if (f_ms > SCENE_Z_FLIGHT_MS)
        return z;
    /* Smoothstep ease in Q8: e = 3u^2 - 2u^3, so e = 0 at take-off and 256 on landing. */
    int32_t u = (int32_t)(f_ms * 256u / SCENE_Z_FLIGHT_MS);
    int32_t e = (3 * u * u - 2 * u * u * u / 256) / 256;
    /* Quadratic Bezier in Q16 weights (a + b + c = 65536): head top, out right, down to the slot. */
    int32_t a = (256 - e) * (256 - e), b = 2 * (256 - e) * e, c = e * e;
    z.x = (int16_t)((a * SCENE_Z_FROM_X + b * SCENE_Z_VIA_X + c * SCENE_ZSLOT_X) / 65536);
    z.y = (int16_t)((a * SCENE_Z_FROM_Y + b * SCENE_Z_VIA_Y + c * SCENE_ZSLOT_Y) / 65536);
    /* It grows from x1 to the wordmark's x3 along the same ease. */
    z.zoom_q6 = (uint8_t)(64 + (Z_ZOOM_TO - 1) * 64 * e / 256);
    z.on = true;
    return z;
}

/** @brief Pose of scene s at t_ms after it began (see scene.h). */
scene_pose_t scene_pose(scene_t s, uint32_t t_ms)
{
    /* Hole and Dance: rest rig, no z, no wordmark. */
    scene_pose_t pose = {0};
    pose.z.slot = THEME_HOLLY;
    if (s != SCENE_BEGIN && s != SCENE_READY)
        return pose;
    /* Both idle scenes sway; only Begin flies the z, and its wordmark waits for the first landing. */
    pose.rig = idle_rig(t_ms % SCENE_IDLE_PERIOD_MS);
    pose.word_z = s == SCENE_READY || t_ms >= SCENE_Z_FLIGHT_MS;
    if (s == SCENE_BEGIN)
        pose.z = flying_z(t_ms % SCENE_Z_PERIOD_MS);
    return pose;
}

/** @brief The Hole's ring arc in Q0.16 (see scene.h). */
uint16_t scene_ring_q16(uint32_t t_ms, uint32_t buffered, uint32_t cap)
{
    /* Each term saturates at 65535, the largest Q0.16 below 1.0. */
    uint32_t by_time = t_ms >= SCENE_HOLE_MIN_MS ? 65535u : t_ms * 65536u / SCENE_HOLE_MIN_MS;
    uint32_t by_fill = (cap == 0 || buffered >= cap)
                           ? 65535u : (uint32_t)(((uint64_t)buffered << 16) / cap);
    /* The arc waits for the slower of time and buffer. */
    return (uint16_t)(by_time < by_fill ? by_time : by_fill);
}
