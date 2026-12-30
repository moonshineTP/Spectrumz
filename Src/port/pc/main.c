/**
 * @file main.c
 * @brief PC port: an SDL2 window stands in for the LCD and SDL audio for the Speaker chain.
 *
 *   damdam [--wav FILE] [--beats FILE] [--bpm 120] [--offset 0] [--meter 4]
 *          [--seconds 30] [--scale 1] [--once]
 *
 * Without --wav it plays a click track whose Beat map is exact (high click on the
 * Downbeat). With --wav, the Beat map comes from --beats (one sample index per line, at
 * 22,050 Hz) or else a grid of --bpm starting at --offset seconds. --meter picks the
 * Dance: 2 Vô Tư, 3 Du Dương, 4 Hào Hứng, 0 unknown (Hào Hứng without accent).
 * Keys: Space pause, R restart, Esc quit. --once quits when the track ends.
 */
#include <SDL.h>

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beat.h"
#include "player.h"
#include "show.h"

#define FS 22050u        /* ADR 0003: 22.05 kHz, 16-bit mono */
#define AUDIO_BLOCK 512u /* samples per SDL callback, about 23 ms */
#define TAU 6.283185307179586

/* Dance names for the window title, by Meter (docs/scenes.md "Dance path"). */
static const char *const DANCE_NAMES[8] = {
    [0] = "Hào Hứng", [2] = "Vô Tư", [3] = "Du Dương", [4] = "Hào Hứng",
    [5] = "Du Dương + Vô Tư", [6] = "Du Dương hai chiều", [7] = "Vô Tư x2 + Du Dương",
};

typedef struct {
    const char *wav, *beats;
    double bpm, offset, seconds;
    int meter, scale, once;
} options_t;

typedef struct {
    int16_t *pcm; /* SDL-allocated */
    uint32_t length;
    uint32_t *marks;
    uint32_t count;
} track_t;

/** @brief Parses the command line into o; returns 0, or -1 after printing the problem. */
static int parse(int argc, char **argv, options_t *o)
{
    *o = (options_t){.bpm = 120, .seconds = 30, .meter = 4, .scale = 1};
    /* Flags take one value each, except --once. */
    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--once")) {
            o->once = 1;
            continue;
        }
        if (!v)
            return fprintf(stderr, "missing value for %s\n", a), -1;
        if (!strcmp(a, "--wav")) o->wav = v;
        else if (!strcmp(a, "--beats")) o->beats = v;
        else if (!strcmp(a, "--bpm")) o->bpm = atof(v);
        else if (!strcmp(a, "--offset")) o->offset = atof(v);
        else if (!strcmp(a, "--seconds")) o->seconds = atof(v);
        else if (!strcmp(a, "--meter")) o->meter = atoi(v);
        else if (!strcmp(a, "--scale")) o->scale = atoi(v);
        else return fprintf(stderr, "unknown option %s\n", a), -1;
        ++i;
    }
    /* Meter is 2, 3, 4 or 0 for unknown, as in the START frame. */
    bool meter_ok = o->meter == 0 || (o->meter >= 2 && o->meter <= 7);
    if (o->bpm <= 0 || o->seconds <= 0 || !meter_ok || o->scale < 1)
        return fprintf(stderr, "need --bpm > 0, --seconds > 0, --meter 0 or 2 to 7, --scale >= 1\n"), -1;
    return 0;
}

/** @brief Fills Beat marks every 60/bpm s from offset s, up to the track length. */
static bool grid_marks(track_t *t, double bpm, double offset)
{
    /* Count the marks that fit, then place each one by rounding. */
    double period = 60.0 * FS / bpm, start = offset > 0 ? offset * FS : 0;
    t->count = start < t->length ? (uint32_t)((t->length - 1 - start) / period) + 1 : 0;
    t->marks = malloc((t->count ? t->count : 1) * sizeof *t->marks);
    if (!t->marks)
        return false;
    for (uint32_t i = 0; i < t->count; ++i)
        t->marks[i] = (uint32_t)llround(start + i * period);
    return true;
}

