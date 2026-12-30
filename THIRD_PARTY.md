---
title: Third-party notices
updated: 31-12-2026
tags: [spectrumz, licence]
---

# Third-party notices

Spectrumz uses libraries rather than hand-rolled code ([ADR 0005](Docs/adr/0005-cubemx-project-libraries-first.md)). The table lists every third-party piece that ships in this repository or that the App loads at run time.

| Component | Licence | Where | How it arrives |
|---|---|---|---|
| STMicroelectronics BSP **Font12** glyphs (7 × 12), for the "Spectrumz" wordmark and the LCD mirror's text | BSD-3-Clause, © 2014 STMicroelectronics | `App/index.html` (inline SVG), `App/js/font12.js` (glyph table) | the wordmark's 9 glyphs as SVG rectangles, and the table the LCD mirror draws with; each file carries the notice |
| Five Vietnamese text lines rendered in Arial Bold 13 px (Monotype) | bitmaps of the rendered lines only; no font file or glyph table is included | `App/js/text_vi.js`, `Src/port/board/Core/Inc/text_vi.h` | baked once to 1-bit rows, because Font12 has no Vietnamese accents |
| [web-audio-beat-detector](https://github.com/chrisguttandin/web-audio-beat-detector) 8.2.39 | MIT | `App/js/convert.js` | loaded at run time from jsDelivr; not vendored |
| Six dance instrumentals by Kevin MacLeod, listed [below](#test-samples) | CC BY 4.0 | `Samples/L2-instrumental/` | test audio downloaded from incompetech.com |
| Ten Vietnamese vocal tracks by Linh Hương Linux, listed [below](#test-samples) | CC0 1.0 and CC BY 4.0 | `Samples/L3-vietsong/` | test audio downloaded from Internet Archive |
| Six non-English vocal tracks, listed [below](#test-samples) | CC BY 3.0 and CC BY-SA 3.0 | `Samples/L4-worldsong/` | test audio downloaded from Jamendo |

The Board firmware (`Src/port/board/`) carries these parts of STM32Cube FW_F4 1.28.3, copied by STM32CubeMX or by hand and left unchanged; each part keeps its licence file or the notice in its file headers:

| Component | Licence | Where |
|---|---|---|
| STM32F4xx HAL driver, © STMicroelectronics | BSD-3-Clause | `Src/port/board/Drivers/STM32F4xx_HAL_Driver/` |
| STM32F429I-Discovery BSP, its LCD and gyroscope drivers, and fonts, © STMicroelectronics | BSD-3-Clause | `Src/port/board/Drivers/BSP/`, `Src/port/board/Utilities/Fonts/` |
| CMSIS core, © Arm, and the STM32F4xx device files, © STMicroelectronics | Apache-2.0 | `Src/port/board/Drivers/CMSIS/` |
| FreeRTOS kernel 10.3.1, © Amazon.com, Inc. or its affiliates | MIT | `Src/port/board/Middlewares/Third_Party/FreeRTOS/Source/`; STM32CubeMX writes the project's settings to `Src/port/board/Core/Inc/FreeRTOSConfig.h` under the same licence |
| CMSIS-RTOS V2 wrapper for FreeRTOS, © Arm, portions © STMicroelectronics | Apache-2.0 | `Src/port/board/Middlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS_V2/` |

TouchGFX (ST Software License Agreement) is not in the project yet; it will be listed here when it lands.

## Test samples

### Level 2: CC BY 4.0

"Casa Bossa Nova", "Devonshire Waltz Moderato", "Frost Waltz", "Glee Club Polka", "Samba Isobel" and "Starting Out Waltz Allegretto" by Kevin MacLeod ([incompetech.com](https://incompetech.com)), licensed under [Creative Commons: By Attribution 4.0](http://creativecommons.org/licenses/by/4.0/). The files outside `source/` are 45 s excerpts, re-encoded.

### Level 3: Vietnamese vocal (CC0 1.0 and CC BY 4.0)

All ten tracks are by Linh Hương Linux, published in the Internet Archive prior-art vault under the licence shown per track. The files outside `source/` are 45 s excerpts from 30 s, re-encoded and therefore modified. For CC BY 4.0 tracks, attribution is given below and the modified excerpts remain under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/); CC0 tracks are offered under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/) with credit retained.

| Song | Style | Licence | Source |
|---|---|---|---|
| Trang Sách Cũ | V-Pop ballad, female vocal | CC BY 4.0 | [lh26-voc-0001](https://archive.org/details/linhhuong-prior-art-lh26-voc-0001) |
| Chủ Nhật Hóa Người Lạ | V-Pop ballad, female vocal | CC BY 4.0 | [lh26-voc-0010](https://archive.org/details/linhhuong-prior-art-lh26-voc-0010) |
| Bên Em Nhưng Anh Nhớ Ai | 2-Step / UK garage sad-pop | CC0 1.0 | [lh26-pop-1002](https://archive.org/details/linhhuong-prior-art-lh26-pop-1002) |
| Quán Nhỏ Đêm Mưa | slow vocal jazz ballad | CC0 1.0 | [lh27-jazz-1001](https://archive.org/details/linhhuong-prior-art-lh27-jazz-1001) |
| Cà Phê Sáng Phố Cổ | bossa nova jazz | CC0 1.0 | [lh27-jazz-1002](https://archive.org/details/linhhuong-prior-art-lh27-jazz-1002) |
| Đèn Vàng Góc Phố | midnight swing jazz, male vocal | CC0 1.0 | [lh27-jazz-1005](https://archive.org/details/linhhuong-prior-art-lh27-jazz-1005) |
| Ánh Nến Đêm Đông | winter Christmas ballad | CC0 1.0 | [lh26-xmas-1002](https://archive.org/details/linhhuong-prior-art-lh26-xmas-1002) |
| Mở Cửa Đón Xuân Sang | spring pop | CC0 1.0 | [lh27-spring-1001](https://archive.org/details/linhhuong-prior-art-lh27-spring-1001) |
| Pháo Hoa Đêm Giao Thừa | synth-pop | CC0 1.0 | [lh27-spring-1002](https://archive.org/details/linhhuong-prior-art-lh27-spring-1002) |
| Gió Mùa Đông Bắc Về | acoustic indie-pop duet | CC0 1.0 | [lh27-spring-1003](https://archive.org/details/linhhuong-prior-art-lh27-spring-1003) |

### Level 4: non-English vocal (CC BY 3.0 and CC BY-SA 3.0)

All six tracks come from Jamendo under the licence shown per track. The files outside `source/` are 45 s excerpts from 30 s, re-encoded and therefore modified. Excerpts of CC BY 3.0 tracks remain under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/); excerpts of CC BY-SA 3.0 tracks are shared under [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/).

| Song | Artist | Language and style | Licence | Source |
|---|---|---|---|---|
| personne a part moi | Udigrudi | French, indie rock | CC BY 3.0 | [1237273](https://www.jamendo.com/track/1237273) |
| En tu mente | Loon Attic | Spanish, rock/pop | CC BY-SA 3.0 | [74363](https://www.jamendo.com/track/74363) |
| CHANTAGEM_EMOCIONAL [Qualidade Alta] | GRUPO SEQUENCIAL | Portuguese, pop/samba | CC BY 3.0 | [1397387](https://www.jamendo.com/track/1397387) |
| 3376 ft STUF - 日曜日 | SMOKESEMPAI 3376 | Japanese, hip-hop/trap | CC BY-SA 3.0 | [1719037](https://www.jamendo.com/track/1719037) |
| Icarus Part 2. (이카루스) | NABAN | Korean, heavy metal | CC BY-SA 3.0 | [1548588](https://www.jamendo.com/track/1548588) |
| Образование (remastered) | Russian Rednecks | Russian, punk / industrial / country | CC BY 3.0 | [1386589](https://www.jamendo.com/track/1386589) |

## BSD-3-Clause, for STMicroelectronics Font12

Copyright (c) 2014 STMicroelectronics.

Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
