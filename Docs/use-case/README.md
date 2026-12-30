---
title: Use Cases Overview (UC1–UC4)
updated: 30-12-2026
status: active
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

## Ownership & Observed Status (30-12-2026)

| Use Case | Owner | Primary Modules | Acceptance Targets | Observed State |
|---|---|---|---|---|
| [[use-case-1\|UC1 · Animation & App]] | Phạm Gia Hưng (`20230036`) | `Src/art/`, `Src/core/{show,scene,input}`, `App/js/{show,scene,lcd,main}`, the screen files of `Src/port/board/Core/`, `Src/port/metronome/` | `N4` (`≥ 6 Flip/s`), 5-Scene parity, `F7` (`PA0` pause), `F8` (`SPI5` tilt) | PR #2 and PR #3 merged (`a955c5f`); kit `N4` and rest drift measured before the Outro and LED sign |
| [[use-case-2\|UC2 · File .spz]] | Nguyễn Khắc Duy (`202400100`) | `App/js/{convert,meter,spz}.js`, `Samples/` | `N1` (`F ≥ 0.80` in `±70 ms`), lossless `SPZ1` round-trip | Decode, 44.1 kHz beat detection, `SPZ1` codec, odd-Meter tempo check and 4-level `Samples/` merged; `estimateMeter()` is still a stub |
| [[use-case-3\|UC3 · Circuit & Firmware]] | Dương Thanh Minh (`20230047`) | `Src/core/link.{h,c}`, `Src/port/board/`, `Docs/assets/spectrumz-schematic.svg` | `N5` (1 USB cable), `N6` (`3.0–3.5 s`), `5 V < 100 mA` (UM1670 §7.4) | `link.c` tested (3 cases); wiring diagram final; CubeMX project builds in CubeIDE; the Link and the sound follow in PR #8; amplifier and speaker not fixed yet |
| [[use-case-4\|UC4 · Test & Bench]] | Phạm Lâm Tùng (`20235867`) | `Src/tests/`, `App/tests/`, `App/js/check.js`, `.github/workflows/build.yml` | `N2` (0 Underrun / 10 min), `N3` (`±40 ms` @ 240 fps), green CI | CI green on `main` (`131` Node, `44` C core, `5` demo); bench suite `N2`/`N3`/`N6` pending UC3 |

## Acceptance Criteria Registry

| Code | Criterion | Threshold | Owner | Current Evidence |
|---|---|---|---|---|
| `N1` | Beat-tracking accuracy | `F ≥ 0.80` within `±70 ms` | UC2 / UC4 | L1: all eight Meters `0.991–0.994` (`Samples/MANIFEST.md`); L2–L4 not scored |
| `N2` | Continuous play stability | `0` Underruns over `10 min` | UC3 / UC4 | Virtual Board 30 s manual pass; real Board bench pending |
| `N3` | Audio–visual beat lock | Flip `j = 0` within `±40 ms` of beat @ 240 fps | UC3 / UC4 | Pending UC3 audio firmware |
| `N4` | Animation flip rate | `≥ 6 Flip/s` (`6–9/s` for `B ≤ 180 BPM`) | UC1 | `≥ 6.000 Flip/s`; `0/3,584` Flips missed over `576 s` on the kit, with tilts and pauses (`f7e77b9`) |
| `N5` | Single-cable link | 1 ST-LINK USB cable (power + Link) | UC3 | Design verified (`921,600` baud); gated on `5 V < 100 mA` amplifier measurement |
| `N6` | Startup latency | Sound starts `3.0–3.5 s` after Play | UC3 | Enforced by `66,150`-sample hold in `App/js/ring.js`; real Board bench pending |
| `F7` | Physical button (`PA0`) | `20` presses → `10` pause + `10` resume, `≤ 100 ms`; glare at `1.2 s` | UC1 | Behaviour confirmed by hand on the kit; C unit tests and Renode (`21 ms`); 20-press timing not measured |
| `F8` | Gyroscope Tilt (`SPI5`) | Lean `≤ 30°`, panic `20°/15°`, `≤ 100 ms`, `0` drift over `60 s` rest | UC1 | `0.000°` drift over `69 s` rest; `56 ms` when nudged, `168 ms` once: the `100 ms` limit is not shown to hold |

## Repository Scale Snapshot (30-12-2026)

`main` at `a955c5f`, counting `App/js/*.js` and `Src/core/*.{c,h}`: **35 files**, **6,792 lines** (`23` JS modules, `6` C sources, `6` C headers).

## Related Docs

- [[README|Documentation Index]]
- [[protocol]] · [[scenes]] · [[course-map]]
