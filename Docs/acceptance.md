---
title: Acceptance record
updated: 31-12-2026
owner: Phạm Lâm Tùng (UC4)
tags: [spectrumz, uc4, acceptance, measurement]
---

# Acceptance record

The one place for measured numbers. `README.md` and the reports take theirs from here. The criteria N1 to N6 come from the specification (`Report/spec`, chapter 2), F7 and F8 from its table of functions.

Three rules keep this page honest:

1. A row says **pass** only with a number, a time and the commit it was measured on.
2. What was not measured says **not measured**. Nobody rounds it up to "pass".
3. The Virtual Board and Renode are named as such. They never stand in for the kit.

## Criteria

| Id | Limit | On the PC, the Virtual Board or Renode | On the real kit | Verdict |
|---|---|---|---|---|
| **N1** beat tracking | F ≥ 0.80 within ±70 ms | click tracks: 0.991 to 0.994 on 8 of 8; built-in songs: 1.000 on 6 of 6; real voices over planted drums: F ≥ 0.80 on 88 of 112, half of them slower than 90 BPM | does not need the kit | the team's gate: **28 of 30 songs of `Samples` pass**; Frost Waltz and Obrazovanie fail. The detector learnt from the 22 real songs: 20 of them pass, 18 when all 22 are hidden (below) |
| **N2** no gaps | 0 Underruns in 10 minutes | songs of 32 s: 0 Underruns; 10 minutes: | songs of 10 s, by script: 0 Underruns, but one of three lost 768 samples to a line error before the fix of 18:03; 31-12-2026, 4 s by script, on both firmwares: 88,200 of 88,200 samples, 0 Underruns, 0 damaged frames; 10 minutes: | **not measured** over 10 minutes |
| **N3** picture and sound | Flip 0 within ±40 ms of the click | | | **not measured** |
| **N4** smooth | ≥ 6 Flips a second | Renode, `528a8a6`: 6.00 at the least, 0 missed | 30-12-2026 17:34, `08d6edf`: 6.000 at the least, 0 of 558 missed | **pass**; repeat on the final image |
| **N5** one cable | one USB cable powers, programs and streams | | 31-12-2026: the amplifier plays from the same cable; the kit's supply stays at 2.92 V during a tone | works; the current is **not measured** |
| **N6** start of sound | 3.0 to 3.5 s after Play | | by script, from START to the first moving Play position: 3.03 s on 30-12-2026 17:42, 3.02 s on 31-12-2026 on both firmwares | passes by the counter; **not timed** at the speaker |
| **F7** USER button | ≤ 100 ms; 20 presses give 10 pauses and 10 resumes | Renode, `08d6edf`: 39 ms at worst, 10 and 10 | 30-12-2026 02:49, `c656f3f`: 37 ms at worst in 10 presses, 5 pauses and 5 resumes; 31-12-2026, `469e137`: works by hand, not counted | time passes; 20 presses by hand **not done** |
| **F8** tilt | ≤ 100 ms; no drift in 60 s | Renode, `528a8a6`: 88 ms at worst | 56 ms when nudged, **168 ms once** on a turn to 30°; 0.000° after 69 s at rest | drift passes; the time limit is **not shown to hold** |
| Sample clock | within 200 ppm of 22,050 Hz | TIM7 at 90 MHz / 4,082 gives 22,048 Hz: −90 ppm, calculated | 22,047 and 22,048 samples a second, over 4 s each | agrees; **too short to judge**, because 1 ms of timing error in 4 s is already 250 ppm |
| 5 V current of the amplifier | < 100 mA (UM1670, 7.4) | calculated for an 8 Ω speaker with the knob fully up: 98 mA for a full-scale sine, 59 mA in the loudest 100 ms of 24 songs | | **not measured**: no ammeter |

Times are +07.

## Which firmware the kit runs

