---
status: accepted
date: 28-12-2026
updated: 31-12-2026
tags: [adr, workflow, build]
---

# Firmware is a CubeMX project built in CubeIDE, libraries first

The Board firmware is an STM32CubeMX project in `Src/port/board/` (its `.ioc` committed) built with STM32CubeIDE, so the team configures and explains peripherals the way the course teaches. Generic work goes to libraries: HAL and FreeRTOS from CubeMX, ST's BSP for the LTDC, SDRAM, ILI9341 and gyroscope ([ADR 0006](0006-raster-draws-dam-dam.md)), and Web Audio API, `web-audio-beat-detector`, and Web Serial in the App. The team writes only Spectrumz logic (Link, Playout buffer, Beat phase, Flip, Dance, Scene) and the hardware glue, keeping that logic in a portable C11 core, `Src/core/`, shared by the Board and the Host preview.

## Considered options

- Hand-written Makefile project on vendored HAL with no CubeMX: reproducible anywhere, but pin and clock setup would be hand code the team cannot point to in a `.ioc`. Rejected.

## Consequences

- A CubeMX generation run can crash a Host, so open work is saved first.
- Every Host flashes the same CubeIDE build over the Board's ST-LINK cable.
- Every function carries an `@brief` comment and every logic block a one-line comment, so any member can walk through the code.
