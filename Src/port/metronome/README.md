---
title: UC1 metronome demo
updated: 30-12-2026
tags: [spectrumz, board, demo, uc1]
---

# UC1 metronome demo

Firmware for the STM32F429I-DISC1 that shows UC1, Hưng's part, on the Board alone: the five Scenes and Dam Dam's Dances for the Meters 2 to 7. A script stands in for the App and a silent metronome stands in for the music, so it needs no Link and no speaker. The kit's USER button and gyroscope work on it.

This is a demo. The final Board firmware is the TouchGFX project of [ADR 0006](../../../Docs/adr/0006-touchgfx-draws-dam-dam.md); it shares `Src/core/` and can take over `scene_machine.c` as it is.

The product is built from the same sources: there the App directs the Scenes and the kit plays the song ([board project](../board/README.md)). The define `STAGE_DEMO` makes the demo of it, and `build.py` sets it unless `--live` is given.

## What it plays

Begin once, then rounds of 135.6 s, one song of each Meter:

| Scene | Time | Event the script raises at its end |
|---|---|---|
| Begin | 6 s | `EV_HELLO` |
| Ready | 4 s | `EV_START` |
| Hole | 3 s (`SCENE_HOLE_MIN_MS`) | `EV_PLAYING` |
| Dance | 12 s | `EV_DONE` |
| Outro | 3.6 s (`SCENE_OUTRO_MS`) | `EV_OUTRO_DONE`, back to Ready with the next song |

| Song | Meter | Tempo | Nodes in a bar | Song tag |
|---|---|---|---|---|
| 1 | 2/4 | 100 BPM (120) | 2, Vô Tư | FUNK |
| 2 | 3/4 | 90 BPM (60) | 3, Du Dương | RAY |
| 3 | 4/4 | 120 BPM (180) | 4, Hào Hứng | PURR |
| 4 | 5/4 | 100 BPM (100) | 5 = 3 + 2 | LILY |
| 5 | 6/8 | 150 BPM (120) | 6 = 3 + 3 | SEA |
| 6 | 7/8 | 140 BPM (105) | 7 = 2 + 2 + 3 | ROSE |

The cat reaches one Node on every beat and follows a smooth curve to the next ([Docs/scenes.md](../../../Docs/scenes.md), "Dance path"). No button changes the Dance: the Meter alone fixes it. Tempos count beats, so 6/8 and 7/8 count eighth notes.

The Song tag shows above the loading ring, before the Dance and at the end of the Outro. It is the word the App gives its own built-in song of the same Meter, and an App test keeps the two alike.

The tempos in brackets are those of `build.py --measure`. For songs 1, 2, 3 and 5 the Flip rule then gives exactly its floor of 6 per second, so a single missed Flip shows.

The green LED lights on every beat of a Dance, where the metronome would click. A red LED means the firmware faulted.

## What you can do to it

| Input | In Dance | Elsewhere |
|---|---|---|
| **USER button** (`PA0`, feature F7) | one press stops the metronome and the cat at once, the next one plays on from the same beat; how long the button stays down makes no difference | nothing |
| **Tilt** (gyroscope on `SPI5`, feature F8): turn the kit like a steering wheel | the cat leans the same way, up to 30°; past 20° it is startled | nothing |

A song that stands still for 1.0 s brings Dam Dam stiffly down to the ground, and from 1.2 s it glares. Here only a pause can cause that; on the final Board an empty Playout buffer can as well.

Let the kit rest for one second after start-up: that second gives the gyroscope its zero. If the kit moves meanwhile, the second starts again. A gyroscope knows how fast the kit turns, not how far, so the angle leaks back to upright within a few seconds.

`io.c` holds both inputs. Without an App there is no sound and no Link: the green LED shows the beat, and the script moves the Scenes.

## Build and flash

In STM32CubeIDE, import [`Src/port/board`](../board/README.md): `main()`, the clock and the interrupts come from its CubeMX project, and this folder is linked into it. From the command line, `build.py` compiles the same sources with CubeIDE's compiler; give CubeIDE's folder, or set `CUBEIDE_DIR`:

```
python Src/port/metronome/build.py --ide <STM32CubeIDE folder>
```

Options, which can be combined; each adds its name to `metronome`:

| Option | Effect |
|---|---|
| `--live` | the product instead of the demo, as CubeIDE builds it; not with the next two |
| `--measure` | the tempos in brackets above |
| `--hold-dance` | stays in Dance, one song after the other, to try or measure the inputs |
| `--stub-gyro` | takes the turn rate from `io_stub_rate_mdps` in RAM, for a machine without the sensor |

