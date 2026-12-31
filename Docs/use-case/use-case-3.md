---
title: "Use Case 3: Speaker Chain, Link & Board Firmware"
updated: 31-12-2026
owner: Dương Thanh Minh (20230047)
tags: [spectrumz, use-case, uc3, hardware, firmware, stm32]
---

# Use Case 3: Speaker Chain, Link & Board Firmware

**Owner:** Dương Thanh Minh (`20230047`) · **Work Packages:** `WP3.1`–`WP3.4`

UC3 turns the STM32F429I-DISC1 kit into a single-cable streaming audio player and display host: receiving `SPZ1` frames over `USART1` DMA into a `64 KB` CCM `Playout buffer`, clocking 12-bit audio out `PA5` (`DAC_OUT2`) via `TIM7` DMA into the `Speaker chain`, and drawing UC1's Dam Dam on the LCD. The firmware is a CubeMX project on HAL with FreeRTOS tasks, drawing through the LTDC ([[course-map]], [[0004-link-over-st-link-vcp]], [[0006-raster-draws-dam-dam]]).

```mermaid
flowchart LR
  VCP["ST-LINK VCP<br/>USART1 PA9/PA10<br/>921,600 baud DMA"]
  LINK["Src/core/link.c<br/>CRC-16 · Credit · 64 KB CCM Ring"]
  DAC["TIM7 → DAC_OUT2 (PA5 / P2-21)<br/>Circular DMA 2H = 512 samples"]
  AMP["Speaker Chain<br/>PAM8403 + Passive Speaker<br/>5 V P1-2 (< 100 mA gate)"]
  POS["Atomic Snapshot<br/>n = r - 2H + d"]
  GUI["FreeRTOS tasks: report, input, screen<br/>ILI9341 LCD + PA0 + SPI5"]

  VCP --> LINK --> DAC --> AMP
  DAC --> POS --> GUI
  LINK -- "STATUS every 20 ms" --> VCP
```

## Work Packages & Hard Invariants

| WP | Scope | Artifacts | Invariants & Gates |
|---|---|---|---|
| `WP3.1` | Analog output & Speaker chain | Wiring diagram: `Docs/assets/spectrumz-schematic.svg` (`.drawio` source) | `PAM8403` amplifier, 4–8 Ω passive speaker. Hard pinout: **`PA5` = `P2-21`** (adjacent `P2-22` is LCD `PA4/VSYNC`, do not bridge). **Power gate (UM1670 Rev 6 §7.4):** total external load on kit `5 V` (`P1-1`/`P1-2`) stays **`< 100 mA`** at max volume; otherwise cap the gain, or supply external 5 V and revise `N5`. |
| `WP3.2` | `USART1` DMA RX/TX + `Playout buffer` + Credit | `Src/core/link.{h,c}`; `link_uart.c` in `Src/port/board/` (circular RX DMA feeding `link_feed()`, frames out by DMA) | `64 KB` (`32,768`-sample) CCM ring (`wr - rd <= cap`), `20 ms` `STATUS` frames, `3 s` liveness fallback ([[protocol]]). |
| `WP3.3` | `TIM7` + `DAC_OUT2` circular DMA (`2H = 512`) + `3 s` startup hold | Hold logic reference in `App/js/ring.js` (`66,150` silent samples); `DAC_OUT2`, `TIM7` and their DMA in `board.ioc` | Half/full DMA callbacks map `s16 → 2048 + (s * volume >> 12)`; the App sends the kit a copy without the bass under 300 Hz, raised under a limiter (`App/js/master.js`); `Play position` `n = r - 2H + d` with `d = (2H - NDTR) mod H`, read as one consistent pair (retried if a refill came in between); ISR `< 11.6 ms` (half-buffer deadline), measured with DWT. |
| `WP3.4` | LCD, USER button and Gyro (`PA0`, `SPI5`) | `Src/core/`; `screen.c`, `panel.c`, `io.c`, `scene_draw.c` and `freertos.c` in `Src/port/board/Core/Src/` | `STATUS` state `4` (`paused`) on USER pause; each frame is turned into RGB565 and shown through the LTDC, so a Tilt shears Dam Dam row by row ([[0006-raster-draws-dam-dam]]). |

## Related Docs

- [[use-case/README|Use Cases Overview]] · [[protocol]] · [[course-map]]
- [[0003-stream-through-playout-buffer]] · [[0004-link-over-st-link-vcp]] · [[0005-cubemx-project-libraries-first]] · [[0006-raster-draws-dam-dam]]
- Upstream: [[use-case-1]] · Downstream: [[use-case-4]]
