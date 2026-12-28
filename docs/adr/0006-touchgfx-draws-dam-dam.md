---
status: accepted
date: 28-12-2026
tags: [adr, display, course]
---

# TouchGFX draws Dam Dam on the Board

The Board firmware is a TouchGFX project built from the STM32F429I-DISCO Rev E template, because IT4210 chapter 6 (p38–54) teaches exactly that, and the team rule is that the firmware follows the slides ([course map](../course-map.md)). The template brings LTDC, SDRAM, DMA2D, the ILI9341 set-up and FreeRTOS (CMSIS-OS2) already configured; CubeMX then adds USART1, the DAC, TIM7 and their DMA.

## Considered options

- Drive the LTDC directly in L8 mode through ST's BSP, reusing `show.c`'s rasteriser: fastest, and already working on the PC, but outside the slides for the display. Rejected by the team on 28-12-2026.

## Consequences

- Dam Dam is two TouchGFX `Image` widgets, head and body, exported from `Src/art/` as PNGs. The View moves them at each Flip in `handleTickEvent()`; the Model gets Beat phase by calling `beat_locate` and `show_rig` from `Src/core/` (ch.6 p46–47).
- `show.c`'s L8 rasteriser and Palette stay for the PC preview only. On the Board, per-row lean has no TouchGFX equivalent, so `show_place` shifts both images by half the lean, the mean of the PC's shear over the body. The head-minus-body offset stays inside the art's slack, so the neck stays closed, and Du Dương keeps most of its sway (body ±10 px instead of ±4). Rotating the body with a TextureMapper was rejected for the viva: resampling smears the hand-drawn pixel art, and its frame cost on the Board is unmeasured.
- TouchGFX Designer must be installed on every machine that regenerates the UI. CubeMX regeneration of the template's `.ioc` carries the blue-screen risk noted in [ADR 0005](0005-cubemx-project-libraries-first.md), so open work is saved first.
- TouchGFX's PC simulator becomes the course-sanctioned preview of the Board UI; the SDL2 port stays as the core's test bench.
