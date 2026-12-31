/**
 * @file scene.c
 * @brief Pose of Begin, Ready and the Outro, and the Hole's ring arcs (see scene.h); integer math only.
 *
 * Ready's idle beat is exact, 104 beats per 60,000 ms, not a rounded 577 ms, so its 4/4 bar
 * (30,000/13 ms) and Begin's 3 s nod both fit SCENE_IDLE_PERIOD_MS a whole number of times.
 */
#include "scene.h"

#include "../art/damdam.h"

#define MS_PER_MIN 60000u
#define Z_ZOOM_TO 3 /* a flying z lands at the wordmark's zoom */

/* The layout numbers in scene.h follow from the art, the screen and each other. */
_Static_assert(SCENE_STAGE_W == SHOW_W, "ratios are of the 240 px screen width");
_Static_assert(SCENE_CAT_X == (SHOW_W - ART_W * SCENE_IDLE_ZOOM) / 2, "small cat is centred");
_Static_assert(SCENE_TITLE_Y * 5 == SHOW_H, "the title splits the screen 1 : 4");
_Static_assert(SCENE_CAT_TOP == (SHOW_H * 382 + 500) / 1000, "head top on the upper golden line");
_Static_assert(SCENE_CAT_FEET == SCENE_CAT_TOP + ART_H * SCENE_IDLE_ZOOM, "feet sit on the ground");
_Static_assert(SCENE_RIG_NUM * SHOW_ZOOM < SCENE_IDLE_ZOOM * SCENE_RIG_DEN, "Ready moves less than a Dance");
_Static_assert(SCENE_ZSLOT_W == SCENE_GLYPH_W * Z_ZOOM_TO && SCENE_ZSLOT_H == SCENE_GLYPH_H * Z_ZOOM_TO,
               "the z slot holds one glyph at the wordmark's zoom");
_Static_assert(SCENE_ZSLOT_Y == SCENE_TITLE_Y - SCENE_ZSLOT_H / 2, "the z slot is centred on the title");
_Static_assert(SCENE_Z_FLIGHT_MS < SCENE_Z_COUNT * SCENE_Z_PERIOD_MS, "a z lands before its index is reused");
_Static_assert(SCENE_NOD_DOWN <= ART_SLACK_DOWN * SCENE_IDLE_ZOOM && -SCENE_NOD_UP <= ART_SLACK_Y * SCENE_IDLE_ZOOM,
               "the nod stays inside the neck's slack");
_Static_assert(SCENE_NOD_DOWN * SHOW_ZOOM / SCENE_IDLE_ZOOM <= ART_SLACK_DOWN * SHOW_ZOOM, "so does the Outro's");
_Static_assert(SCENE_OUTRO_HOLE_MS > SCENE_SPIRAL_MS + SCENE_OUTRO_FULL_MS, "the Outro's ring has time to fill");
_Static_assert(SCENE_IDLE_PERIOD_MS % (SCENE_Z_COUNT * SCENE_Z_PERIOD_MS) == 0, "period holds whole z cycles");
_Static_assert(SCENE_IDLE_PERIOD_MS % SCENE_NOD_PERIOD_MS == 0, "period holds whole nods");
_Static_assert(SCENE_IDLE_PERIOD_MS * SCENE_IDLE_BPM % (MS_PER_MIN * SCENE_IDLE_METER) == 0,
               "period holds whole bars");

/** @brief Ready's light Hào Hứng at t_ms (< SCENE_IDLE_PERIOD_MS) on the synthetic 4/4 clock, in zoom-2 pixels. */
static show_rig_t warmup_rig(uint32_t t_ms)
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
    show_rig_t r = show_rig(&p, SCENE_IDLE_METER);
    /* Zoom 3 to zoom 2, and lighter; C division truncates toward zero, so the head stays inside the slack. */
    r.body.x = (int16_t)(r.body.x * SCENE_RIG_NUM / SCENE_RIG_DEN);
    r.body.y = (int16_t)(r.body.y * SCENE_RIG_NUM / SCENE_RIG_DEN);
    r.body.lean = (int16_t)(r.body.lean * SCENE_RIG_NUM / SCENE_RIG_DEN);
    r.head.x = (int16_t)(r.head.x * SCENE_RIG_NUM / SCENE_RIG_DEN);
    r.head.y = (int16_t)(r.head.y * SCENE_RIG_NUM / SCENE_RIG_DEN);
    return r;
}