Then, with the Board's ST-LINK cable plugged in:

```
STM32_Programmer_CLI -c port=SWD -w Src/port/metronome/build/metronome.bin 0x08000000 -v -rst
```

`python Src/port/metronome/build.py --test` checks the scene machine, the script and the pause on the PC with `gcc`.

## Measured on the Board

All on one kit, ST-LINK serial `0670FF53…1519`, gyroscope I3G4250D (`0xD3`). Last run: 30-12-2026 02:02 +07, `--measure --hold-dance`, one song of each Meter.

| What | Limit | 30-12-2026 02:02, one Node per beat |
|---|---|---|
| Flips per second (N4), Meters 2, 3, 4 and 6 at 120, 60, 180 and 120 BPM | at least 6 | 6.000 each |
| Flips per second, Meters 5 and 7 at 100 and 105 BPM | at least 6 | 6.667 and 7.000 |
| Flips missed, six songs in a row | 0 | 0 of 452 |
| Slowest drawing: an open Dance | | 10 ms |
| Slowest drawing: the Dance's opening | | 23 ms |
| Slowest drawing: the Hole's spiral | | 34 ms |

With the Outro and the LED sign, 30-12-2026 17:34 +07, plain demo build of `08d6edf`, one song of each Meter: 0 Flips missed; slowest drawing 13 ms for an open Dance, 27 ms for its opening, 34 ms for the spirals of the Hole and of the Outro.

Earlier runs on the same kit still stand for what has not changed since:

| What | Limit | Measured |
|---|---|---|
| Tilt after 69 s at rest (F8), 29-12-2026 21:37 | no drift | 0.000° at most |
| Tilt to both sides, by hand, 30-12-2026 01:45 to 01:50 | | from 30° right to 16° left; the user saw nothing wrong |
| Tilt to the panel (F8) | 100 ms | 56 ms at worst when nudged; 168 ms once while turning to 30°. So the limit is not shown to hold; the user saw the delay and accepted it. The clock may have run on after the lean had come back before a frame took it, and it now stops there |
| N4 in use, 30-12-2026 01:55, commit `f7e77b9`: 48 songs in a row, 576 s, with tilts of up to 30° and two pauses | at least 6 | 6.000 at 90 and 120 BPM, 6.667 at 100; 0 of 3,584 Flips missed |
| USER button, by hand, same run | 100 ms | 4 presses, 2 pauses, 2 resumes; 21 ms at worst |

In Renode, 30-12-2026 02:39 +07: a press in Begin does nothing; in Dance 20 presses with bouncing edges made 10 pauses and 10 resumes, each within 21 ms of the first contact, and holding the button changed nothing. The cat glared between 1.20 s and 1.24 s after the press. Still to do by hand on the kit: 20 presses of USER on this image.

`screen_stats` in `screen_stats.c` holds these numbers; `build.py` prints its address. Read it while the demo runs:

```
STM32_Programmer_CLI -c port=SWD mode=HOTPLUG -r32 <address> 248
```

The words are, in order: `magic`; for each song `bpm, dances, ms, flips, missed, worst_gap_ms`; then frames, and then slowest drawing times, for Begin, Ready, Hole, Dance, Outro and the opening; then the inputs, each named in `screen_stats.c`. Flips per second is `flips * 1000 / ms`.

## Files

| File | Holds |
|---|---|
| `scene_machine.{h,c}` | which Scene follows which event ([Docs/scenes.md](../../../Docs/scenes.md)) |
| `demo.{h,c}` | the script, the metronome and its pause |
| `io.{h,c}` | USER button, gyroscope, green LED |
| `scene_draw.{h,c}` | the L8 drawing of the five Scenes |
| `stage.h` | what the screen has to show now, whoever decides it |
| `stage_demo.c`, `stage_live.c` | the two that decide: this script, or the App over the Link |
| `panel.{h,c}` | the LCD as one call: show this frame |
| `screen.{h,c}` | one turn of the screen task: ask the stage, draw, show |
| `screen_stats.{h,c}` | the numbers read over SWD: Flips a second, drawing times, input delays |
| `gen_text.py`, `text_vi.h` | the Vietnamese lines as bitmaps, since BSP fonts are ASCII only |
| `test_demo.c` | the PC test |
