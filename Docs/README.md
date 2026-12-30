---
title: Spectrumz Documentation Index
updated: 30-12-2026
status: active
tags: [spectrumz, index, docs, obsidian]
---

# Spectrumz Documentation

Persistent engineering documentation for **Spectrumz** (IT4210 Embedded Systems, Group Hug). Every document aligns to the canonical glossary in `CONTEXT.md` and the architecture contracts locked across the repository.

```mermaid
flowchart TB
  CTX["CONTEXT.md<br/>Canonical Glossary"]
  CM[["course-map"]]
  PR[["protocol"]]
  SC[["scenes"]]
  ADRs["ADRs 0001–0006"]
  UC[["use-case/README|Use Cases UC1–UC4"]]
  UC1[["use-case-1|UC1: Cat, Scenes, App & Kit"]]
  UC2[["use-case-2|UC2: Convert & SPZ1"]]
  UC3[["use-case-3|UC3: Speaker Chain & Firmware"]]
  UC4[["use-case-4|UC4: Parity, CI & Bench"]]

  CTX --> PR & SC & ADRs & UC
  CM --> ADRs & UC3
  UC --> UC1 & UC2 & UC3 & UC4
  UC2 -. ".spz" .-> UC1
  UC1 -. "Link + Src/core" .-> UC3
  UC3 -. "Loa / LCD" .-> UC4
```

## Core References

| Document | Scope | Status |
|---|---|---|
| [[course-map]] | Maps each subsystem to IT4210 lecture slides (chapters 3–6) | Current |
| [[protocol]] | Wire framing (`0xA5`, CRC-16), `SPZ1` file layout, Credit, liveness | Current: Board states `0..4`, `4` = paused |
| [[scenes]] | 5 Scenes, 8-colour Theme, Meters 2–7 Nodes & Bézier curve, F7/F8 input rules | Current |
| [[acceptance]] | Measured numbers for `N1`–`N6`, `F7` and `F8`, with time, commit and evidence | Open: being measured (PR #10) |
| [[use-case/README\|Use Cases Overview]] | 4-Use-Case DAG, ownership, budgets, acceptance codes (`N1`–`N6`, `F7`–`F8`) | Current (30-12-2026) |

## Architecture Decision Records

| ADR | Decision | Key Consequence |
|---|---|---|
| [[0001-browser-app-replaces-usb-speaker]] | Browser App replaces USB UAC1 speaker | Chrome Web Audio + Web Serial; zero PC driver install |
| [[0002-beat-analysis-in-the-app]] | Offline beat analysis in App, not MCU | Board receives `Beat map` before PCM and tracks phase deterministically |
| [[0003-stream-through-playout-buffer]] | Stream via `~1.49 s` (`64 KB` CCM) Playout buffer | Credit flow control; `≥ 3 s` Hole wait (`66,150` silent samples) |
| [[0004-link-over-st-link-vcp]] | Single ST-LINK VCP cable at `921,600` baud 8N1 | `2.08×` headroom over `44.1 KB/s` PCM; one cable carries power and Link |
| [[0005-cubemx-project-libraries-first]] | CubeMX project + libraries-first rule | HAL, BSP and Web Audio first; team code in `USER CODE` blocks or its own files |
| [[0006-touchgfx-draws-dam-dam]] | TouchGFX `Image` widgets draw Dam Dam on the Board | Not in the main program yet: the kit draws the L8 raster |

## Use Case Dossiers

| Dossier | Owner | Current Stage |
|---|---|---|
| [[use-case-1]] | Phạm Gia Hưng (`20230036`) | Merged (PR #2, PR #3); real-kit watch of Outro and LED sign open |
| [[use-case-2]] | Nguyễn Khắc Duy (`202400100`) | Convert pipeline and 4-level `Samples/` merged; `estimateMeter()` still a stub |
| [[use-case-3]] | Dương Thanh Minh (`20230047`) | `link.c` and wiring diagram ready; board firmware in progress (PR #7), not on `main` yet |
| [[use-case-4]] | Phạm Lâm Tùng (`20235867`) | CI green on `main`; bench runs pending |

## Visual Assets

- Hero banner: `Docs/assets/spectrumz-hero.svg` (Dam Dam at 85% scale, clipped to LCD frame).
- Wiring schematic: `Docs/assets/spectrumz-schematic.svg` and `.drawio` source (no RTC, `PA5 = P2-21`, `5 V` `< 100 mA`).
- Approved Scene renders: `Docs/scenes/s1_begin_first_z.png` through `s7_dance.png` (240 × 320 Renode SDRAM dumps at 2×).
