# Spectrumz

Drop any song into the App, press play, and the Dam Dam cat dances to it on an STM32F429I-DISC1 while the song plays through a passive speaker.

- **App:** <https://moonshinetp.github.io/Spectrumz/App/> (Chrome)
- **Team:** Hug, IT4210 Embedded Systems final project

## How it fits together

```mermaid
flowchart LR
  S["Source file<br/>mp3, flac, wav, ..."] --> A["App in Chrome<br/>Convert"]
  A -->|"Spectrumz file, one cable"| B["Board<br/>STM32F429I-DISC1"]
  B --> P["Amplifier + passive speaker"]
  B --> L["ILI9341 LCD<br/>Dam Dam dances"]
```

The App takes the hard audio work off the Board: it decodes every format the browser knows and hands the Board one Spectrumz file. The words used here are defined in [CONTEXT.md](CONTEXT.md), and the reason for this split is in [ADR 0001](docs/adr/0001-browser-app-replaces-usb-speaker.md).

## Layout

| Path | Holds | State |
|---|---|---|
| `app/` | web App, served at `/Spectrumz/App/` | placeholder |
| `firmware/` | Makefile project on ST HAL and BSP, built by CI | planned |
| `docs/adr/` | architecture decisions, one file each | 0001 |
| `CONTEXT.md` | shared vocabulary and open questions | seeded |
| `.github/workflows/pages.yml` | deploys `app/` to GitHub Pages | live |

## Development

```mermaid
flowchart LR
  L["Design laptop<br/>code, host tests"] -->|git push| G["GitHub<br/>CI builds firmware<br/>Pages serves the App"]
  L -->|"flash via USB-C adapter"| B["Board"]
  G -->|pull or CI artifact| W["Workstation"]
  W -->|flash| B
```

All code lives in git and builds with Make, with no CubeMX step, and either bench flashes the same image ([ADR 0005](docs/adr/0005-make-build-any-bench-flashes.md)). Firmware logic that touches no register is unit-tested on the host, and the App's simulated Board runs the whole Play flow without hardware.

## Status

Design phase, started 28-12-2026. Open questions sit under *Flagged ambiguities* in [CONTEXT.md](CONTEXT.md) and close one by one as decisions land.