| Firmware | On the real kit | What is known there |
|---|---|---|
| `8258037`, `main` with FreeRTOS and volume 26, built by STM32CubeIDE | **in the kit now** (31-12-2026 12:22) | the image read back from Flash equals the built one, 88,968 B; the Link test on this image: **not run yet** |
| `7c1dcc5`, the same source of the firmware, built by script | from 31-12-2026 before 11:38 | the Link test passes, with 0 Underruns and 0 audio errors; the worst refill takes 6,885 cycles. The team listened and accepts the sound |
| `469e137`, the same with volume 24 | from 31-12-2026 11:24 | the same Link results. Heard by the team: louder, no buzz with the knob at 75 %; the USER button and the tilt work |
| `7193376`, without FreeRTOS, volume 12 | until then | the numbers of 30-12-2026 and of 31-12-2026 before 11:24; the team heard songs through the speaker |

A number belongs to the firmware it was measured on. The times of N4, F7 and F8 above come from the oldest one and have to be measured again, because three tasks now share the CPU that one loop had for itself. By hand, the button and the tilt already work on the new one. The refill of the sound did not get slower: 6,885 cycles against 6,881.

## Sound on the kit

Measured on 31-12-2026 at 11:15 with `Src/physical/kit.py`, firmware `7193376`:

| What | Result |
|---|---|
| Signal path | the amplifier hangs on PA5 (P2-21), and the coupling capacitor is there |
| 440 Hz tone at ±98 codes | 155 mV peak to peak on PA5, 140 mV expected |
| Refill of one half buffer | 6,881 cycles at worst, 38 µs of the 11.6 ms allowed |
| Restarts of the DAC | 0 in 98,026 half buffers |

So no sample is lost and none is late. What the team heard was too quiet, with a buzz that grows with the knob and when a hand comes near the amplifier.

**Volume and noise.** The volume constant was 12 of 256, to protect the kit's 5 V pin. The DAC then used ±96 of its ±2,048 codes. Rounding to so few steps leaves 47.3 dB for a full-scale sine, where the full range gives 74.0 dB. A song is quieter than that sine, so it keeps about 50.3 dB plus its level in dBFS. The 22 real songs have a median level of −16.8 dBFS:

| Volume constant | Full-scale sine | 22 real songs, median | Quietest song | Quiet passages, median |
|---|---|---|---|---|
| 256, full range | 74.0 dB | 60.2 dB | 49.6 dB | |
| 12, in `7193376` | 47.3 dB | 33.6 dB | 23.0 dB | 29.6 dB |

These are calculated from the line in `refill()` that scales the samples, not measured at the speaker.

**The fix.** The constant is now 26, the most that the 5 V pin allows with an 8 Ω speaker, and the App sends the kit its own mix of the song (`App/js/master.js`): the bass under 300 Hz, which a 0.5 W speaker cannot sound, goes out, and the rest is raised under a limiter. The Beat map, the download and the Virtual Board keep the song as it was. Calculated above 300 Hz, on whole songs:

| Songs | Louder by | Signal to rounding noise, before | after |
|---|---|---|---|
| 22 real songs, median | 16.5 dB | 29.4 dB | 46.2 dB |
| 6 built-in songs, median | 11.8 dB | 27.5 dB | 39.9 dB |

The team heard volume 24 first: louder, and **no buzz with the knob at 75 %**. It then asked for more level, and accepts the sound at 26. The larger signal stands further above anything the wires pick up before the knob, which fits, and is no proof of where the buzz came from. The loudness in dB was not measured.

## N1 on real music

### The gate

The team set this gate on 31-12-2026, before the detector was finished: every song of `Samples` needs F ≥ 0.4, a song in 2/4, 3/4 or 4/4 needs F ≥ 0.8, and a song in 6/8 needs F ≥ 0.6.

The beats of level 1 are exact. Nobody has marked the beats of the 22 real songs. Their reference is the answer of a published tracker, Beat This! 1.1.0 (checkpoint `final0`, MIT licence), run once on a PC and stored in the `truth/` folder of each level. **On those songs F is the agreement with that tracker.** On the 8 songs of level 1 the tracker itself scores 0.970 to 1.000. It is not used for Downbeats, because it found them on only 13 of 64 planted songs.

