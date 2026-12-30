---
title: Board project for CubeMX and CubeIDE
updated: 30-12-2026
tags: [board, cubemx, cubeide, hal, freertos]
---

# Board project for CubeMX and CubeIDE

This folder is the firmware as the course builds it (ch.3 p36–45): `board.ioc` opens in STM32CubeMX, the folder imports into STM32CubeIDE, and one press of Run flashes the kit. It needs nothing outside the repository: the parts of STM32Cube FW_F4 1.28.3 it uses lie in `Drivers/`.

## Build and flash

1. In STM32CubeIDE 2.2, choose **File > Import > General > Existing Projects into Workspace** and select `Src/port/board`. Leave **Copy projects into workspace** off: the only linked folder is `spectrumz-core`, which points at `Src/core`.
2. Choose **Project > Build Project**. The console ends with `0 errors, 0 warnings`.
3. Plug in the kit's ST-LINK cable, then choose **Run > Run Configurations > STM32 C/C++ Application > board Debug > Run**.

To set up a second computer from nothing, in Vietnamese and step by step, see [CAI-DAT.md](CAI-DAT.md).

`Src/port/metronome/build.py --live` compiles the same sources from the command line with CubeIDE's compiler.

The kit then waits in Begin for the App. To run it without one, `Src/port/metronome/build.py` builds the demo, whose script plays the App's part ([demo](../metronome/README.md)).

## Link and sound

```mermaid
flowchart LR
  U["USART1 RX<br/>DMA2 Stream2, circular"] -->|bytes| L["link_uart.c<br/>link_feed, CRC-16"]
  L -->|frames| B["board.c<br/>state, Beat marks, Credit"]
  L -->|PCM| R["Playout buffer<br/>64 KB, CCM"]
  R --> A["audio_out.c<br/>board_render, 256 samples"]
  A -->|"12-bit codes"| D["DAC PA5<br/>TIM7, DMA1 Stream6, circular"]
  B -->|"STATUS every 20 ms"| T["USART1 TX<br/>DMA2 Stream7"]
  B -->|"state, Play position"| S["stage_live.c<br/>Scene and beat"]
```

| File | Holds |
|---|---|
| `Src/core/board.{h,c}` | the Board's half of [the protocol](../../../Docs/protocol.md), in plain C, so the PC tests run it too |
| `Src/core/scene_machine.{h,c}` | which Scene follows which event, shared by the Board and the PC tests |
| `Core/Src/link_uart.c` | USART1 with DMA both ways |
| `Core/Src/audio_out.c` | the DAC, paced by TIM7; `audio_out_volume` sets the level |
| `Core/Src/board_port.c` | joins the three, and reports to the App |
| `Core/Src/freertos.c` | the three tasks and the queue, created by CubeMX |
| `Core/Src/screen.c`, `screen_stats.c` | the screen task and the SWD counters |
| `Core/Src/panel.c` | RGB565 buffers in SDRAM and LTDC layer 0 |
| `Core/Src/scene_draw.c`, `stage_live.c`, `io.c` | L8 Scenes, the stage from the Link, the USER button and gyroscope |

- **Interrupts** carry what cannot wait: the DAC's DMA on level 11, the Link on 12. Neither calls the kernel, so no task can delay them for longer than one of its short critical sections.
- **Line errors do not stop reception.** By default the HAL aborts the DMA on a single noisy bit and loses all it held. We turn that interrupt off, so only the frame that was hit is dropped, by its CRC.
- **Level.** The kit's 5V pin gives 100 mA, so the DAC moves by 96 codes at most around its middle, 1.46 V. At power-up it takes 1.4 s to get there, so that the speaker does not pop.

## Tasks

FreeRTOS 10.3.1 through CMSIS-RTOS V2, as the slides use it (ch.6 p18–36). Each task is a short loop in `freertos.c`: it calls into our C modules and then sleeps.

| Task | Priority | Each turn | Sleeps | Stack used, in Renode |
|---|---|---|---|---|
| `report` | High | `board_port_report()`: STATUS to the App, restart of the DAC after an underrun | `osDelay(1)` | 112 of 1,024 B |
| `input` | AboveNormal | `io_sample()`: debounces USER, reads the gyroscope every tenth time | `osDelayUntil()` | 384 of 1,024 B |
| `screen` | Normal | `screen_step()`: draws a frame if one is due | `osDelay(1)` | 668 of 2,048 B |

- `screen` stands lowest because one drawing takes up to 34 ms. The kernel cuts into it whenever one of the other two is due.
- `osDelayUntil()` waits for a given tick. The tilt is a sum of turn rates, 100 a second, and one late reading must not shift all that follow.
- The heap has 10 KB, of which 5.6 KB stay free. A stack that overflows, or a heap that is too small, stops the kit with the red LED on.

### Where our C meets the kernel

`freertos.c` decides when a function runs and carries the presses over. The modules it calls do not know that a kernel exists, except `panel.c`, which sleeps with `osDelay()` while the LCD finishes a scan. So `Src/core` runs the same on the PC, and one file answers who gives what to whom:

