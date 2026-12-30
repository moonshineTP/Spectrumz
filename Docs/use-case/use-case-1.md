---
title: "Use Case 1: Dam Dam Animation, App & Kit Interaction"
updated: 31-12-2026
owner: Phạm Gia Hưng (20230036)
tags: [spectrumz, use-case, uc1, verification]
---

# Use Case 1: Dam Dam Animation, App & Kit Interaction

**Owner:** Phạm Gia Hưng (`20230036`) · **Work Packages:** `WP1.1`–`WP1.4`

UC1 delivers the visual, choreographic, browser-App, and kit-interaction vertical of Spectrumz: Dam Dam's two-layer pixel art, the shared integer choreography, LED song sign, and 5-Scene state machine (`Begin`, `Ready`, `Hole`, `Dance`, `Outro`) in `Src/core/`, the Chrome Web App with a bit-exact LCD mirror and Virtual Board (`App/`), and the standalone STM32F429I-DISC1 metronome demo (`Src/port/metronome/`) implementing `F7` (USER button) and `F8` (SPI5 gyroscope).

---

## 1. Architecture & Dataflow

```mermaid
flowchart TB
  ART["Src/art/make_damdam.py<br/>→ Src/art/damdam.h (2-layer art + 4 heads)"]
  subgraph CORE["Portable Integer C11 Core (Src/core/)"]
    BEAT["beat.{h,c}<br/>beat_locate · f = 6 Hz"]
    SHOW["show.{h,c}<br/>Nodes M=2..7 · LED sign · show_after · Palette frame"]
    SCENE["scene.{h,c}<br/>5 Scenes (incl. SCENE_OUTRO=4) · ring_q16"]
    INPUT["input.{h,c}<br/>tilt_step · button_step · stall_step"]
  end
  subgraph TARGETS["Execution Targets"]
    KIT["Src/port/metronome/<br/>STM32F429I-DISC1 L8→RGB565<br/>PA0 EXTI0 · SPI5 TIM3 100 Hz"]
    PC["Src/port/pc/main.c<br/>SDL2 Audio + Video Bench"]
    APP["App/js/{beat,show,scene,lcd,main}.js<br/>Chrome Web Serial + Board ảo"]
    BOARD["Src/port/board/ (UC3)<br/>CubeMX, FreeRTOS, LTDC"]
  end

  ART --> SHOW & SCENE & APP
  BEAT --> SHOW --> SCENE
  INPUT --> SHOW
  CORE --> KIT & PC
  CORE -. "Parity vectors<br/>App/tests/gen_vectors.c" .-> APP
  CORE -. "Shared core + scene_machine.c" .-> BOARD
```

### Contracts & Boundaries

| Boundary | Interface | Direction | Contract Reference |
|---|---|---|---|
| `UC2 → UC1` | `SPZ1` byte stream (`sample_rate`, `meter`, `marks[]`, `pcm[]`) | Input to App & `beat_locate` | [[protocol]] |
| `UC1 → UC3` | Portable `Src/core/{beat,show,scene,input}` + `scene_machine.{h,c}` + `LinkSession` | Handoff into the board firmware | [[0006-raster-draws-dam-dam]], [[course-map]] |
| `UC1 ↔ UC4` | Deterministic FNV-1a frame/pose hashes (`gen_vectors.c` ↔ `parity.test.mjs`) + `demo_stats` SWD telemetry | Continuous verification | [[use-case-4]] |

---

## 2. Work Packages (`WP1.1`–`WP1.4`)

