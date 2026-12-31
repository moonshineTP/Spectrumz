---
title: "Use Case 2: Spectrumz File Pipeline (Convert, Beat Map, Meter & SPZ1)"
updated: 31-12-2026
owner: Nguyễn Khắc Duy (202400100)
tags: [spectrumz, use-case, uc2, spz, audio, beat-tracking]
---

# Use Case 2: Spectrumz File Pipeline

**Owner:** Nguyễn Khắc Duy (`202400100`) · **Work Packages:** `WP2.1`–`WP2.4`

UC2 converts any browser-decodable `Source file` into a single `Spectrumz file` (`SPZ1`) holding `22,050 Hz` signed 16-bit mono PCM plus a closed `Beat map` (`Beat marks`, `Meter`, `first_downbeat`), offloading all floating-point DSP from the Board ([[0002-beat-analysis-in-the-app]]).

```mermaid
flowchart LR
  SRC["Source file<br/>mp3/wav/flac/ogg/m4a"]
  DEC["decodeMono()<br/>22,050 Hz Float32 mono"]
  UP["2× Sample Doubling<br/>44,100 Hz normalized"]
  DET["web-audio-beat-detector<br/>8.2.39 guess()"]
  GRID["beatGrid()<br/>+ closing Beat mark ≥ total"]
  BASS["bassAccents()<br/>Biquad LP 200 Hz"]
  MTR["estimateMeter()<br/>Meter + firstDownbeat"]
  SPZ["buildSpz() → SPZ1<br/>24 B header + marks + s16le PCM"]

  SRC --> DEC --> UP --> DET --> GRID --> BASS --> MTR --> SPZ
  DEC -- "toS16()" --> SPZ
  GRID --> SPZ
```

## Work Packages

| WP | Module & Functions | Behaviour | Notes |
|---|---|---|---|
| `WP2.1` | `App/js/convert.js` (`decodeMono`, `toS16`) | Uses Chrome `OfflineAudioContext(1, 1, 22050)` to decode and resample; plain channel average to mono; clipped `Int16Array`. | Exercised by the `Samples/` codecs (`wav/mp3/flac/ogg/m4a`). |
| `WP2.2` | `App/js/convert.js` (`detectTempo`, `beatGrid`, `tempoOfMarks`) | Pins `web-audio-beat-detector@8.2.39`; doubles samples to `44,100 Hz` and normalizes to full scale (avoids fractional `sampleRate/4 - 1` skip bug at `22,050 Hz` and `< 0.25` silence gate); generates drift-free grid plus one closing mark `≥ total`; `App/js/tempo.js` re-checks the tempo on the bass onsets for Meters 3, 5 and 7, then ranks tempi from 55 to 185 BPM and puts the first beat where bass and treble strike together (`pickBeat`). | Imports the detector from a CDN on the first `Convert` (`DETECTOR_URL`). |
| `WP2.3` | `App/js/convert.js` (`bassAccents`), `App/js/meter.js` (`foldMeans`, `estimateMeter`) | Low-pass biquad at `200 Hz` (`Q = 1/√2`), mean-square energy in `[-10 ms, +60 ms]` around each mark; `foldMeans()` averages the energies by place in the bar. | `estimateMeter()` chooses `M = 2..7` and the first Downbeat, and returns `meter = 0` when no candidate stands out; the App then shows `không rõ`. |
| `WP2.4` | `App/js/spz.js` (`buildSpz`, `parseSpz`, `spzSections`, `toWav`, `beatsText`) | Exact 24-byte `SPZ1` header (bytes `4..23` reused verbatim as the first 20 bytes of the `START` payload, which may add a 4-byte Song tag), ascending `u32` Beat marks, `s16le` PCM; WAV and `.beats.txt` export for `Src/port/pc`. | Round-trip tests live in `App/tests/`. |

## Test Dataset (`Samples/MANIFEST.md`)

Four redistributable levels, each in five audio formats (`wav`, `mp3`, `flac`, `ogg`, `m4a`).

| Level | Content | Use for `N1` |
|---|---|---|
| `L1-metronome` | 8 synthetic time signatures with `truth/*.beats` | scored against the truth beats |
| `L2-instrumental` | 6 light dance instrumentals, CC BY 4.0 | tempo against the composer's BPM; retakes |
| `L3-vietsong` | 10 Vietnamese vocal tracks, CC0 1.0 / CC BY 4.0 | retakes, and voices for the planted drums; no truth beats |
| `L4-worldsong` | 6 non-English vocal tracks, CC BY 3.0 / CC BY-SA 3.0 | retakes, and voices for the planted drums; no truth beats |

## Related Docs

- [[use-case/README|Use Cases Overview]] · [[protocol]] · [[0002-beat-analysis-in-the-app]]
- Consumers: [[use-case-1]], [[use-case-4]]
