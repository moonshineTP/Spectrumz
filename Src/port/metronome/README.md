---
title: UC1 metronome demo
updated: 30-12-2026
tags: [spectrumz, board, demo, uc1]
---

# UC1 metronome demo

Firmware for the STM32F429I-DISC1 that shows UC1, Hưng's part, on the Board alone: the four Scenes and Dam Dam's Dances for the Meters 2 to 7. A script stands in for the App and a silent metronome stands in for the music, so it needs no Link and no speaker. The kit's USER button and gyroscope work on it.

This is a demo. The final Board firmware is the TouchGFX project of [ADR 0006](../../../docs/adr/0006-touchgfx-draws-dam-dam.md); it shares `Src/core/` and can take over `scene_machine.c` as it is. The Link, sound and Playout buffer belong to UC3 and are not here.

## What it plays

Begin once, then rounds of 114 s, one song of each Meter:

| Scene | Time | Event the script raises at its end |
|---|---|---|
| Begin | 6 s | `EV_HELLO` |
| Ready | 4 s | `EV_START` |
| Hole | 3 s (`SCENE_HOLE_MIN_MS`) | `EV_PLAYING` |
| Dance | 12 s | `EV_DONE`, back to Ready with the next song |

| Song | Meter | Tempo | Nodes in a bar |
|---|---|---|---|
| 1 | 2/4 | 100 BPM (120) | 2, Vô Tư |
| 2 | 3/4 | 90 BPM (60) | 3, Du Dương |
| 3 | 4/4 | 120 BPM (180) | 4, Hào Hứng |
| 4 | 5/4 | 100 BPM (100) | 5 = 3 + 2 |
| 5 | 6/8 | 150 BPM (120) | 6 = 3 + 3 |
| 6 | 7/8 | 140 BPM (105) | 7 = 2 + 2 + 3 |

The cat reaches one Node on every beat and follows a smooth curve to the next ([docs/scenes.md](../../../docs/scenes.md), "Dance path"). No button changes the Dance: the Meter alone fixes it. Tempos count beats, so 6/8 and 7/8 count eighth notes.

The tempos in brackets are those of `build.py --measure`. For songs 1, 2, 3 and 5 the Flip rule then gives exactly its floor of 6 per second, so a single missed Flip shows.

The green LED lights on every beat of a Dance, where the metronome would click. A red LED means the firmware faulted.

## What you can do to it

| Input | In Dance | Elsewhere |
|---|---|---|
| **USER button** (`PA0`, feature F7) | held for 1 s it stops the metronome and the cat; the next press, however short, plays on from the same beat. A shorter touch of a running song changes nothing | nothing |
| **Tilt** (gyroscope on `SPI5`, feature F8): turn the kit like a steering wheel | the cat leans the same way, up to 30°; past 20° it is startled | nothing |

When the held button stops the song, Dam Dam comes stiffly down to the ground at once, and 0.2 s later it glares. On the final Board an empty Playout buffer does the same after 1.0 s.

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

Earlier runs on the same kit still stand for what has not changed since:

| What | Limit | Measured |
|---|---|---|
| Tilt after 69 s at rest (F8), 29-12-2026 21:37 | no drift | 0.000° at most |
| Tilt to both sides, by hand, 30-12-2026 01:45 to 01:50 | | from 30° right to 16° left; the user saw nothing wrong |
| Tilt to the panel (F8) | 100 ms | 56 ms at worst when nudged; 168 ms once while turning to 30°. So the limit is not shown to hold; the user saw the delay and accepted it. The clock may have run on after the lean had come back before a frame took it, and it now stops there |
| N4 in use: 48 songs in a row, 576 s, with tilts of up to 30° and two pauses, 30-12-2026 01:55, commit `f7e77b9` | at least 6 | 6.000 at 90 and 120 BPM, 6.667 at 100; 0 of 3,584 Flips missed |
| USER button under its first rule, a press to pause, same run | 100 ms | 4 presses, 2 pauses, 2 resumes; 21 ms at worst |

In Renode, with this rule of the button: 10 holds made 10 pauses, 10 presses made 10 resumes, 10 touches of up to 0.95 s changed nothing, and a press in Begin did nothing. The slowest answer came 53 ms after the hold's 1 s or the press's first contact, and no Flip was missed. The cat fell and glared as described. Still to do by hand on the kit: the same holds, presses and touches of USER.

`demo_stats` in `main.c` holds these numbers; `build.py` prints its address. Read it while the demo runs:

```
STM32_Programmer_CLI -c port=SWD mode=HOTPLUG -r32 <address> 240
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