| WP | Scope | Artifacts | Invariants |
|---|---|---|---|
| `WP1.1` | 2-layer pixel art (`64 × 72`), 14-row neck lock, 8-colour Theme, 32-slot Palette | `Src/art/make_damdam.py`, `Src/art/damdam.h`, `Src/art/png/*.png`, `App/style.css` | 4 heads (`ART_HEAD`, `ART_HEAD_BACK`, `ART_HEAD_PANIC`, `ART_HEAD_SULK`); `ART_HEAD_BACK` matches front silhouette pixel-for-pixel; `style.css` CSS vars equal `show_palette[0..7]` |
| `WP1.2` | Integer choreography (`f = 6 Hz`), bar-closed Nodes (`M = 2..7`), cubic Bézier interpolation, glow, notes & beat-locked LED sign (`<tag>.SPZ`) | `Src/core/beat.{h,c}`, `Src/core/show.{h,c}`, `App/js/show.js`, `App/js/songtag.js` | Dancing cat scaled to `27/10` (`172 × 194 px`), `GROUND_Y = FOOT_Y - 27`; unknown Meter (`M = 0`) displays 2 unaccented beat dots; LED sign (`<tag>.SPZ`) steps strictly on Flip, freezes on pause, and darkens on glare/Outro; head clamped within neck slack |
| `WP1.3` | 5-Scene state machine (`Begin`, `Ready`, `Hole`, `Dance`, `Outro` = `SCENE_OUTRO = 4`), Song tag in Hole, `SCENE_HOLE_MIN_MS = 3000`, `3.6 s` Outro (`300 ms` turn → `2,200 ms` nap → `600 ms` spiral → `800 ms` ring) | `Src/core/scene.{h,c}`, `App/js/scene.js`, `App/js/lcd.js`, `Src/port/metronome/scene_{machine,draw}.{h,c}` | Unified `SCENE_OUTRO = 4` (same value in C, JS and Renode); `show_after()` / `rasterizeAfter()` use zoom-3 zero-lean contract (`-2..+5 px` nod); `spare` captured once on spiral entry; `Connect` sends `STOP` after first `HELLO_ACK` |
| `WP1.4` | Chrome App UI, AudioWorklet `Board ảo` (tilt, USER, RESET, 9-hole PAM8403 wiring), `F7` `USER` `PA0` pause/resume, `F8` `SPI5` Gyro Tilt | `App/index.html`, `App/js/{main,board-mock,kit-panel,session,transport,input}.js`, `Src/core/input.{h,c}`, `Src/port/metronome/{io,demo,main}.c` | `PA0` EXTI0 + `20 ms` debounce (`io_tick_1ms` at SysTick prio `0x0E`); `SPI5` `I3G4250D`/`L3GD20` 100 Hz (`TIM3` prio `0x0F`), 1 s zero-calibration, `2°/s` deadzone, `3 s` leak, `±30°` clamp, `20°/15°` panic hysteresis. One `USER` press stops playback at once and the next press resumes it. A standstill starts the `0.2 s` fall at `1.0 s` and the `ART_HEAD_SULK` glare at `1.2 s`. Rock the kit left and right without holding it tilted. |

### Interrupt and Timing Details in `Src/port/metronome/`

- **NVIC Priority Safety (`io.c`):** `SysTick_IRQn` is raised to priority `0x0E`, above `TIM3_IRQn` and `EXTI0_IRQn` (`0x0F`). `io_tick_1ms()` (SysTick) writes `now.presses` / `now.press_ms`, while `HAL_TIM_PeriodElapsedCallback` (`TIM3`) writes `now.mdeg` / `lean` / `panic` / `changed`. `io_take()` reads a coherent snapshot under `__disable_irq()`. Because `EXTI0` cannot preempt `SysTick`, clearing `button_armed` in `io_tick_1ms()` cannot lose a concurrent rising edge.
- **Exact Metronome Tempos (`demo.c`):** Every tempo in both default (`100, 90, 120, 100, 150, 140`) and `--measure` (`120, 60, 180, 100, 120, 105`) tables divides `22,050 × 60 = 1,323,000` with zero remainder, eliminating cumulative beat-mark drift across the demo loop.
- **High-Pass Filter Disabled (`io.c`):** `gyro_start()` explicitly disables the `I3G4250D`/`L3GD20` internal high-pass filter so slow steering-wheel turns are preserved before integration.

---

## 3. Verification

| Check | Method | Pass criterion |
|---|---|---|
| App tests | `node --test "App/tests/*.test.mjs"` | all pass |
| C unit tests | `Src/tests/` | all pass |
| C–JS parity | `App/tests/vectors.txt` against `gen_vectors.c` | equal bit for bit |
| Renode scenarios `K1`–`K8` | `Sim/tools/run_uc1.py` | all pass |
| Flip rate (`N4`) | `demo_stats` over SWD | `≥ 6 Flip/s`, none missed |
| Worst draw time | `demo_stats` over SWD | `< 167 ms` |
| Gyro drift at rest (`F8`) | `demo_stats` over SWD | none over `60 s` |
| Tilt to panel (`F8`) | `demo_stats` over SWD | `≤ 100 ms` |
| USER pause and glare (`F7`) | hand test on the kit | `≤ 100 ms`; glare at `1.2 s` |

---

## 4. Reproduction

```powershell
node --test "App/tests/*.test.mjs"
mingw32-make -C Src test
```

## Related Docs

- [[use-case/README|Use Cases Overview]] · [[scenes]] · [[protocol]] · [[0006-raster-draws-dam-dam]]
- Downstream consumers: [[use-case-3]], [[use-case-4]]
