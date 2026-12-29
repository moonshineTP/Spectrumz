---
title: Third-party notices
updated: 29-12-2026
tags: [spectrumz, licence]
---

# Third-party notices

Spectrumz uses libraries rather than hand-rolled code ([ADR 0005](docs/adr/0005-cubemx-project-libraries-first.md)). The table lists every third-party piece that ships in this repository or that the App loads at run time.

| Component | Licence | Where | How it arrives |
|---|---|---|---|
| STMicroelectronics BSP **Font12** glyphs (7 × 12), for the "Spectrumz" wordmark | BSD-3-Clause, © 2014 STMicroelectronics | `App/index.html` (inline SVG) | 9 glyphs redrawn as SVG rectangles; the notice sits in an SVG comment |
| [web-audio-beat-detector](https://github.com/chrisguttandin/web-audio-beat-detector) 8.2.39 | MIT | `App/js/convert.js` | loaded at run time from jsDelivr; not vendored |
| Six dance instrumentals by Kevin MacLeod, listed [below](#test-samples) | CC BY 4.0 | `Samples/L2-instrumental/` | test audio downloaded from incompetech.com |

The Board firmware (`Src/port/board/`) will add STM32CubeF4 HAL/BSP, FreeRTOS (MIT) and TouchGFX (ST Software License Agreement) through STM32CubeMX. Their notices travel with the generated project and will be listed here when it lands.

## Test samples

### Level 2: CC BY 4.0

"Casa Bossa Nova", "Devonshire Waltz Moderato", "Frost Waltz", "Glee Club Polka", "Samba Isobel" and "Starting Out Waltz Allegretto" by Kevin MacLeod ([incompetech.com](https://incompetech.com)), licensed under [Creative Commons: By Attribution 4.0](http://creativecommons.org/licenses/by/4.0/). The files outside `source/` are 45 s excerpts, re-encoded.

### Levels 3 and 4: songs

All rights to these recordings belong to their owners. Spectrumz claims none of them and has no licence to redistribute them, so their audio is not part of this repository (`.gitignore`).

| Level | Song | Artist | ℗ (recording owner) | Producer |
|---|---|---|---|---|
| 3 | Sẽ Quên Em Nhanh Thôi (feat. Rhymastic) | SOOBIN | 2025 SS LABEL | 2pillz |
| 3 | xương rồng (intro) | Dangrangto & DONAL | 2026 HIGHER DIMENSION | DONAL |
| 3 | Thu Đợi | Wren Evans & itsnk | 2025 Hon-No Label | Wren Evans, itsnk |
| 3 | Không Cần Lo Cho Tao | RPT MCK | 2026 AHR | fujibynight, Maiki |
| 3 | Người xoa dịu | Ân ngờ & Boum! | 2026 Yin Yang Media Co., Ltd. | Boum! |
| 3 | Nghe kể năm 90s | Ân ngờ, Suzie MK & Zer Nguyễn | 2024 Ân ngờ, exclusively distributed by MMUSIC Records | Zer Nguyễn |
| 3 | Hướng Dương | Changg | 2021 Fillinus, distributed by Universal Music Pte. Ltd. | Twink-T, Hoàng Anh, Naicon |
| 3 | Phóng Đổ Tim Em | Wren Evans & itsnk | 2023 monoX | Wren Evans, itsnk |
| 3 | Tò Te Tí | Wren Evans & itsnk | 2023 monoX | Wren Evans, itsnk |
| 3 | Có Chàng Trai Viết Lên Cây | Phan Mạnh Quỳnh | 2019 GALAXY ME., JSC | not listed |
| 4 | Ichizu (一途) | King Gnu | 2021 Sony Music Labels Inc. | Daiki Tsuneta |
| 4 | Sakayume (逆夢) | King Gnu | 2021 Sony Music Labels Inc. | not listed |
| 4 | Peace Sign | Kenshi Yonezu | 2017 Sony Music Entertainment (Japan) Inc. | Kenshi Yonezu |
| 4 | Lemon | Kenshi Yonezu | 2018 Sony Music Entertainment (Japan) Inc. | Kenshi Yonezu |
| 4 | Hana | Fujii Kaze | 2023 UNIVERSAL MUSIC LLC (UNIVERSAL SIGMA / HEHN RECORDS) | A. G. Cook |
| 4 | Matsuri | Fujii Kaze | 2022 UNIVERSAL MUSIC LLC (UNIVERSAL SIGMA / HEHN RECORDS) | Yaffle |

Owners are the ℗ lines of the iTunes Store Vietnam releases, and producers are the ones named in the Apple Music song credits. Both were read on 29-12-2026.

## BSD-3-Clause, for STMicroelectronics Font12

Copyright (c) 2014 STMicroelectronics.

Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
