---
title: Use Cases Overview (UC1–UC4)
updated: 31-12-2026
tags: [spectrumz, use-case, architecture, verification]
---

# Use Cases Overview

Spectrumz splits evenly across four parallel Use Cases (25% workload each, four Work Packages per Use Case), decoupled by two shared contracts: the `SPZ1` file/Link protocol ([[protocol]]) and the integer C11 core (`Src/core/`).

```mermaid
flowchart LR
  UC2["UC2 · Duy<br/>Convert, Beat map, Meter, SPZ1"]
  UC1["UC1 · Hưng<br/>Dam Dam, 5 Scenes, App, F7/F8"]
  UC3["UC3 · Minh<br/>Speaker chain, USART1/DAC DMA, LCD"]
  UC4["UC4 · Tùng<br/>Parity C–JS, CI, N1–N6 Bench"]

  UC2 -- ".spz" --> UC1
  UC1 -- "Link" --> UC3
  UC3 -- "Speaker / LCD" --> UC4
  UC1 -. "Src/core & Board ảo" .-> UC3
  UC2 -. "Beat marks & Samples (N1)" .-> UC4
```

## Ownership

| Use Case | Owner | Primary Modules | Acceptance Targets |
|---|---|---|---|
| [[use-case-1\|UC1 · Animation & App]] | Phạm Gia Hưng (`20230036`) | `Src/art/`, `Src/core/{show,scene,input}`, `App/js/{show,scene,lcd,main}`, the screen files of `Src/port/board/Core/`, `Src/port/metronome/` | `N4` (`≥ 6 Flip/s`), 5-Scene parity, `F7` (`PA0` pause), `F8` (`SPI5` tilt) |
| [[use-case-2\|UC2 · File .spz]] | Nguyễn Khắc Duy (`202400100`) | `App/js/{convert,meter,spz}.js`, `Samples/` | `N1` (`F ≥ 0.80` in `±70 ms`), lossless `SPZ1` round-trip |
| [[use-case-3\|UC3 · Circuit & Firmware]] | Dương Thanh Minh (`20230047`) | `Src/core/link.{h,c}`, `Src/port/board/`, `Docs/assets/spectrumz-schematic.svg` | `N5` (1 USB cable), `N6` (`3.0–3.5 s`), `5 V < 100 mA` (UM1670 §7.4) |
| [[use-case-4\|UC4 · Test & Bench]] | Phạm Lâm Tùng (`20235867`) | `Src/tests/`, `App/tests/`, `App/js/check.js`, `.github/workflows/build.yml` | `N2` (0 Underrun / 10 min), `N3` (`±40 ms` @ 240 fps), green CI |

## Acceptance Criteria Registry

| Code | Criterion | Threshold | Owner |
|---|---|---|---|
| `N1` | Beat-tracking accuracy | `F ≥ 0.80` within `±70 ms` | UC2 / UC4 |
| `N2` | Continuous play stability | `0` Underruns over `10 min` | UC3 / UC4 |
| `N3` | Audio–visual beat lock | Flip `j = 0` within `±40 ms` of beat @ 240 fps | UC3 / UC4 |
| `N4` | Animation flip rate | `≥ 6 Flip/s` (`6–9/s` for `B ≤ 180 BPM`) | UC1 |
| `N5` | Single-cable link | 1 ST-LINK USB cable (power + Link) | UC3 |
| `N6` | Startup latency | Sound starts `3.0–3.5 s` after Play | UC3 |
| `F7` | Physical button (`PA0`) | `20` presses → `10` pause + `10` resume, `≤ 100 ms`; glare at `1.2 s` | UC1 |
| `F8` | Gyroscope Tilt (`SPI5`) | Lean `≤ 30°`, panic `20°/15°`, `≤ 100 ms`, `0` drift over `60 s` rest | UC1 |

## Related Docs

- [[README|Documentation Index]]
- [[protocol]] · [[scenes]] · [[course-map]]
