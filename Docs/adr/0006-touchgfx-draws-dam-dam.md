---
status: accepted
date: 28-12-2026
updated: 30-12-2026
tags: [adr, display, course]
---

# TouchGFX draws Dam Dam on the Board

The Board firmware is a TouchGFX project built from the STM32F429I-DISCO Rev E template, because IT4210 chapter 6 (p38–54) teaches exactly that, and the team rule is that the firmware follows the slides ([course map](../course-map.md)). The template brings LTDC, SDRAM, DMA2D, the ILI9341 set-up and FreeRTOS (CMSIS-OS2) already configured; CubeMX then adds USART1, the DAC, TIM7 and their DMA.

## Status on 30-12-2026

Not in the main program yet. The board build being written draws `show.c`'s L8 raster through ST's BSP and LTDC; the TouchGFX project comes later, on its own.

## Considered options

- Drive the LTDC directly in L8 mode through ST's BSP, reusing `show.c`'s rasteriser: fastest, and already working in the Host preview, but outside the slides for the display. Rejected by the team on 28-12-2026.

## Consequences

- Dam Dam is two TouchGFX `Image` widgets, head and body, exported from `Src/art/` as PNGs using the shared Palette and Theme. The View moves them at each Flip in `handleTickEvent()`; the Model gets Beat phase and coordinates by calling `beat_locate`, `show_rig`, `show_place`, and `show_shadow` from `Src/core/` (ch.6 p46–47).
- `show.c`'s L8 rasteriser stays for the Host SDL2 preview and parity tests. On the Board, per-row lean has no TouchGFX equivalent, so `show_place` shifts both images by half the lean, the mean of the Host preview's shear over the body. The head-minus-body offset stays inside the art's 14-row neck overlap, so the neck stays closed, and Du Dương keeps most of its sway (body ±10 px instead of ±4). Rotating the body with a TextureMapper was rejected: resampling smears the hand-drawn pixel art, and its frame cost on the Board is unmeasured.
- Tilt needs its own answer in TouchGFX. At 30° the neck moves 41 px at zoom 3 (37 px on the LCD, where the dancing cat is drawn at 90 %); two rigid images sliding by half of that would move the head only 20 px and drag the feet along. The Board firmware (`Src/port/board/Core/Src/scene_draw.c`) shears row by row in its L8 raster and shows Tilt correctly, so it carries that feature until the TouchGFX project has a custom widget or pre-sheared body images.
- TouchGFX Designer must be installed on every Host that regenerates the UI. CubeMX regeneration of the template's `.ioc` carries the crash risk noted in [ADR 0005](0005-cubemx-project-libraries-first.md), so open work is saved first.
- TouchGFX's Host simulator becomes the course-sanctioned preview of the Board Scenes; the SDL2 port stays as the core's test bench.