/** @brief Smoothstep 3u^2 - 2u^3 for u = 0..256 in Q8: slow at both ends. */
static int32_t smooth_q8(int32_t u)
{
    return (3 * u * u - 2 * u * u * u / 256) / 256;
}

/** @brief Begin's nod at f_ms (< SCENE_NOD_PERIOD_MS): the body rests, the head sinks slowly, then lifts. */
static show_rig_t nod_rig(uint32_t f_ms)
{
    /* Progress through the droop, or through the lift after it, in Q8. */
    const bool droop = f_ms < SCENE_NOD_DROOP_MS;
    const uint32_t part = droop ? f_ms : f_ms - SCENE_NOD_DROOP_MS;
    const uint32_t len = droop ? SCENE_NOD_DROOP_MS : SCENE_NOD_PERIOD_MS - SCENE_NOD_DROOP_MS;
    const int32_t u = (int32_t)(part * 256u / len);
    /* Slow at both ends; the lift runs it backwards. */
    const int32_t e = smooth_q8(u);
    const int32_t down = droop ? e : 256 - e;
    show_rig_t r = {{0, 0, 0}, {0, 0, 0}};
    r.head.y = (int16_t)(SCENE_NOD_UP + (SCENE_NOD_DOWN - SCENE_NOD_UP) * down / 256);
    return r;
}

/** @brief One flying z, age_ms (0..SCENE_Z_FLIGHT_MS) after it left the head. */
static scene_z_t flying_z(uint32_t age_ms)
{
    /* Ease in, e = u^2 in Q8: it lingers at the head, then slips quickly into the title, so it
     * covers the wordmark's own z only for a moment. */
    const int32_t u = (int32_t)(age_ms * 256u / SCENE_Z_FLIGHT_MS);
    const int32_t e = u * u / 256;
    /* Quadratic Bezier in Q16 weights (a + b + c = 65536): head top, out right, up to the slot. */
    const int32_t a = (256 - e) * (256 - e), b = 2 * (256 - e) * e, c = e * e;
    scene_z_t z = {0, 0, 0, THEME_HOLLY, true};
    z.x = (int16_t)((a * SCENE_Z_FROM_X + b * SCENE_Z_VIA_X + c * SCENE_ZSLOT_X) / 65536);
    z.y = (int16_t)((a * SCENE_Z_FROM_Y + b * SCENE_Z_VIA_Y + c * SCENE_ZSLOT_Y) / 65536);
    /* It grows from x1 to the wordmark's x3 along the same ease. */
    z.zoom_q6 = (uint8_t)(64 + (Z_ZOOM_TO - 1) * 64 * e / 256);
    return z;
}

/** @brief Fills in a sleeping cat, t_ms into its sleep: the nod in zoom-2 pixels, and the z's. */
static void sleep_pose(scene_pose_t *pose, uint32_t t_ms)
{
    pose->rig = nod_rig(t_ms % SCENE_NOD_PERIOD_MS);
    /* The latest launches, newest first; z number k left the head at k * SCENE_Z_PERIOD_MS. */
    const uint32_t newest = t_ms / SCENE_Z_PERIOD_MS;
    for (uint32_t back = 0; back < SCENE_Z_COUNT && back <= newest; ++back) {
        const uint32_t k = newest - back, age = t_ms - k * SCENE_Z_PERIOD_MS;
        if (age <= SCENE_Z_FLIGHT_MS)
            pose->z[k % SCENE_Z_COUNT] = flying_z(age);
    }
}