/** @brief Builds a click track and its exact Beat map; the Downbeat click is an octave higher. */
static bool click_track(track_t *t, const options_t *o)
{
    t->length = (uint32_t)(o->seconds * FS);
    t->pcm = SDL_calloc(t->length, sizeof *t->pcm);
    if (!t->pcm || !grid_marks(t, o->bpm, 0))
        return false;
    /* A 40 ms decaying sine at every Beat mark; the first Downbeat is beat 0. */
    for (uint32_t i = 0; i < t->count; ++i) {
        bool down = o->meter && i % (uint32_t)o->meter == 0;
        double hz = down ? 1760.0 : 880.0;
        for (uint32_t s = 0; s < FS / 25 && t->marks[i] + s < t->length; ++s)
            t->pcm[t->marks[i] + s] = (int16_t)(12000.0 * exp(-(double)s / 200.0) * sin(TAU * hz * s / FS));
    }
    return true;
}

/** @brief Loads any WAV SDL can read, converted to 22,050 Hz 16-bit mono. */
static bool load_wav(track_t *t, const char *path)
{
    SDL_AudioSpec spec;
    Uint8 *buf;
    Uint32 len;
    SDL_AudioCVT cvt;
    /* Decode the file. */
    if (!SDL_LoadWAV(path, &spec, &buf, &len))
        return fprintf(stderr, "%s: %s\n", path, SDL_GetError()), false;
    /* Plan the conversion and give it a buffer big enough for every stage. */
    if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq, AUDIO_S16SYS, 1, FS) < 0 ||
        !(cvt.buf = SDL_malloc((size_t)len * (size_t)cvt.len_mult))) {
        SDL_FreeWAV(buf);
        return fprintf(stderr, "%s: %s\n", path, SDL_GetError()), false;
    }
    cvt.len = (int)len;
    memcpy(cvt.buf, buf, len);
    SDL_FreeWAV(buf);
    /* Convert in place; the result is the track's PCM. */
    if (SDL_ConvertAudio(&cvt) < 0)
        return fprintf(stderr, "%s: %s\n", path, SDL_GetError()), false;
    t->pcm = (int16_t *)cvt.buf;
    t->length = (uint32_t)cvt.len_cvt / sizeof(int16_t);
    return true;
}

/** @brief Loads Beat marks, one ascending sample index per line. */
static bool load_beats(track_t *t, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return perror(path), false;
    uint32_t cap = 256, n = 0;
    uint32_t *m = malloc(cap * sizeof *m);
    unsigned long v;
    /* Read until the file ends; reject a mark that does not ascend, grow as needed. */
    while (m && fscanf(f, "%lu", &v) == 1) {
        if (n && v <= m[n - 1]) {
            fprintf(stderr, "%s: Beat mark %lu does not ascend\n", path, v);
            free(m), m = NULL;
        } else if (n == cap) {
            uint32_t *g = realloc(m, (cap *= 2) * sizeof *m);
            if (!g)
                free(m);
            m = g;
        }
        if (m)
            m[n++] = (uint32_t)v;
    }
    fclose(f);
    t->marks = m;
    t->count = n;
    return m != NULL;
}

/** @brief SDL audio callback: the PC's audio context pulls PCM from the player. */
static void SDLCALL on_audio(void *user, Uint8 *stream, int len)
{
    player_fill(user, (int16_t *)stream, (uint32_t)len / sizeof(int16_t));
}

