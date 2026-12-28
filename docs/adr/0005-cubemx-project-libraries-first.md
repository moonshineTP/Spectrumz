---
status: accepted
date: 28-12-2026
tags: [adr, workflow, build]
---

# Firmware is a CubeMX project built in CubeIDE, libraries first

The Board firmware is an STM32CubeMX project in `Src/port/board/` (its `.ioc` committed) built with STM32CubeIDE, so the team configures and explains peripherals the way the course teaches. Generic work goes to libraries: HAL from CubeMX, ST's BSP for the LCD and SDRAM, the Web Audio API and `web-audio-beat-detector` in the App. The team writes only Spectrumz logic (the Link, Beat phase, Flips) and the glue between it and the hardware, and that logic lives in a portable core, `Src/core/`, which the Board and the PC simulator share.

## Considered options

- Hand-written Makefile project on vendored HAL with no CubeMX: reproducible anywhere, but the pin and clock setup would be hand code the team cannot point to in a `.ioc`. Rejected by the team on 28-12-2026.

## Consequences

- CubeMX code generation preceded a blue screen on the design laptop on 28-11-2026, so every generation run is announced first and open work is saved.
- Both benches flash the same CubeIDE build; the design laptop reaches the Board through a USB-C to USB-A adapter (ST-LINK and SWD checked on 28-12-2026).
- Every function carries a docstring-style comment and every logic block a one-line comment, so any member can walk through the code at the viva.
