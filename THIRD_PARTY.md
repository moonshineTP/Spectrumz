---
title: Third-party notices
updated: 29-12-2026
tags: [spectrumz, licence]
---

# Third-party notices

Spectrumz uses libraries rather than hand-rolled code ([ADR 0005](docs/adr/0005-cubemx-project-libraries-first.md)). The table lists every third-party piece that ships in this repository or that the App loads at run time.

| Component | Licence | Where | How it arrives |
|---|---|---|---|
| STMicroelectronics BSP **Font12** glyphs (7 × 12), for the "Spectrumz" wordmark and the LCD mirror's text | BSD-3-Clause, © 2014 STMicroelectronics | `App/index.html` (inline SVG), `App/js/font12.js` (glyph table) | the wordmark's 9 glyphs as SVG rectangles, and the table the LCD mirror draws with; each file carries the notice |
| Five Vietnamese text lines rendered in Arial Bold 13 px (Monotype) | bitmaps of the rendered lines only; no font file or glyph table is included | `App/js/text_vi.js`, `Src/port/metronome/text_vi.h` | baked once to 1-bit rows, because Font12 has no Vietnamese accents |
| [web-audio-beat-detector](https://github.com/chrisguttandin/web-audio-beat-detector) 8.2.39 | MIT | `App/js/convert.js` | loaded at run time from jsDelivr; not vendored |

The Board firmware (`Src/port/board/`) will add STM32CubeF4 HAL/BSP, FreeRTOS (MIT) and TouchGFX (ST Software License Agreement) through STM32CubeMX. Their notices travel with the generated project and will be listed here when it lands.

## BSD-3-Clause, for STMicroelectronics Font12

Copyright (c) 2014 STMicroelectronics.

Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
