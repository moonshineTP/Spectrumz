---
title: UC1 metronome demo
updated: 29-12-2026
tags: [spectrumz, board, demo, uc1]
---

# UC1 metronome demo

Firmware for the STM32F429I-DISC1 that shows UC1, Hưng's part, on the Board alone: the four Scenes and Dam Dam's three Dances. A script stands in for the App and a silent metronome stands in for the music, so it needs no Link and no speaker. The kit's USER button and gyroscope work on it.

This is a demo. The final Board firmware is the TouchGFX project of [ADR 0006](../../../docs/adr/0006-touchgfx-draws-dam-dam.md); it shares `Src/core/` and can take over `scene_machine.c` as it is. The Link, sound and Playout buffer belong to UC3 and are not here.

## What it plays

Begin once, then rounds of 57 s:

| Scene | Time | Event the script raises at its end |
|---|---|---|
| Begin | 6 s | `EV_HELLO` |
| Ready | 4 s | `EV_START` |
| Hole | 3 s (`SCENE_HOLE_MIN_MS`) | `EV_PLAYING` |
| Dance | 12 s | `EV_DONE`, back to Ready with the next song |

| Song | Meter | Tempo | Dance |
|---|---|---|---|
| 1 | 2/4 | 100 BPM (120) | Vô Tư |
| 2 | 3/4 | 90 BPM (60) | Du Dương |
| 3 | 4/4 | 120 BPM (180) | Hào Hứng |

The tempos in brackets are those of `build.py --measure`: the ones where the Flip rule gives exactly its floor of 6 per second, so a single missed Flip shows.

The green LED lights on every beat of a Dance, where the metronome would click. A red LED means the firmware faulted.

## What you can do to it

| Input | In Dance | Elsewhere |
|---|---|---|
| **USER button** (`PA0`, feature F7) | one press stops the metronome and the cat, the next one plays on from the same beat | nothing |
| **Tilt** (gyroscope on `SPI5`, feature F8): turn the kit like a steering wheel | the cat leans the same way, up to 30°; past 20° it is startled | nothing |

A song that stands still for more than 1.2 s makes Dam Dam go stiff, hang its head and glare. Here only a pause can cause that; on the final Board an empty Playout buffer can as well.

Let the kit rest for one second after start-up: that second gives the gyroscope its zero. If the kit moves meanwhile, the second starts again. A gyroscope knows how fast the kit turns, not how far, so the angle leaks back to upright within a few seconds.

`io.c` holds both inputs. Its two stubs belong to UC3: the speaker is the green LED, and the Link is the script. The pause has no message to the App here either.

## Build and flash

You need the STM32Cube_FW_F4 package and STM32CubeIDE; `build.py` uses ST's files where they are. Give both folders as arguments, or set `CUBE_F4_DIR` and `CUBEIDE_DIR`:

```
python Src/port/metronome/build.py --cube <STM32Cube_FW_F4 folder> --ide <STM32CubeIDE folder>
```

Options, which can be combined; each adds its name to `metronome`:

| Option | Effect |
|---|---|
| `--measure` | the tempos in brackets above |
| `--hold-dance` | stays in Dance, one song after the other, to try or measure the inputs |
| `--stub-gyro` | takes the turn rate from `io_stub_rate_mdps` in RAM, for a machine without the sensor |

Then, with the Board's ST-LINK cable plugged in:

```
STM32_Programmer_CLI -c port=SWD -w Src/port/metronome/build/metronome.bin 0x08000000 -v -rst
```

`python Src/port/metronome/build.py --test` checks the scene machine, the script and the pause on the PC with `gcc`.

## Measured on the Board, 29-12-2026

All on one kit, ST-LINK serial `0670FF53…1519`, gyroscope I3G4250D (`0xD3`). Its flash, backed up at 21:36, still held the image written at 21:21 byte for byte, so the earlier run was on it too.

| What | Limit | 21:19, first image | 21:37, faster drawing |
|---|---|---|---|
| Flips per second at 60, 120 and 180 BPM (N4) | at least 6 | 6.000 each | 6.000 each |
| Flips missed, seven songs in a row | 0 | 0 of 504 | 0 of 504 |
| Slowest drawing: the Hole's spiral | | 58 ms | 34 ms |
| Slowest drawing: the Dance's opening | | 71 ms | 23 ms |
| Slowest drawing: an open Dance | | | 9 ms |
| Tilt after 69 s at rest (F8) | no drift | | 0.000° at most |
| Tilt to the panel (F8), nudged by hand | 100 ms | | 56 ms at worst |

The first image is commit `1bc9a72`; the second is from before the smaller cat and the pause. In Renode, on this version: a press in Begin does nothing, a press in Dance takes effect 21 ms after its first contact, the cat is calm 0.8 s into the pause and glares at 1.5 s, and the next press plays on with no Flip missed. Still to do on the kit with this version: tilt to both sides, N4 while tilting, and 20 presses of USER.

`demo_stats` in `main.c` holds these numbers; `build.py` prints its address. Read it while the demo runs:

```
STM32_Programmer_CLI -c port=SWD mode=HOTPLUG -r32 <address> 168
```

The words are, in order: `magic`; for each song `bpm, dances, ms, flips, missed, worst_gap_ms`; then frames and slowest drawing time for Begin, Ready, Hole, Dance and the opening; then the inputs, each named in `main.c`. Flips per second is `flips * 1000 / ms`.

## Files

| File | Holds |
|---|---|
| `scene_machine.{h,c}` | which Scene follows which event ([docs/scenes.md](../../../docs/scenes.md)) |
| `demo.{h,c}` | the script, the metronome and its pause |
| `io.{h,c}` | USER button, gyroscope, and the stubs for the speaker and the Link |
| `scene_draw.{h,c}` | the L8 drawing of the four Scenes |
| `main.c` | Board bring-up, main loop, `demo_stats` |
| `gen_text.py`, `text_vi.h` | the Vietnamese lines as bitmaps, since BSP fonts are ASCII only |
| `test_demo.c` | the PC test |
