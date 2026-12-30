---
title: "Use Case 4: Verification, Parity CI & Bench Measurement"
updated: 30-12-2026
status: ci-green-on-main
owner: Phạm Lâm Tùng (20235867)
tags: [spectrumz, use-case, uc4, qa, ci, verification]
---

# Use Case 4: Verification, Parity CI & Bench Measurement

**Owner:** Phạm Lâm Tùng (`20235867`) · **Work Packages:** `WP4.1`–`WP4.4`

UC4 owns automated regression gates (C unit tests, Cortex-M4F cross-compilation, C–JS bit-exact parity, GitHub Actions CI) and quantitative bench acceptance (`N1`–`N6`, `F7`, `F8`, VCP throughput, clock drift, DWT ISR timing, and `5 V` current).

## Automated Gate Matrix (Observed on 30-12-2026)

| Gate / Job | Runner / Tool | Scope | Observed Result |
|---|---|---|---|
| `windows-msys2` | GitHub Actions `windows-latest` | `mingw32-make -C Src test all` + `make_damdam.py` freshness + PC artifact upload | **PASS** on `main` (`a955c5f`), `44` C cases |
| `arm-core` | GitHub Actions `ubuntu-latest` | `arm-none-eabi-gcc -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -Wall -Wextra -Werror` over `Src/core/*.c` | **PASS** on `main`, 6 core `.c` files |
| `app` | GitHub Actions `ubuntu-latest` | `gen_vectors 4001` diff vs `App/tests/vectors.txt`, `metronome/build.py --test`, `node --test --test-timeout=60000 --test-force-exit` | **PASS** on `main`: `131` Node tests and `5` demo cases |

### Exact Test Counts (`main`, `a955c5f`)

| Suite | File | Cases |
|---|---|---:|
| C core | `Src/tests/test_link.c` | 3 |
| C core | `Src/tests/test_core.c` | 14 |
| C core | `Src/tests/test_scene.c` | 8 |
| C core | `Src/tests/test_input.c` | 19 |
| **C core subtotal** | `Src/tests/` | **44** |
| Kit demo (PC host) | `Src/port/metronome/test_demo.c` | 5 |
| App and parity | `App/tests/*.test.mjs` (11 files) | 131 |

## Parity Coverage

`App/tests/gen_vectors.c` locks Meters `0` to `7` and `App/js/input.js` to the C core, so a change on one side alone fails the `app` job. Documentation-only changes skip CI by design: `build.yml` runs for `Src/**`, `App/**`, `Samples/**` and the workflow file.

## Bench Measurement Checklist (Remaining Before Viva `31-12-2026`)

| Measurement | Method | Pass Threshold | Dependency | Status |
|---|---|---|---|---|
| `N1` F-measure suite | `App/js/check.js` on ground-truthed real tracks | `F ≥ 0.80` in `±70 ms` | UC2 | `L1` 8/8 Meters pass (`0.991–0.994`); real tracks open |
| VCP sustained throughput | Stream `10 MB` over ST-LINK VCP, divide by wall time | `≥ 52.9 KB/s` (target `88.2 KB/s`) | UC3 | Open |
| Sample clock drift | Compare Board `Play position` vs Host wall clock at `60 s` | `< 200 ppm` | UC3 | Open |
| `5 V` Speaker chain current | Inline ammeter on `P1-2` at max volume (UM1670 §7.4) | `< 100 mA` (else cap gain / external supply) | UC3 | Open (amp hardware pending) |
| DAC DMA ISR & `.map` | DWT cycle counter in ISR; inspect linker `.map` SRAM | ISR `≪ 11.6 ms`; SRAM within 192 KB + 64 KB CCM | UC3 | Open |
| `N2` 10-min continuous play | Read `STATUS.underruns` after `10 min` stream | `0` Underruns | UC3 | Open |
| `N6` startup wait | Measure `Play` click to first speaker output | `3.0–3.5 s` | UC3 | Open |
| `N3` audio–visual lock | 240 fps camera capturing speaker click + LCD Flip `j = 0` | `±40 ms` | UC3 | Open |
| `N4` + `F7` + `F8` on final image | SWD `screen_stats` + hand test on the final board binary | `≥ 6 Flip/s`, `20/20` presses `≤ 100 ms`, `> 1.2 s` glare, `0` drift `60 s` | UC1 / UC3 | Partial (`1bc9a72` N4 & rest drift done; final image re-test open) |

## Related Docs

- [[use-case/README|Use Cases Overview]] · [[use-case-1]] · [[use-case-2]] · [[use-case-3]]
- [[README|Documentation Index]]