The Meter of level 2 is the genre in `Samples/MANIFEST.md`. For levels 3 and 4 it is what the tracker reads in at least two thirds of its bars. It does not agree with itself on "Pháo Hoa Đêm Giao Thừa" and "Icarus", so these two only have to reach the floor of 0.4, and passing it does not mean that their Meter is right.

Measured in Chrome on 31-12-2026 at 12:19, on the 45 s clips:

| Song | Meter | Needs | App tempo | F | Downbeat F | Same answer | Gate |
|---|---|---|---|---|---|---|---|
| metro-2-2-92bpm | 2/2 | 0.4 | 92.0 | 0.99 | 0.99 | 2/3 | pass |
| metro-2-4-112bpm | 2/4 | 0.8 | 112.0 | 0.99 | 1.00 | 3/3 | pass |
| metro-3-4-96bpm | 3/4 | 0.8 | 96.0 | 0.99 | 1.00 | 3/3 | pass |
| metro-3-8-150bpm | 3/8 | 0.4 | 150.0 | 0.99 | 0.99 | 3/3 | pass |
| metro-4-4-120bpm | 4/4 | 0.8 | 120.0 | 0.99 | 1.00 | 3/3 | pass |
| metro-5-4-108bpm | 5/4 | 0.4 | 108.0 | 0.99 | 0.97 | 3/3 | pass |
| metro-6-8-104bpm | 6/8 | 0.6 | 104.0 | 0.99 | 1.00 | 3/3 | pass |
| metro-7-8-168bpm | 7/8 | 0.4 | 168.0 | 0.99 | 1.00 | 3/3 | pass |
| casa-bossa-nova | 4/4 | 0.8 | 116.0 | 1.00 | – | 3/3 | pass |
| devonshire-waltz-moderato | 3/4 | 0.8 | 93.0 | 0.99 | – | 2/3 | pass |
| frost-waltz | 3/4 | 0.8 | 65.9 | 0.40 | – | 0/3 | **FAIL** |
| glee-club-polka | 2/4 | 0.8 | 116.0 | 0.99 | – | 3/3 | pass |
| samba-isobel | 2/4 | 0.8 | 95.0 | 1.00 | – | 3/3 | pass |
| starting-out-waltz-allegretto | 3/4 | 0.8 | 97.0 | 0.99 | – | 2/3 | pass |
| 01-trang-sach-cu | 4/4 | 0.8 | 75.0 | 1.00 | – | 3/3 | pass |
| 02-chu-nhat-hoa-nguoi-la | 4/4 | 0.8 | 67.9 | 1.00 | – | 2/3 | pass |
| 03-ben-em-nhung-anh-nho-ai | 4/4 | 0.8 | 121.5 | 1.00 | – | 2/3 | pass |
| 04-quan-nho-dem-mua | 4/4 | 0.8 | 75.5 | 1.00 | – | 3/3 | pass |
| 05-ca-phe-sang-pho-co | 4/4 | 0.8 | 102.0 | 1.00 | – | 3/3 | pass |
| 06-den-vang-goc-pho | 4/4 | 0.8 | 99.1 | 0.97 | – | 3/3 | pass |
| 07-anh-nen-dem-dong | 4/4 | 0.8 | 75.6 | 1.00 | – | 3/3 | pass |
| 08-mo-cua-don-xuan-sang | 4/4 | 0.8 | 116.7 | 1.00 | – | 2/3 | pass |
| 09-phao-hoa-dem-giao-thua | unknown | 0.4 | 110.8 | 0.91 | – | 1/3 | pass |
| 10-gio-mua-dong-bac-ve | 4/4 | 0.8 | 99.2 | 0.97 | – | 1/3 | pass |
| 01-personne-a-part-moi-udigrudi | 4/4 | 0.8 | 168.2 | 1.00 | – | 0/3 | pass |
| 02-en-tu-mente-loon-attic | 4/4 | 0.8 | 135.0 | 0.96 | – | 3/3 | pass |
| 03-chantagem-emocional-grupo-sequencial | 4/4 | 0.8 | 135.0 | 1.00 | – | 3/3 | pass |
| 04-3376-ft-stuf-smokesempai-3376 | 4/4 | 0.8 | 65.0 | 1.00 | – | 3/3 | pass |
| 05-icarus-part-2-naban | unknown | 0.4 | 132.2 | 0.64 | – | 2/3 | pass |
| 06-obrazovanie-russian-rednecks | 4/4 | 0.8 | 58.8 | 0.56 | – | 1/3 | **FAIL** |

