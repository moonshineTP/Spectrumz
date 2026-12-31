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
| **N1** beat tracking | F ≥ 0.80 within ±70 ms | click tracks: 0.991 to 0.994 on 8 of 8; built-in songs: 1.000 on 6 of 6; real voices over planted drums: F ≥ 0.80 on 93 of 96 | does not need the kit | passes where the beats are known; on real music **6 of 22 songs are proved to fail in at least one run**, the rest are not proved either way (below) |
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
| `7c1dcc5`, with FreeRTOS and volume 26 | **in the kit now** (31-12-2026, read before 11:38) | the Link test passes, with 0 Underruns and 0 audio errors; the worst refill takes 6,885 cycles. The team listened and accepts the sound |
| `469e137`, the same with volume 24 | from 31-12-2026 11:24 | the same Link results. Heard by the team: louder, no buzz with the knob at 75 %; the USER button and the tilt work |
| `7193376`, without FreeRTOS, volume 12 | until then | the numbers of 30-12-2026 and of 31-12-2026 before 11:24; the team heard songs through the speaker |

A number belongs to the firmware it was measured on. The times of N4, F7 and F8 above come from the oldest one and have to be measured again, because three tasks now share the CPU that one loop had for itself. By hand, the button and the tilt already work on the new one. The refill of the sound did not get slower: 6,885 cycles against 6,881.

## Sound on the kit

Measured on 31-12-2026 at 11:15 with `Src/Physical/kit.py`, firmware `7193376`:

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

Nobody has marked the beats of the real songs, and nobody has to. Two measurements replace the marks. Both ran on the PC on 31-12-2026 at 11:17, on the 45 s clips of levels 2 to 4.

To run them again, start `python -m http.server 8000` in the root of the repository and open `http://localhost:8000/App/tests/bench.html`. It takes about a minute and prints the two tables below. The App does the first one by itself on every song it loads.

### Same song, changed on purpose

The App analyses each song three more times: the first two thirds at 0.94 times the speed, the last two thirds at 1.06 times, and the middle two thirds as they are. The beats, the tempo and the Meter have to change by exactly that much.

If two answers both reach F ≥ 0.80 against the true beats, then they agree with each other to at least F = 0.50 within ±140 ms, whatever the true beats are. An agreement under 0.50 therefore proves that one of the two answers fails N1.

| Song | Tempo | Meter | Same answer | Least agreement | Verdict |
|---|---|---|---|---|---|
| casa-bossa-nova | 116.2 | 4 | 3/3 | 0.93 | steady |
| glee-club-polka | 116.0 | ? | 3/3 | 1.00 | steady |
| samba-isobel | 152.3 | ? | 0/3 | 0.52 | tempo or Meter changes |
| devonshire-waltz-moderato | 124.1 | 4 | 3/3 | 1.00 | steady |
| frost-waltz | 115.9 | ? | 0/3 | 0.48 | contradicts itself: one answer fails N1 |
| starting-out-waltz-allegretto | 129.3 | 4 | 3/3 | 1.00 | steady |
| 01-trang-sach-cu | 150.0 | 4 | 3/3 | 0.99 | steady |
| 02-chu-nhat-hoa-nguoi-la | 90.9 | ? | 0/3 | 0.00 | contradicts itself: one answer fails N1 |
| 03-ben-em-nhung-anh-nho-ai | 121.5 | 4 | 2/3 | 1.00 | tempo or Meter changes |
| 04-quan-nho-dem-mua | 151.0 | 4 | 3/3 | 1.00 | steady |
| 05-ca-phe-sang-pho-co | 102.0 | 2 | 3/3 | 1.00 | steady |
| 06-den-vang-goc-pho | 99.1 | 4 | 2/3 | 1.00 | tempo or Meter changes |
| 07-anh-nen-dem-dong | 150.6 | ? | 2/3 | 0.68 | tempo or Meter changes |
| 08-mo-cua-don-xuan-sang | 116.7 | 4 | 2/3 | 0.00 | contradicts itself: one answer fails N1 |
| 09-phao-hoa-dem-giao-thua | 110.8 | 2 | 1/3 | 1.00 | tempo or Meter changes |
| 10-gio-mua-dong-bac-ve | 99.2 | 2 | 1/3 | 1.00 | tempo or Meter changes |
| 01-personne-a-part-moi-udigrudi | 96.3 | ? | 0/3 | 0.00 | contradicts itself: one answer fails N1 |
| 02-en-tu-mente-loon-attic | 135.0 | ? | 3/3 | 1.00 | steady |
| 03-chantagem-emocional-grupo-sequencial | 135.2 | 4 | 0/3 | 0.00 | contradicts itself: one answer fails N1 |
| 04-3376-ft-stuf-smokesempai-3376 | 130.0 | 4 | 2/3 | 0.85 | tempo or Meter changes |
| 05-icarus-part-2-naban | 132.2 | ? | 1/3 | 0.00 | contradicts itself: one answer fails N1 |
| 06-obrazovanie-russian-rednecks | 117.6 | ? | 1/3 | 0.50 | tempo or Meter changes |

