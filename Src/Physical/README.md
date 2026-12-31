# Physical: tests for the real kit

`kit.py` is the one command line for everything here. It answers two questions, kept apart so that a red line points at the wire or at the code:

| Command | Question | Needs |
|---|---|---|
| `python kit.py wiring` | Are the wires right? | the kit, STM32CubeIDE; any firmware |
| `python kit.py tone` | Does the speaker sound? Plays 440 Hz for a second | the same, and the amplifier |
| `python kit.py link` | Does the firmware speak [the protocol](../../Docs/protocol.md)? | the kit with the live firmware |
| `python kit.py link --sim` | Does `core/board.c` speak it? | a 64-bit gcc, no kit |
| `python kit.py reset` | | the kit, STM32CubeIDE |

Close the App and any debug session first. The kit's COM port and an STM32CubeIDE in `C:/ST` are found by themselves; `--port` and `--ide`, or `CUBEIDE_DIR`, override them. For the whole bring-up in Vietnamese, step by step, see [HUONG-DAN.md](HUONG-DAN.md). `PASS` and `FAIL` are verdicts; `----` is a measurement without one. A module that is not wired is only a failure when you ask for it: `python kit.py wiring --expect speaker rtc`.

## Wires

Pull the USB cable before wiring.

| Module | Module pin → kit |
|---|---|
| PAM8403 amplifier | `power +` → `5V` (`P1-2`), `power −` → `P1-64`, `B` → `PA5` = **`P2-21`**, `G` → `P2-64`; `rout +` and `rout −`, the outputs of `B`, go to the speaker only |
| TinyRTC (DS1307, AT24C32) | `VCC` → `5V` (`P1-1`), `GND` → `P1-63`, `SCL` → `PA8` (`P1-53`), `SDA` → `PC9` (`P1-54`) |
| SPI flash | `VCC` → `3V` (`P2-1`), `GND` → `P2-63`, `CS` → `PE4`, `CLK` → `PE2`, `DO` → `PE5`, `DI` → `PE6` |

- `P2-21` is the inner pin of the row printed "PA4". The outer one is the display's VSYNC.
- `PA5` stands 4 V at most, so 5 V must never reach it.
- The speaker never goes straight to `PA5`: the DAC needs a load of 5 kΩ or more.

## Sound, safely

- **Capacitor first.** The DAC rests at 1.46 V. Without a capacitor in the amplifier's input, that would become a direct current through the speaker, so `tone` plays only after it has seen the capacitor. Turn the volume knob to the middle: near zero it hides the capacitor.
- **Level.** The kit's 5V pin gives 100 mA (UM1670, 7.4). By the PAM8403 datasheet, at full gain and with 4 Ω, that is a sine of 148 DAC codes; `tone` uses 98.

## Files

| File | Content |
|---|---|
| `kit.py` | the command line |
| `wiring.py` | loads the probe through the ST-LINK and judges its numbers |
| `wiring_probe.{c,ld}` | the probe: runs from SRAM, so the firmware in Flash stays |
| `link.py` | plays the App's part of the protocol |
| `link_sim.c` | `core/board.c` as a PC library for `link --sim` |

The probe works on registers instead of the HAL, because it puts pins in states the HAL drivers never use. It is a bench tool and no part of the firmware.
