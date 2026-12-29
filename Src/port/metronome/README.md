---
title: UC1 metronome demo
updated: 29-12-2026
tags: [spectrumz, board, demo, uc1]
---

# UC1 metronome demo

Firmware for the STM32F429I-DISC1 that shows UC1, Hưng's part, on the Board alone: the four Scenes and Dam Dam's three Dances. A script stands in for the App and a silent metronome stands in for the music, so it needs no Link, no button and no speaker.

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

The green LED blinks on every beat of a Dance. A red LED means the firmware faulted.

## Build and flash

You need the STM32Cube_FW_F4 package and STM32CubeIDE; `build.py` uses ST's files where they are. Give both folders as arguments, or set `CUBE_F4_DIR` and `CUBEIDE_DIR`:

```
python Src/port/metronome/build.py --cube <STM32Cube_FW_F4 folder> --ide <STM32CubeIDE folder>
```

Then, with the Board's ST-LINK cable plugged in:

```
STM32_Programmer_CLI -c port=SWD -w Src/port/metronome/build/metronome.bin 0x08000000 -v -rst
```

`python Src/port/metronome/build.py --test` checks the scene machine and the script on the PC with `gcc`.

## Measured Flips

On the Board, 29-12-2026, `--measure` build, seven Dances in a row:

| Tempo | Dances | Flips | Time | Flips per second | Missed | Longest Flip |
|---|---|---|---|---|---|---|
| 60 BPM | 2 | 144 | 24 s | 6.000 | 0 | 169 ms |
| 120 BPM | 3 | 216 | 36 s | 6.000 | 0 | 183 ms |
| 180 BPM | 2 | 144 | 24 s | 6.000 | 0 | 184 ms |

Criterion N4, at least 6 a second, holds at all three. The slowest drawings are the Hole's spiral, 58 ms, and the first frames of a Dance, while the hole opens, 71 ms; Begin and Ready take 12 ms.

`demo_stats` in `main.c` counts, for each tempo, the Flips that reached the panel. `build.py` prints its address. Build with `--measure`, flash `build/metronome_measure.bin`, let one round pass, then read:

```
STM32_Programmer_CLI -c port=SWD mode=HOTPLUG -r32 <address> 108
```

The words are `magic`, then per song `bpm, dances, ms, flips, missed, worst_gap_ms`, then frames and slowest drawing time per scene. Flips per second is `flips * 1000 / ms`; criterion N4 holds when it is at least 6 and `missed` is 0.

## Files

| File | Holds |
|---|---|
| `scene_machine.{h,c}` | which Scene follows which event ([docs/scenes.md](../../../docs/scenes.md)) |
| `demo.{h,c}` | the script and the metronome |
| `scene_draw.{h,c}` | the L8 drawing of the four Scenes |
| `main.c` | Board bring-up, main loop, `demo_stats` |
| `gen_text.py`, `text_vi.h` | the Vietnamese lines as bitmaps, since BSP fonts are ASCII only |
| `test_demo.c` | the PC test |
