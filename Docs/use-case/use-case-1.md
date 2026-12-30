---
title: "Use Case 1: Dam Dam Animation, App & Kit Interaction"
updated: 30-12-2026
status: merged (PR #2, PR #3)
owner: Phạm Gia Hưng (20230036)
tags: [spectrumz, use-case, uc1, verification]
---

# Use Case 1: Dam Dam Animation, App & Kit Interaction

**Owner:** Phạm Gia Hưng (`20230036`) · **Work Packages:** `WP1.1`–`WP1.4` · **Merged:** PR #2 (`621fc89`) and PR #3 (`a955c5f`)

UC1 delivers the visual, choreographic, browser-App, and kit-interaction vertical of Spectrumz: Dam Dam's two-layer pixel art, the shared integer choreography, LED song sign, and 5-Scene state machine (`Begin`, `Ready`, `Hole`, `Dance`, `Outro`) in `Src/core/`, the Chrome Web App with a bit-exact LCD mirror and Virtual Board (`App/`), and the standalone STM32F429I-DISC1 metronome demo (`Src/port/metronome/`) implementing `F7` (USER button) and `F8` (SPI5 gyroscope).

---

## 1. Architecture & Dataflow

```mermaid
flowchart TB
  ART["Src/art/make_damdam.py<br/>→ Src/art/damdam.h (2-layer art + 4 heads)"]
  subgraph CORE["Portable Integer C11 Core (Src/core/)"]
    BEAT["beat.{h,c}<br/>beat_locate · f = 6 Hz"]
    SHOW["show.{h,c}<br/>Nodes M=2..7 · LED sign · show_after · L8 raster"]
    SCENE["scene.{h,c}<br/>5 Scenes (incl. SCENE_OUTRO=4) · ring_q16"]
    INPUT["input.{h,c}<br/>tilt_step · button_step · stall_step"]
  end
  subgraph TARGETS["Execution Targets"]
    KIT["Src/port/board/Core/Src/<br/>STM32F429I-DISC1 L8→RGB565<br/>PA0 EXTI0 · SPI5 100 Hz · FreeRTOS"]
    PC["Src/port/pc/main.c<br/>SDL2 Audio + Video Bench"]
    APP["App/js/{beat,show,scene,lcd,main}.js<br/>Chrome Web Serial + Board ảo"]
    TGFX["Src/port/board/ (UC3)<br/>CubeMX, HAL and BSP"]
  end

  ART --> SHOW & SCENE & APP
  BEAT --> SHOW --> SCENE
  INPUT --> SHOW
  CORE --> KIT & PC
  CORE -. "Parity vectors<br/>App/tests/gen_vectors.c" .-> APP
  CORE -. "Shared core + scene_machine.c" .-> TGFX
```

### Contracts & Boundaries

| Boundary | Interface | Direction | Contract Reference |
|---|---|---|---|
| `UC2 → UC1` | `SPZ1` byte stream (`sample_rate`, `meter`, `marks[]`, `pcm[]`) | Input to App & `beat_locate` | [[protocol]] |
| `UC1 → UC3` | Portable `Src/core/{beat,show,scene,input}` + `scene_machine.{h,c}` + `LinkSession` | Handoff into the board firmware | [[0006-touchgfx-draws-dam-dam]], [[course-map]] |
| `UC1 ↔ UC4` | Deterministic FNV-1a frame/pose hashes (`gen_vectors.c` ↔ `parity.test.mjs`) + `screen_stats` SWD telemetry | Continuous verification | [[use-case-4]] |

---

## 2. Work Package Implementation Audit (`WP1.1`–`WP1.4`)

| WP | Scope | Implemented Artifacts | Key Invariants Verified |
|---|---|---|---|
| `WP1.1` | 2-layer pixel art (`64 × 72`), 14-row neck lock, 8-colour Theme, 32-slot Palette | `Src/art/make_damdam.py`, `Src/art/damdam.h`, `Src/art/png/*.png`, `App/style.css` | 4 heads (`ART_HEAD`, `ART_HEAD_BACK`, `ART_HEAD_PANIC`, `ART_HEAD_SULK`); `ART_HEAD_BACK` matches front silhouette pixel-for-pixel; `style.css` CSS vars equal `show_palette[0..7]` |
| `WP1.2` | Integer choreography (`f = 6 Hz`), bar-closed Nodes (`M = 2..7`), cubic Bézier interpolation, glow, notes & beat-locked LED sign (`<tag>.SPZ`) | `Src/core/beat.{h,c}`, `Src/core/show.{h,c}`, `App/js/show.js`, `App/js/songtag.js` | Dancing cat scaled to `27/10` (`172 × 194 px`), `GROUND_Y = FOOT_Y - 27`; unknown Meter (`M = 0`) displays 2 unaccented beat dots; LED sign (`<tag>.SPZ`, `08d6edf`) steps strictly on Flip, freezes on pause, and darkens on glare/Outro; head clamped within neck slack |
| `WP1.3` | 5-Scene state machine (`Begin`, `Ready`, `Hole`, `Dance`, `Outro` = `SCENE_OUTRO = 4`), Song tag in Hole, `SCENE_HOLE_MIN_MS = 3000`, `3.6 s` Outro (`300 ms` turn → `2,200 ms` nap → `600 ms` spiral → `800 ms` ring) | `Src/core/scene.{h,c}`, `Src/core/scene_machine.{h,c}`, `App/js/scene.js`, `App/js/lcd.js`, `Src/port/board/Core/Src/scene_draw.c` | Unified `SCENE_OUTRO = 4` (same value in C, JS and Renode `K8`); `show_after()` / `rasterizeAfter()` use zoom-3 zero-lean contract (`-2..+5 px` nod); `spare` captured once on spiral entry; `Connect` sends `STOP` after first `HELLO_ACK` (`ccc7992`) |
| `WP1.4` | Chrome App UI, AudioWorklet `Board ảo` (tilt, USER, RESET, 9-hole PAM8403 wiring), `F7` `USER` `PA0` pause/resume, `F8` `SPI5` Gyro Tilt | `App/index.html`, `App/js/{main,board-mock,kit-panel,session,transport,input}.js`, `Src/core/input.{h,c}`, `Src/port/board/Core/Src/{io,screen}.c` | `PA0` EXTI0 + `20 ms` debounce (`io_sample` in the `input` task); `SPI5` `I3G4250D`/`L3GD20` 100 Hz (same task), 1 s zero-calibration, `2°/s` deadzone, `3 s` leak, `±30°` clamp, `20°/15°` panic hysteresis. **Confirmed on kit (30-12-2026):** one `USER` press stops playback immediately, next press resumes; standstill triggers `0.2 s` fall at `1.0 s` and `ART_HEAD_SULK` glare at `1.2 s`. Counter-lean demo rule: rock kit left/right without holding. |

### Notable Architecture & Interrupt Details Observed in `Src/port/board/Core/Src/`

- **One writer per value (`io.c`):** the `input` task alone writes `now.mdeg` / `lean` / `panic`; the `screen` task copies them in one piece through `io_take()`, under `__disable_irq()`. `freertos.c` carries presses over in the queue `presses`. `EXTI0` can preempt the task, so `button_1ms()` takes its last look at the pin and clears `button_armed` with interrupts off: an edge in between then waits, and arms the debouncing right after.
- **Exact Metronome Tempos (`demo.c`):** Every tempo in both default (`100, 90, 120, 100, 150, 140`) and `--measure` (`120, 60, 180, 100, 120, 105`) tables divides `22,050 × 60 = 1,323,000` with zero remainder, eliminating cumulative beat-mark drift across the demo loop.
- **High-Pass Filter Disabled (`io.c:103-106`):** `gyro_start()` explicitly disables the `I3G4250D`/`L3GD20` internal high-pass filter so slow steering-wheel turns are preserved before integration.

---

## 3. Verification Record (30-12-2026)

### 3.1 Automated suites on `main` (`a955c5f`)

| Check | Evidence | Result |
|---|---|---|
| GitHub Actions `Build and test`, `Deploy App to Pages` | runs on `a955c5f` | green |
| App tests | `node --test "App/tests/*.test.mjs"` | `131/131` pass |
| C unit tests | `Src/tests/` | `44` cases (`3 + 14 + 8 + 19`) |
| C–JS parity | `App/tests/vectors.txt` against `gen_vectors.c` | `5,784` lines, equal bit for bit |
| Renode scenarios `K1–K8` | `Sim/tools/run_uc1.py`, reported on `08d6edf` | `31/31` pass |

### 3.2 Real-kit measurements (`Src/port/metronome/README.md`)

One STM32F429I-DISC1 kit (gyroscope `I3G4250D`), read over SWD from `demo_stats`, now called `screen_stats`. These builds predate the Outro and the LED sign.

| Metric | Target | Observed | Open point |
|---|---|---|---|
| Flip rate (`N4`), six songs | `≥ 6 Flip/s`, none missed | `6.000` (M=2,3,4,6), `6.667` (M=5), `7.000` (M=7); `0/452` missed | |
| Flip rate in use, `576 s` with tilts and pauses (`f7e77b9`) | `≥ 6 Flip/s` | `6.000–6.667`; `0/3,584` missed | re-check with the LED sign |
| Worst draw time (Spiral / Iris / Open Dance) | `< 167 ms` | `34 ms` / `23 ms` / `10 ms` | LED sign draw time not measured |
| Gyro drift at rest (`F8`) | none over `60 s` | `0.000°` over `69 s` | |
| Tilt to panel (`F8`) | `≤ 100 ms` | `56 ms` when nudged, `168 ms` once at `30°` | the limit is not shown to hold |
| USER pause and glare (`F7`) | `≤ 100 ms`, glare at `1.2 s` | behaviour confirmed on the kit | press-to-silence time not measured on the kit |

### 3.3 Open items

1. Watch a full round with the Outro and the LED sign on the real kit, and measure the sign's draw time.
2. TouchGFX port ([[0006-touchgfx-draws-dam-dam]]): the kit renders L8 to RGB565 through BSP, and the Tilt shear has no TouchGFX answer yet.
3. Sound over the Link on the real kit: the board firmware is tracked under [[use-case-3]].
4. After the viva: a longer `TILT_TAU_MS`, and one wording for Play (the LCD hint says "Nạp Spectrumz", the App button says "Phát").

---

## 4. Reproduction

```powershell
node --test "App/tests/*.test.mjs"
mingw32-make -C Src test
```

## Related Docs

- [[use-case/README|Use Cases Overview]] · [[scenes]] · [[protocol]] · [[0006-touchgfx-draws-dam-dam]]
- Downstream consumers: [[use-case-3]], [[use-case-4]]