**How much of this is learning by heart.** The detector ranks tempi with 28 weights, and all 22 real songs were among the songs they were learnt from. So 20 of 22 is a fit. These are the honest numbers beside it:

| Real songs that meet the gate | |
|---|---|
| Fitted, as the App ships | 20 of 22 |
| Each song hidden in turn | 19 of 22 |
| All 22 hidden at once | 18 of 22 |
| The detector before this one, on the same page | 10 of 22 |

The other songs it learnt from are 96 planted songs, 70 drum tracks, the level 1 and built-in songs, and 42 clips of 16 songs that belong to a team member and are not in the repository. The settings were chosen while the scores of the 22 songs were in view, which favours all four numbers a little.

**The two that fail.** Frost Waltz is soft piano and strings, and its beats have no strike in either band. Obrazovanie is read at half its tempo.

### Songs with planted drums

Everything above 250 Hz is a real song. The drums and the bass are ours, so beats and Downbeats are known to the sample.

| Planted drums | F ≥ 0.80 from 92 BPM | F ≥ 0.80 under 90 BPM | Meter right | Downbeat F ≥ 0.80 |
|---|---|---|---|---|
| 4/4 every beat | 8/8 | 8/8 | 16/16 | 16/16 |
| 4/4 pushed | 8/8 | 8/8 | 14/16 | 14/16 |
| 4/4 bass off the beat | 0/8 | 1/8 | 8/16 | 1/16 |
| 4/4 without a snare | 6/8 | 4/8 | 16/16 | 10/16 |
| 3/4 waltz | 5/8 | 8/8 | 15/16 | 12/16 |
| 2/4 polka | 8/8 | 8/8 | 16/16 | 16/16 |
| 6/8 in two | 8/8 | 8/8 | 16/16 | 16/16 |
| **all** | 43/56 | 45/56 | 101/112 | 85/112 |

**A bass line that plays only between the beats is the known weak spot**: 1 of 16, where the detector before had 7 of 16. On its own exam, 96 songs from 92 to 176 BPM, the detector before reached 93 and this one reaches 77. It gained the songs that the library cannot read: under 90 BPM it went from 0 to 45 of 56, and in 3/4 from 0 to 13 of 16.

### Same song, changed on purpose

The App analyses each song three more times: the first two thirds at 0.94 times the speed, the last two thirds at 1.06 times, and the middle two thirds as they are. Beats, tempo and Meter have to change by exactly that much. Two answers that both reach F ≥ 0.80 agree to at least F = 0.50 within ±140 ms, whatever the true beats are, so a lower agreement proves that one of them fails N1. This needs no reference at all: 3 of 22 real songs contradict themselves, where it was 6 before.

### How to run it again

Start `python -m http.server 8000` in the root of the repository and open `http://localhost:8000/App/tests/bench.html`. It takes about a minute. `?seed=11` plants other drums. No answer leaks into the detector: `findBeats()` receives the samples of the song and nothing else.

### What the high scores mean

The built-in songs and the click tracks have a clean hit on every beat. Their F of 0.99 to 1.00 shows that the parts work together, and it says nothing about real music.

### Tempo against the source's own figure

Read in the App on 31-12-2026 at 12:19. The figures of the sources are descriptions, not measurements, so this shows where to look and is no score.