| From | To | What | How |
|---|---|---|---|
| `input` task | `screen` task | a press of USER, with the tick it began | queue `presses`, so none is lost while a frame is drawn |
| `input` task | `screen` task | the tilt now | `io_take()`: one copy with interrupts off |
| Link and DAC interrupts | `report` and `screen` tasks | the Board's state, `board_t` | tasks change it with interrupts off (`board_port.c`), since an interrupt cannot wait for a mutex; `stage_live.c` reads again if it changed meanwhile |
| EXTI0 interrupt | `input` task | the tick of a press's first contact | one variable; the task debounces from there |

## What `board.ioc` holds

| Block | Setting | Used by |
|---|---|---|
| Clock | HSE 8 MHz, PLL to 180 MHz; APB1 45, APB2 90; LTDC 6 MHz | everything |
| USART1 | PA9/PA10, 921,600 baud 8N1; RX `DMA2 Stream2` circular, TX `DMA2 Stream7`; level 12 | `link_uart.c` |
| DAC channel 2 | PA5, triggered by TIM7 at 22,048 Hz, `DMA1 Stream6` circular; level 11 | the sound |
| FREERTOS | CMSIS_V2; tasks `screen`, `report`, `input`; queue `presses`; heap 10,240 B; hooks for idle, stack overflow and failed malloc | `freertos.c` |
| EXTI0 | PA0, rising edge; level 15 | USER button, `io.c` |
| TIM6 | 1 ms; level 14 | the HAL's time, because the kernel takes SysTick (ch.6 p21); it shares its interrupt with the DAC's underrun |
| LTDC, FMC, DMA2D, SPI5, I2C3 | pins and HAL modules only | ST's BSP, which starts them itself |

The last row has **Do Not Generate Function Call** ticked (Project Manager > Advanced Settings), because `BSP_LCD_Init()` and `BSP_GYRO_Init()` already do that work. PD6 and PC10 show orange in CubeMX: they are B2 and R2 of the 18-bit panel, which the RGB565 mode leaves out.

## Change the settings

Edit `board.ioc`, save, then press **GENERATE CODE**. CubeMX rewrites `Core/` and keeps only what stands between `USER CODE BEGIN` and `USER CODE END`, so our lines in `main.c`, `freertos.c` and `stm32f4xx_it.c` live there. Files that CubeMX does not know, such as `link_uart.c`, `audio_out.c`, `board_port.c`, `screen.c`, `screen_stats.c`, `panel.c`, `scene_draw.c`, `stage_live.c` and `io.c`, stay as they are. The portable core in `Src/core` is reached through the `spectrumz-core` linked folder and is not generated.

- Save open work first: one generation took 4 to 5 minutes on our machine, most of it in the CubeIDE project update.
- Keep FMC's **Write recovery time** at 3 or more. With 2, CubeMX calls the FMC not ready and stops.
- CubeIDE 2.x opens an `.ioc` in the separate STM32CubeMX application, unlike the slides' older version.

## Checked on 30-12-2026, with FreeRTOS

- Clean build in CubeIDE 2.2.0: 0 errors, 0 warnings.
- Renode, scenarios K1 to K8 of `Sim/tools/run_uc1.py`: all pass, no Flip missed. The gyroscope is read 100.0 times a second.
- After moving the screen and input modules into `Core/` (no behaviour change): clean CubeIDE build, 0 errors, 0 warnings; the project no longer links `Src/port/metronome`, and `git grep -l cmsis_os2 -- Src/port` lists `Core/Src/panel.c` alone.
- Memory, in Renode after 18 s with tilts and presses: the table above; the main stack, which only interrupts use once the kernel runs, reached 328 B of 3.2 KB.

Not yet on the kit: this build has run in Renode only, which has no model of the DAC. The sound and the Link need the kit.

## Checked on 30-12-2026, before FreeRTOS

- Clean build in CubeIDE 2.2.0: 0 errors, 0 warnings.
- Regenerating over our code left `USER CODE`, `.cproject` and `.project` intact, and the result built again.
- On the kit, before the Link and the sound were added: all Scenes ran, two whole Dances missed no Flip, and USART1 carried frames both ways at 921,600 baud without a CRC error.

Link and sound, on the kit over its ST-LINK cable, played by scripts and not yet by the App in Chrome:

| What | Limit | Measured |
|---|---|---|
| HELLO to HELLO_ACK, 17:42 build | | 3.7 ms at most |
| START to sound (N6), 17:42 build | 3 to 3.5 s | 3.03 s, by the Play position |
| Rate of the DAC, 17:42 build | 22,050 Hz | 22,049 Hz |
| Three songs of 10 s, 17:42 build | 0 Underruns | one song lost 768 samples to a line error; the other two were whole |
| One song of 10 s, 18:03 build, line errors no longer stop reception | 0 Underruns | whole: 220,500 samples, 0 CRC errors |

Still to do: 10 minutes without an Underrun (N2), the App in Chrome, and any sound through a speaker. So far the DAC has been checked by its counters only.

`python Src/Physical/kit.py link` repeats these tests on the kit ([Physical](../../Physical/README.md)).
