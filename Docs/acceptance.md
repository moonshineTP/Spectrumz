---
title: Acceptance record
updated: 30-12-2026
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
| **N1** beat tracking | F ≥ 0.80 within ±70 ms | click tracks: 0.991 to 0.994 on 8 of 8 (`Samples/MANIFEST.md`) | does not need the kit | click tracks pass; real music **not measured** |
| **N2** no gaps | 0 Underruns in 10 minutes | songs of 32 s: 0 Underruns; 10 minutes: | songs of 10 s, by script: 0 Underruns, but one of three lost 768 samples to a line error before the fix of 18:03; 10 minutes: | **not measured** over 10 minutes |
| **N3** picture and sound | Flip 0 within ±40 ms of the click | | | **not measured** |
| **N4** smooth | ≥ 6 Flips a second | Renode, `528a8a6`: 6.00 at the least, 0 missed | 30-12-2026 17:34, `08d6edf`: 6.000 at the least, 0 of 558 missed | **pass**; repeat on the final image |
| **N5** one cable | one USB cable powers, programs and streams | | | by design; **not seen** with the amplifier on |
| **N6** start of sound | 3.0 to 3.5 s after Play | | 30-12-2026 17:42, by script: 3.03 s from START to the first moving Play position | passes by the counter; **not heard** yet |
| **F7** USER button | ≤ 100 ms; 20 presses give 10 pauses and 10 resumes | Renode, `08d6edf`: 39 ms at worst, 10 and 10 | 30-12-2026 02:49, `c656f3f`: 37 ms at worst in 10 presses, 5 pauses and 5 resumes | time passes; 20 presses by hand **not done** |
| **F8** tilt | ≤ 100 ms; no drift in 60 s | Renode, `528a8a6`: 88 ms at worst | 56 ms when nudged, **168 ms once** on a turn to 30°; 0.000° after 69 s at rest | drift passes; the time limit is **not shown to hold** |
| Sample clock | within 200 ppm of 22,050 Hz | TIM7 at 90 MHz / 4,082 gives 22,048 Hz: −90 ppm, calculated | | by design; **not measured** |
| 5 V current of the amplifier | < 100 mA (UM1670, 7.4) | | | **not measured**: no ammeter |

Times are +07. On the real kit the Link has run with scripts in place of the App (PR 8). The App in Chrome has not driven it yet, and no sound has gone through a speaker.

## N1 on real music

The scorer is the App's "Kiểm bám nhịp" card. It compares all the App's Beat marks with all the marks of the reference, so the reference has to cover the **whole** clip. With only the first 30 s of a 45 s clip marked, even perfect marks score 0.78 and fail.

| Song | App tempo | Reference by | F | Verdict |
|---|---|---|---|---|
| Casa Bossa Nova (L2) | 116.2 | | | |
| Cà Phê Sáng Phố Cổ (L3) | 102.0 | | | |
| Quán Nhỏ Đêm Mưa (L3) | 151.0 | | | |

The third song is there on purpose: its source says 82 BPM, so the App is probably wrong. A set of easy songs only would prove nothing.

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
