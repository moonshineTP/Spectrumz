---
title: Course map
updated: 31-12-2026
tags: [spectrumz, course, it4210]
---

# Course map

Team rule: every function, library, operation and the project as a whole follow what IT4210 teaches in its lecture slides (chapters 1 to 7, NLT 2024). This page ties each part of Spectrumz to the slide that teaches it.

## Chapters

| Ch. | Topic | Used by Spectrumz |
|---|---|---|
| 3 | Cortex-M4, STM32F4, the STM32F429I-DISC kit, CubeMX → CubeIDE, HAL (GPIO, timers, `HAL_TIM_Base_Start_IT`) | project setup, timers, the USER button |
| 4 | Serial links: SPI, I2C, I2S, UART, USB (HID exercise) | the Link (UART), the gyroscope (SPI) |
| 5 | ADC/DAC, I/O by polling, interrupt and DMA (circular mode, two callbacks) | sound out |
| 6 | CMSIS, FreeRTOS with CMSIS-OS2 on STM32F429I-DISCO | firmware structure |

## Spectrumz part by part

| Part | How it is built | Slide |
|---|---|---|
| Project | CubeMX project (toolchain STM32CubeIDE), imported into CubeIDE, own code inside `USER CODE` blocks | ch.3 p36–45 |
| Link | USART1, which the kit wires to the ST-LINK debug circuit as a virtual COM port; configured in CubeMX → Connectivity | ch.4 p40–43 |
| Receiving the stream | UART RX by DMA in circular mode, handled in HAL callbacks | ch.5 p26–28 (same pattern as ADC DMA) |
| Sound out | DAC fed by DMA in circular mode; the half and full callbacks refill each half from the Playout buffer | ch.5 p6–11 (DAC), p26–28 (DMA) |
| Sample clock | basic timer TIM7 triggers the DAC; TIM6 is the HAL timebase, because FreeRTOS takes SysTick | ch.3 (TIM), ch.6 p21 |
| Tasks | FreeRTOS threads (`osThreadNew`), data handed over with `osMessageQueuePut/Get`, pacing with `osDelay` | ch.6 |
| Dam Dam on the LCD | a frame of Palette indices, turned into RGB565 and shown through the LTDC; ST's BSP starts the display | outside the slides |
| USER button (F7) | PA0 as an external interrupt, `EXTI0_IRQHandler`; debounced in `Src/core/input.c` | ch.3 p56–63 |
| Tilting the kit (F8) | the I3G4250D / L3GD20 gyroscope on SPI5, read through ST's library as in the exercise; it gives turn rates, which `Src/core/input.c` adds up to an angle | ch.4 p14–18 |
| Preview without the Board | the App's Board ảo and the SDL2 port in `Src/port/pc/` | outside the slides |

## Outside the slides

The web App (Chrome, Web Serial, Web Audio, `web-audio-beat-detector`) has no chapter: the course covers the embedded side only. It follows the "libraries first" rule instead ([ADR 0005](adr/0005-cubemx-project-libraries-first.md)).

The display path is outside them too: the firmware draws each frame itself, so that Dam Dam can shear row by row ([ADR 0006](adr/0006-raster-draws-dam-dam.md)).
