---
title: "Use Case 4: Verification, Parity CI & Bench Measurement"
updated: 31-12-2026
owner: Phạm Lâm Tùng (20235867)
tags: [spectrumz, use-case, uc4, qa, ci, verification]
---

# Use Case 4: Verification, Parity CI & Bench Measurement

**Owner:** Phạm Lâm Tùng (`20235867`) · **Work Packages:** `WP4.1`–`WP4.4`

UC4 owns automated regression gates (C unit tests, Cortex-M4F cross-compilation, C–JS bit-exact parity, GitHub Actions CI) and quantitative bench acceptance (`N1`–`N6`, `F7`, `F8`, VCP throughput, clock drift, DWT ISR timing, and `5 V` current).

## Automated Gates

| Gate / Job | Runner / Tool | Scope |
|---|---|---|
| `windows-msys2` | GitHub Actions `windows-latest` | `mingw32-make -C Src test all` + `make_damdam.py` freshness + PC artifact upload |
| `arm-core` | GitHub Actions `ubuntu-latest` | `arm-none-eabi-gcc -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -Wall -Wextra -Werror` over `Src/core/*.c` |
| `app` | GitHub Actions `ubuntu-latest` | `gen_vectors 4001` diff vs `App/tests/vectors.txt`, `metronome/build.py --test`, `node --test --test-timeout=60000 --test-force-exit` |

### Suites

| Suite | Files |
|---|---|
| C core | `Src/tests/test_link.c`, `test_core.c`, `test_scene.c`, `test_input.c`, `test_board.c` |
| Board stage (PC host) | `Src/tests/test_stage.c` |
| Kit demo (PC host) | `Src/port/metronome/test_demo.c` |
| App and parity | `App/tests/*.test.mjs` |

## Parity Coverage

`App/tests/gen_vectors.c` locks Meters `0` to `7` and `App/js/input.js` to the C core, so a change on one side alone fails the `app` job. Documentation-only changes skip CI by design: `build.yml` runs for `Src/**`, `App/**`, `Samples/**` and the workflow file.

## Bench Measurements

| Measurement | Method | Pass Threshold | Dependency |
|---|---|---|---|
| `N1` F-measure suite | `App/js/check.js` on songs whose beats are known (built-in, synthesized, planted drums); the team's gate on all of `Samples`, against Beat This! 1.1.0 on real songs, and retakes (`App/tests/bench.html`) | `F ≥ 0.80` in `±70 ms` | UC2 |
| VCP sustained throughput | Stream `10 MB` over ST-LINK VCP, divide by wall time | `≥ 52.9 KB/s` (target `88.2 KB/s`) | UC3 |
| Sample clock drift | Compare Board `Play position` vs Host wall clock at `60 s` | `< 200 ppm` | UC3 |
| `5 V` Speaker chain current | Inline ammeter on `P1-2` at max volume (UM1670 §7.4) | `< 100 mA` (else cap gain / external supply) | UC3 |
| DAC DMA ISR & `.map` | DWT cycle counter in ISR; inspect linker `.map` SRAM | ISR `≪ 11.6 ms`; SRAM within 192 KB + 64 KB CCM | UC3 |
| `N2` 10-min continuous play | Read `STATUS.underruns` after `10 min` stream | `0` Underruns | UC3 |
| `N6` startup wait | Measure `Play` click to first speaker output | `3.0–3.5 s` | UC3 |
| `N3` audio–visual lock | 240 fps camera capturing speaker click + LCD Flip `j = 0` | `±40 ms` | UC3 |
| `N4` + `F7` + `F8` on final image | SWD `screen_stats` + hand test on the final board binary | `≥ 6 Flip/s`, `20/20` presses `≤ 100 ms`, `> 1.2 s` glare, `0` drift `60 s` | UC1 / UC3 |

## Related Docs

- [[use-case/README|Use Cases Overview]] · [[use-case-1]] · [[use-case-2]] · [[use-case-3]]
- [[README|Documentation Index]]
