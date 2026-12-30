---
title: "Use Case 3: Speaker Chain, Link & Board Firmware"
updated: 30-12-2026
status: in-progress
owner: Dương Thanh Minh (20230047)
tags: [spectrumz, use-case, uc3, hardware, firmware, stm32]
---

# Use Case 3: Speaker Chain, Link & Board Firmware

**Owner:** Dương Thanh Minh (`20230047`) · **Work Packages:** `WP3.1`–`WP3.4`

UC3 turns the STM32F429I-DISC1 kit into a single-cable streaming audio player and display host: receiving `SPZ1` frames over `USART1` DMA into a `64 KB` CCM `Playout buffer`, clocking 12-bit audio out `PA5` (`DAC_OUT2`) via `TIM7` DMA into the `Speaker chain`, and drawing UC1's Dam Dam on the LCD. The firmware in progress is a CubeMX project on HAL and BSP with prioritised interrupts and one main loop; TouchGFX and FreeRTOS are a later step ([[course-map]], [[0004-link-over-st-link-vcp]], [[0006-touchgfx-draws-dam-dam]]).

```mermaid
flowchart LR
  VCP["ST-LINK VCP<br/>USART1 PA9/PA10<br/>921,600 baud DMA"]
  LINK["Src/core/link.c<br/>CRC-16 · Credit · 64 KB CCM Ring"]
  DAC["TIM7 → DAC_OUT2 (PA5 / P2-21)<br/>Circular DMA 2H = 512 samples"]
  AMP["Speaker Chain<br/>Amplifier (TBD) + Passive Speaker<br/>5 V P1-2 (< 100 mA gate)"]
  POS["Atomic Snapshot<br/>n = r - 2H + d"]
  GUI["Main loop: L8 to RGB565 to LTDC<br/>ILI9341 LCD + PA0 + SPI5"]

  VCP --> LINK --> DAC --> AMP
  DAC --> POS --> GUI
  LINK -- "STATUS every 20 ms" --> VCP
```

## Work Package Status & Hard Invariants

| WP | Scope | Ready Artifacts | Pending Implementation & Hard Gates |
|---|---|---|---|
| `WP3.1` | Analog output & Speaker chain | Final no-RTC wiring diagram: `Docs/assets/spectrumz-schematic.svg` (`.drawio` source) | **Amplifier and speaker not fixed yet** (`PAM8403` candidate; direct vs. RC filter open). Hard pinout: **`PA5` = `P2-21`** (adjacent `P2-22` is LCD `PA4/VSYNC` — do not bridge). **Power gate (UM1670 Rev 6 §7.4):** total external load on kit `5 V` (`P1-1`/`P1-2`) must stay **`< 100 mA`** at max volume; otherwise cap gain or supply external 5 V and amend `N5`. |
| `WP3.2` | `USART1` DMA RX/TX + `Playout buffer` + Credit | `Src/core/link.{h,c}` (3 C unit tests pass, compiles cleanly with `arm-none-eabi-gcc -Werror`); `link_uart.c` in `Src/port/board/`: circular RX DMA feeding `link_feed()`, frames out by DMA | Follows in PR #8: `64 KB` (`32,768`-sample) CCM ring (`wr - rd <= cap`), `20 ms` `STATUS` frames, and `3 s` liveness fallback (`[[protocol]]`). |
| `WP3.3` | `TIM7` + `DAC_OUT2` circular DMA (`2H = 512`) + `3 s` startup hold | Reference hold logic verified in `App/js/ring.js` (`66,150` silent samples); `DAC_OUT2`, `TIM7` and their DMA set up in `board.ioc` | Implement half/full DMA callbacks (`s16 → (s + 0x8000) >> 4`), exact `Play position` formula `n = r - 2H + d` with `d = (2H - NDTR) mod H` read as one consistent pair (retry if a refill came in between), and measure ISR duration via DWT (`< 11.6 ms` half-buffer deadline). |
| `WP3.4` | LCD, USER button and Gyro in the CubeMX project (`PA0`, `SPI5`) | All three run in the CubeMX project: `screen.c`, `panel.c`, `io.c` and `scene_draw.c` of `Src/port/metronome/` are linked into it | Reuse `scene_machine.c`, `io.c` and `Src/core/`; report `STATUS` state `4` (`paused`) on USER pause; sound and Link have taken over from UC1's two stubs (below). TouchGFX ([[0006-touchgfx-draws-dam-dam]]) comes later, with the Tilt shear still open. |

## What Replaced UC1's Stubs

UC1 left two places open for UC3. Both are filled in the product; the demo build keeps the old way:
1. **Speaker:** `audio_out.c` plays the Playout buffer through `TIM7`/`DAC` DMA, and the Dance follows its `Play position`. Green `LED3` still blinks on Flip `0` of each beat (`io_beat`).
2. **Link:** `stage_live.c` moves the Scenes on `HELLO`, `START`, `BEATS`, `PCM` and `STOP` from the App, over `USART1` DMA. With `STAGE_DEMO`, `stage_demo.c` moves them by the script of `demo.c` (`6 s / 4 s / 3 s / 12 s / 3.6 s`).

## Related Docs

- [[use-case/README|Use Cases Overview]] · [[protocol]] · [[course-map]]
- [[0003-stream-through-playout-buffer]] · [[0004-link-over-st-link-vcp]] · [[0005-cubemx-project-libraries-first]] · [[0006-touchgfx-draws-dam-dam]]
- Upstream: [[use-case-1]] · Downstream: [[use-case-4]]
