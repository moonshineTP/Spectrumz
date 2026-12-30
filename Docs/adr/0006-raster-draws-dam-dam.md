---
status: accepted
date: 31-12-2026
tags: [adr, display]
---

# The firmware draws Dam Dam

The Board draws each of the five Scenes into a frame of Palette indices, one byte a pixel, with Dam Dam drawn by the rasteriser of `Src/core/show.c`. `panel.c` turns the frame into RGB565 through the Palette table, writes it into the hidden one of two buffers in SDRAM, and has the LTDC change buffers at the vertical blank; the LTDC scans RGB565. ST's BSP starts the LTDC, the SDRAM and the ILI9341, inside the CubeMX project of [ADR 0005](0005-cubemx-project-libraries-first.md) with its FreeRTOS tasks.

## Considered options

- Moving two prepared images, head and body: rejected. A Tilt shifts each pixel row of the body by its own amount (`lean_at`, `draw_cat`), which a moved image cannot follow.
- ARGB8888 on the LTDC: rejected. It doubles the two frame buffers for the same picture, and RGB565 is the format chapter 6 uses.

## Consequences

- Tilt and the Dances look the same on the Board, the Host preview and the App, and tests compare frame hashes between the C core and the App.
- The CPU draws and converts every new frame, so the `screen` task has the lowest priority of the three.
- The display path is outside the lecture slides ([course map](../course-map.md)); the HAL, the BSP and FreeRTOS are used as the course teaches them.