| Vietnamese song (L3) | Source | App | |
|---|---|---|---|
| 01 Trang Sách Cũ | 72 | 75.0 | 4 % off |
| 02 Chủ Nhật Hóa Người Lạ | 128 | 67.9 | differs |
| 03 Bên Em Nhưng Anh Nhớ Ai | 122 | 121.5 | agrees |
| 04 Quán Nhỏ Đêm Mưa | 82 | 75.5 | 8 % off |
| 05 Cà Phê Sáng Phố Cổ | 102 | 102.0 | agrees |
| 06 Đèn Vàng Góc Phố | 99 | 99.1 | agrees |
| 07 Ánh Nến Đêm Đông | 76 | 75.6 | agrees |
| 08 Mở Cửa Đón Xuân Sang | 118 | 116.7 | agrees within 1.5 % |
| 09 Pháo Hoa Đêm Giao Thừa | 112 | 110.8 | agrees within 1.5 % |
| 10 Gió Mùa Đông Bắc Về | 96 | 99.2 | 3 % off |

Six of ten agree within 1.5 %. For the instrumentals of level 2 it is four of six: 116.0, 116.0, 95.0 and 93.0 BPM against the composer's 116, 116, 95 and 93. Before, it was two of six.

## N3 from a 240 fps video

One video frame is 4.17 ms. Count from the frame where the first beat dot turns red to the frame where the click starts; + means the sound comes later. The LCD itself needs up to 16 ms to show a new picture, and that is inside the limit.

| Downbeat | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | mean | worst |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| frames | | | | | | | | | | | | |
| ms | | | | | | | | | | | | |

## Log

One line per measurement: time, who, what, commit, result, where the evidence is.

| Time (+07) | Who | What | Commit | Result | Evidence |
|---|---|---|---|---|---|
| 30-12-2026 17:34 | host session | N4 and drawing time on the kit | `08d6edf` | 558 Flips, 0 missed; Dance 13 ms at worst | `demo_stats` over SWD |
| 30-12-2026 17:42 | MVP session | Link and start of sound on the kit, by script | build of 17:42, PR 8 | HELLO_ACK within 3.7 ms, sound after 3.03 s, 0 Underruns | PR 8 |
| 30-12-2026 18:03 | MVP session | one 10 s song with the line-error fix | PR 8 | 220,500 of 220,500 samples, 0 CRC errors | PR 8 |
| 30-12-2026 18:25 | host session | tempo of ten L3 songs | `a955c5f` | five agree with their source | the table above |
| 31-12-2026 11:03 | Sanitizer session | N1 on 22 real songs and 96 planted ones | PR #10, before `findPhase()` | 13 of 22 contradict themselves; F ≥ 0.80 on 53 of 96 | superseded by the line of 12:19 |
| 31-12-2026 11:13 | host session | rounding noise on 22 real songs | `8e3775d` | 33.6 dB in the median at volume 12 | the table above |
| 31-12-2026 11:15 | sound session | Link, wiring and tone on the kit | `7193376` | all checks pass: 88,200 samples, 0 Underruns, 0 damaged frames; sound 3.02 s after START | `kit.py link --tone`, `kit.py wiring` |
| 31-12-2026 11:17 | Sanitizer session | the same, with `findPhase()` | PR #10 | 6 of 22 contradict themselves; F ≥ 0.80 on 93 of 96 | superseded by the line of 12:19 |
| 31-12-2026 11:24 | sound session | the FreeRTOS firmware on the kit for the first time | `469e137` | nothing fails: 88,200 samples, 0 Underruns, 0 damaged frames, sound 3.02 s after START, HELLO_ACK within 3.3 ms | `kit.py link --tone` |
| 31-12-2026 12:19 | Sanitizer session | the gate on 30 songs, 112 planted songs | PR #12 | 28 of 30 pass; 18 of 22 real songs with all of them hidden | the tables above |
| 31-12-2026 12:22 | host session | `main` flashed to the kit | `8258037` | verified, and the image read back is the same byte for byte | SHA-256 `8bd6f770…` |
| 31-12-2026 12:25 | host session | the gate once more, on another run of the page | PR #12 | the same 28 of 30, and every F the same | `App/tests/bench.html` |