6 of 22 songs contradict themselves, and 8 of 22 give the same answer each time. **The same answer is no proof of a right one.** Seven of those 8 have a tempo from their source, and only three agree with it: "Casa Bossa Nova", "Glee Club Polka" and "Cà Phê Sáng Phố Cổ". "Trang Sách Cũ" is steady at 150 BPM while its source says 72, "Quán Nhỏ Đêm Mưa" at 151 against 82, "Devonshire Waltz" at 124 against 93, and "Starting Out Waltz" at 129 against 138. Both waltzes are read in 4/4.

### Real voices over planted drums

Everything above 250 Hz is the real song. The drums and the bass are ours, so the beats are known to the sample. Whoever improves the detector tunes on one column and reports the other.

| Planted bass | Tempo right | F ≥ 0.80, voices to tune on | F ≥ 0.80, voices held out | Meter right |
|---|---|---|---|---|
| every beat | 16/16 | 8/8 | 8/8 | 16/16 |
| 1, 3 | 16/16 | 8/8 | 8/8 | 0/16 |
| 1, 2&, 3 | 16/16 | 8/8 | 8/8 | 9/16 |
| 1, 3& | 16/16 | 8/8 | 8/8 | 16/16 |
| 1, 1&, 3& | 16/16 | 7/8 | 7/8 | 14/16 |
| louder off the beat | 15/16 | 8/8 | 7/8 | 1/16 |
| **all** | 95/96 | 47/48 | 46/48 | 56/96 |

Every planted song has a snare on some beats, because most drum writing does. A song without any drum above the bass gives the detector no such help, and these numbers say nothing about it. The Meter is right on 56 of 96: with equal bass on beats 1 and 3 the App reads 2/4.

### What changed on 31-12-2026

The library hears under 240 Hz only, so a bass line between the beats pulled its first beat there. `findPhase()` in `App/js/tempo.js` now folds the whole song over one beat and takes the phase where bass and treble strike hardest together. Its weights were chosen on other planted songs, under half of the voices, and the page that gives these tables was not changed.

| | Before | After |
|---|---|---|
| Planted drums, F ≥ 0.80, all | 53 of 96 | 93 of 96 |
| Planted drums, F ≥ 0.80, voices held out | 28 of 48 | 46 of 48 |
| Bass as loud between the beats as on them | 0 of 32 | 29 of 32 |
| Real songs that contradict themselves | 13 of 22 | 6 of 22 |
| Real songs with the same answer each time | 4 of 22 | 8 of 22 |
| Built-in songs, largest distance from a true beat | 10.7 ms | 2.4 ms |

What is left is the tempo of slow songs and waltzes: the library answers 90 to 180 BPM only, so a song under 90 BPM cannot be read right.

### What the high scores mean

The built-in songs and the click tracks have a bass note on every beat, their loudest note on the Downbeat, and a tempo between 90 and 180 BPM. The detector assumes the same three things. Their F of 0.99 to 1.00 shows that the parts work together, and it says nothing about real music. No answer leaks into the detector: `findBeats()` receives the samples of the song and nothing else.

### Tempo against the source's own figure

Read in the App at `a955c5f`, 30-12-2026 18:25. The figures of the sources are descriptions, not measurements, so this shows where to look and is no score.

| Vietnamese song (L3) | Source | App | |
|---|---|---|---|
| 01 Trang Sách Cũ | 72 | 150.0 | about double |
| 02 Chủ Nhật Hóa Người Lạ | 128 | 90.9 | differs |
| 03 Bên Em Nhưng Anh Nhớ Ai | 122 | 121.5 | agrees |
| 04 Quán Nhỏ Đêm Mưa | 82 | 151.0 | differs |
| 05 Cà Phê Sáng Phố Cổ | 102 | 102.0 | agrees |
| 06 Đèn Vàng Góc Phố | 99 | 99.1 | agrees |
| 07 Ánh Nến Đêm Đông | 76 | 150.6 | about double |
| 08 Mở Cửa Đón Xuân Sang | 118 | 116.7 | agrees within 1.5 % |
| 09 Pháo Hoa Đêm Giao Thừa | 112 | 110.8 | agrees within 1.5 % |
| 10 Gió Mùa Đông Bắc Về | 96 | 99.2 | 3 % off |

Five of ten agree. For the instrumentals of level 2 it is two of six (`Samples/MANIFEST.md`).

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
| 31-12-2026 11:03 | Sanitizer session | N1 on 22 real songs and 96 planted ones | PR #10, before `findPhase()` | 13 of 22 contradict themselves; F ≥ 0.80 on 53 of 96 | the table of changes above |
| 31-12-2026 11:13 | host session | rounding noise on 22 real songs | `8e3775d` | 33.6 dB in the median at volume 12 | the table above |
| 31-12-2026 11:15 | sound session | Link, wiring and tone on the kit | `7193376` | all checks pass: 88,200 samples, 0 Underruns, 0 damaged frames; sound 3.02 s after START | `kit.py link --tone`, `kit.py wiring` |
| 31-12-2026 11:17 | Sanitizer session | the same, with `findPhase()` | PR #10 | 6 of 22 contradict themselves; F ≥ 0.80 on 93 of 96 | the two tables above |
| 31-12-2026 11:24 | sound session | the FreeRTOS firmware on the kit for the first time | `469e137` | nothing fails: 88,200 samples, 0 Underruns, 0 damaged frames, sound 3.02 s after START, HELLO_ACK within 3.3 ms | `kit.py link --tone` |
