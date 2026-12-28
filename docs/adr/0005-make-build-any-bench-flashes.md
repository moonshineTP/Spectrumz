---
status: accepted
date: 28-12-2026
tags: [adr, workflow, build]
---

# Firmware builds from git with Make, and any bench flashes it

All code (App, firmware, Makefile, CI) lives in git, and the firmware is a plain Makefile project on ST's HAL and BSP with no CubeMX step: CubeMX code generation preceded a blue screen on the design laptop on 28-11-2026, and a generated project ties the build to one machine's IDE. GitHub Actions builds the firmware image, and a bench flashes it with STM32CubeProgrammer. The design laptop is a bench through a USB-C to USB-A adapter, since its own USB-A ports are dead (ST-LINK and SWD checked on 28-12-2026), and the workstation is a second bench that pulls from GitHub.

## Consequences

- Firmware splits into a portable core (Beat phase, Credits, choreography, protocol) unit-tested on the host in seconds, and thin hardware glue tested on a bench.
- The App ships a simulated Board, so the whole Play flow runs without hardware.
- Clock tree and pin setup that CubeMX would generate are written by hand and checked against the reference manual and UM1670.