/** @brief Pose of scene s at t_ms after it began (see scene.h). */
scene_pose_t scene_pose(scene_t s, uint32_t t_ms)
{
    /* Hole, Dance, and the Outro before the turn: rest rig, no z, no wordmark. */
    scene_pose_t pose = {0};
    for (int i = 0; i < SCENE_Z_COUNT; ++i)
        pose.z[i].slot = THEME_HOLLY;

    /* Ready is awake: the warm-up, and the whole wordmark. */
    if (s == SCENE_READY) {
        pose.rig = warmup_rig(t_ms % SCENE_IDLE_PERIOD_MS);
        pose.word_z = true;
    }

    /* Begin is asleep: the nod, and the wordmark's z waits for the first landing. */
    if (s == SCENE_BEGIN) {
        sleep_pose(&pose, t_ms);
        pose.word_z = t_ms >= SCENE_Z_FLIGHT_MS;
    }

    /* The Outro sleeps like Begin from the turn on, with the Dance's bigger cat: the nod grows
     * from zoom 2 to SHOW_ZOOM, and the z's leave from its higher head. */
    if (s == SCENE_OUTRO && t_ms >= SCENE_OUTRO_TURN_MS) {
        sleep_pose(&pose, t_ms - SCENE_OUTRO_TURN_MS);
        pose.rig.head.y = (int16_t)(pose.rig.head.y * SHOW_ZOOM / SCENE_IDLE_ZOOM);
        for (int i = 0; i < SCENE_Z_COUNT; ++i)
            if (pose.z[i].on)
                pose.z[i].y = (int16_t)(pose.z[i].y + SCENE_OUTRO_Z_DY);
    }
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

/** @brief The ring arc of the Outro's Hole in Q0.16 (see scene.h). */
uint16_t scene_outro_ring_q16(uint32_t t_ms)
{
    /* The ring shows after the spiral and is full SCENE_OUTRO_FULL_MS before the end. */
    const uint32_t from = SCENE_OUTRO_SLEEP_MS + SCENE_SPIRAL_MS, to = SCENE_OUTRO_MS - SCENE_OUTRO_FULL_MS;
    if (t_ms <= from)
        return 0;
    return t_ms >= to ? 65535u : (uint16_t)((t_ms - from) * 65535u / (to - from));
}

/** @brief How far the Outro's footer box has sunk, in Q8 (see scene.h). */
uint16_t scene_outro_sunk_q8(uint32_t t_ms)
{
    /* It stands until the cat turns, then sinks with the falling asleep. */
    if (t_ms <= SCENE_OUTRO_TURN_MS)
        return 0;
    const uint32_t part = t_ms - SCENE_OUTRO_TURN_MS;
    return part >= SCENE_OUTRO_SINK_MS ? 256u : (uint16_t)smooth_q8((int32_t)(part * 256u / SCENE_OUTRO_SINK_MS));
}

/** @brief The Scene that follows event e in Scene s (see scene.h). */
scene_t scene_next(scene_t s, scene_event_t e)
{
    switch (s) {
    case SCENE_BEGIN:
        /* Only a HELLO wakes the Board; everywhere else HELLO is a keep-alive. */
        return e == EV_HELLO ? SCENE_READY : s;
    case SCENE_READY:
        /* START opens the Hole; a lost Link puts the Board back to sleep. */
        return e == EV_START ? SCENE_HOLE : e == EV_SILENT ? SCENE_BEGIN : s;
    case SCENE_HOLE:
        /* Sound releases the Dance; Dừng cancels the load; a lost Link drops the stream. */
        return e == EV_PLAYING ? SCENE_DANCE : e == EV_STOP ? SCENE_READY
             : e == EV_SILENT ? SCENE_BEGIN : s;
    case SCENE_DANCE:
        /* The song ends and the cat goes to sleep, or Dừng cuts it short; a lost Link ends it after
         * the buffer has played out. */
        return e == EV_DONE ? SCENE_OUTRO : e == EV_STOP ? SCENE_READY
             : e == EV_SILENT ? SCENE_BEGIN : s;
    case SCENE_OUTRO:
        /* Time takes it to Ready; the next song or a lost Link does not wait for that. */
        return e == EV_OUTRO_DONE ? SCENE_READY : e == EV_START ? SCENE_HOLE
             : e == EV_SILENT ? SCENE_BEGIN : s;
    }
    return s;
}