/** @brief Loads the track, opens audio and the window, and runs the show until quit. */
int main(int argc, char *argv[])
{
    options_t o;
    if (parse(argc, argv, &o))
        return 2;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO))
        return fprintf(stderr, "SDL_Init: %s\n", SDL_GetError()), 1;

    /* Track and Beat map: a WAV with given or grid marks, or the click track. */
    track_t t = {0};
    bool ok = o.wav ? load_wav(&t, o.wav) &&
                          (o.beats ? load_beats(&t, o.beats) : grid_marks(&t, o.bpm, o.offset))
                    : click_track(&t, &o);
    if (!ok)
        return 1;
    beat_map_t map = {t.marks, t.count, FS, (uint8_t)o.meter, 0};
    player_t player;
    player_init(&player, t.pcm, t.length);

    /* Audio device, window, renderer and the streaming texture that shows the framebuffer. */
    SDL_AudioSpec want = {.freq = FS, .format = AUDIO_S16SYS, .channels = 1,
                          .samples = AUDIO_BLOCK, .callback = on_audio, .userdata = &player};
    SDL_AudioSpec have;
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    SDL_Window *win = SDL_CreateWindow("Dam Dam (PC port)", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, SHOW_W * o.scale, SHOW_H * o.scale, 0);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : NULL;
    SDL_Texture *tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                               SDL_TEXTUREACCESS_STREAMING, SHOW_W, SHOW_H)
                           : NULL;
    if (!dev || !tex)
        return fprintf(stderr, "SDL setup: %s\n", SDL_GetError()), 1;
    SDL_RenderSetLogicalSize(ren, SHOW_W, SHOW_H);

    /* The Palette as opaque ARGB8888, for expanding the frame of Palette indices. */
    static show_fb_t fb;
    static uint32_t argb[SHOW_H][SHOW_W];
    uint32_t lut[SHOW_PALETTE_SIZE];
    for (int i = 0; i < SHOW_PALETTE_SIZE; ++i)
        lut[i] = 0xFF000000u | show_palette[i];

    show_t show = {0};
    uint32_t cursor = 0, redraws = 0, titled = UINT32_MAX;
    bool running = true, paused = false;
    const char *dance = DANCE_NAMES[map.meter];
    SDL_PauseAudioDevice(dev, 0);

    while (running) {
        /* Keys: Esc quits, Space pauses, R restarts with the audio context locked. */
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT || (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE)) {
                running = false;
            } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_SPACE) {
                paused = !paused;
                SDL_PauseAudioDevice(dev, paused);
            } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_r) {
                SDL_LockAudioDevice(dev);
                player_seek(&player, 0);
                SDL_UnlockAudioDevice(dev);
            }
        }

        /* Play position = hand-off index minus what still waits in the SDL buffer. */
        uint32_t sent = player_position(&player);
        uint32_t heard = sent > have.samples ? sent - have.samples : 0;
        beat_pos_t bp;
        bool in_map = beat_locate(&map, heard, &cursor, &bp);

        /* On a Flip: expand the framebuffer into the texture, retitle once per beat. */
        if (show_update(&show, fb, in_map ? &bp : NULL, map.meter)) {
            ++redraws;
            for (int r = 0; r < SHOW_H; ++r)
                for (int c = 0; c < SHOW_W; ++c)
                    argb[r][c] = lut[fb[r][c]];
            SDL_UpdateTexture(tex, NULL, argb, sizeof argb[0]);
            if (in_map && bp.beat != titled) {
                char title[128];
                titled = bp.beat;
                snprintf(title, sizeof title, "Dam Dam | %s | beat %u | bar %u/%u | k=%u | %.1f BPM",
                         dance, (unsigned)bp.beat, (unsigned)bp.bar_beat + 1, (unsigned)map.meter,
                         (unsigned)bp.flips, 60.0 * FS / (map.marks[bp.beat + 1] - map.marks[bp.beat]));
                SDL_SetWindowTitle(win, title);
            }
        }
        /* Present every loop; vsync paces it. */
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        SDL_Delay(1);
        if (o.once && sent >= t.length)
            running = false;
    }

    /* Report and release. */
    printf("%s: played %u of %u samples, %u Beat marks, %u redraws\n", dance,
           (unsigned)player_position(&player), (unsigned)t.length, (unsigned)t.count, (unsigned)redraws);
    SDL_CloseAudioDevice(dev);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_free(t.pcm);
    free(t.marks);
    SDL_Quit();
    return 0;
}
