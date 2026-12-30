---
title: Course map
updated: 30-12-2026
tags: [spectrumz, course, it4210]
---

# Course map

Team rule (28-12-2026): every function, library, operation and the project as a whole follow what IT4210 teaches in its lecture slides (`material/`, chapters 1 to 7, NLT 2024). This page ties each part of Spectrumz to the slide that teaches it, so any member can cite the source at the viva.

Status on 30-12-2026: the board firmware (`Src/port/board/`, a CubeMX project built in CubeIDE) uses HAL, BSP and FreeRTOS: the sound and the Link in interrupts, everything else in three tasks. The TouchGFX row below is the plan for a later build.

## Chapters

| Ch. | Topic | Used by Spectrumz |
|---|---|---|
| 3 | Cortex-M4, STM32F4, the STM32F429I-DISC kit, CubeMX → CubeIDE, HAL (GPIO, timers, `HAL_TIM_Base_Start_IT`) | project setup, timers, the USER button |
| 4 | Serial links: SPI, I2C, I2S, UART, USB (HID exercise) | the Link (UART), the gyroscope (SPI) |
| 5 | ADC/DAC, I/O by polling, interrupt and DMA (circular mode, two callbacks) | sound out |
| 6 | CMSIS, FreeRTOS with CMSIS-OS2, TouchGFX on STM32F429I-DISCO | firmware structure, display |

## Spectrumz part by part

| Part | How it is built | Slide |
|---|---|---|
| Project | CubeMX project (toolchain STM32CubeIDE), imported into CubeIDE, own code inside `USER CODE` blocks | ch.3 p36–45 |
| Link | USART1, which the kit wires to the ST-LINK debug circuit as a virtual COM port; configured in CubeMX → Connectivity | ch.4 p40–43 |
| Receiving the stream | UART RX by DMA in circular mode, handled in HAL callbacks | ch.5 p26–28 (same pattern as ADC DMA) |
| Sound out | DAC fed by DMA in circular mode; the half and full callbacks refill each half from the Playout buffer | ch.5 p6–11 (DAC), p26–28 (DMA) |
| Sample clock | basic timer TIM7 triggers the DAC; TIM6 is the HAL timebase, because FreeRTOS takes SysTick | ch.3 (TIM), ch.6 p21 |
| Tasks | `screen`, `report` and `input` in `freertos.c` (`osThreadNew`); presses of USER handed over with `osMessageQueuePut/Get`; pacing with `osDelay` | ch.6 p18–36 |
| Dam Dam on the LCD | TouchGFX project for STM32F429I-DISCO Rev E; the cat's frame changes in `handleTickEvent()`; Beat phase reaches the UI through the Model tick or a FreeRTOS queue | ch.6 p38–54 |
| USER button (F7) | PA0 as an external interrupt, `EXTI0_IRQHandler`; debounced in `Src/core/input.c` | ch.3 p56–63 |
| Tilting the kit (F8) | the I3G4250D / L3GD20 gyroscope on SPI5, read through ST's library as in the exercise; it gives turn rates, which `Src/core/input.c` adds up to an angle | ch.4 p14–18 |
| Preview without the Board | TouchGFX's PC simulator | ch.6 |

## Outside the slides

The web App (Chrome, Web Serial, Web Audio, `web-audio-beat-detector`) has no chapter: the course covers the embedded side only. It follows the "libraries first" rule instead ([ADR 0005](adr/0005-cubemx-project-libraries-first.md)).
