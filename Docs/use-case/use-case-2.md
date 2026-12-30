---
title: "Use Case 2: Spectrumz File Pipeline (Convert, Beat Map, Meter & SPZ1)"
updated: 30-12-2026
status: baseline-audited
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

## Work Package Status (Observed in Repo on 30-12-2026)

| WP | Module & Functions | Implemented Behavior | Open Gaps / Audit Notes |
|---|---|---|---|
| `WP2.1` | `App/js/convert.js` (`decodeMono`, `toS16`) | Uses Chrome `OfflineAudioContext(1, 1, 22050)` to decode and resample; plain channel average to mono; clipped `Int16Array`. | Verified via 4-level `Samples/` codecs (`wav/mp3/flac/ogg/m4a`). |
| `WP2.2` | `App/js/convert.js` (`detectTempo`, `beatGrid`, `tempoOfMarks`) | Pins `web-audio-beat-detector@8.2.39`; doubles samples to `44,100 Hz` and normalizes to full scale (avoids fractional `sampleRate/4 - 1` skip bug at `22,050 Hz` and `< 0.25` silence gate); generates drift-free grid plus one closing mark `≥ total`; `App/js/tempo.js` re-checks the tempo on the bass onsets for Meters 3, 5 and 7. | Requires internet CDN import on first `Convert` (`DETECTOR_URL`). |
| `WP2.3` | `App/js/convert.js` (`bassAccents`), `App/js/meter.js` (`foldMeans`, `estimateMeter`) | Low-pass biquad at `200 Hz` (`Q = 1/√2`), mean-square energy in `[-10 ms, +60 ms]` around each mark; `foldMeans()` tested in Node. | **`estimateMeter()` is still a stub returning `{meter: 0, firstDownbeat: 0}`**, and `METERS = [2, 3, 4]` has not been expanded or reconciled with `M = 2..7`. |
| `WP2.4` | `App/js/spz.js` (`buildSpz`, `parseSpz`, `spzSections`, `toWav`, `beatsText`) | Exact 24-byte `SPZ1` header (bytes `4..23` reused verbatim as `START` payload), ascending `u32` Beat marks, `s16le` PCM; WAV and `.beats.txt` export for `Src/port/pc`. | Round-trip tested in `App/tests/` (`131/131` Node tests pass on `main`). |

## Test Dataset & Criterion `N1` Evidence (`Samples/MANIFEST.md`)

Merged via PR #4 (`feat/samples`) and PR #5 (`chore/samples-rename`): four redistributable levels (`L1-metronome`, `L2-instrumental`, `L3-vietsong`, `L4-worldsong`), each packaged in 5 audio formats.

| Level | Observed Coverage (`Samples/MANIFEST.md`) | Audit Observation |
|---|---|---|
| `L1-metronome` | All eight Meters score `F = 0.991–0.994` (`±70 ms`) | Before `tempo.js`, `3/8`, `5/4` and `7/8` read `0.398`, `0.305` and `0.184`: the library timed bars instead of beats. |
| `L2-instrumental` | 6 CC BY 4.0 clips vs. composer BPM | `Casa Bossa Nova` (116 vs 116.21) and `Glee Club Polka` (116 vs 115.99) match tightly; 3 waltzes (`3/4`) and `Samba Isobel` (`2/4`, 95 vs 152.28) diverge sharply — confirms `N1` cannot rely on raw default detector output without careful validation. |
| `L3-vietsong` & `L4-worldsong` | 10 Vietnamese + 6 international vocal tracks | No ground-truth `.beats` files yet; usable for format/Convert stress testing, not yet for quantitative `N1` scoring. |

## Related Docs

- [[use-case/README|Use Cases Overview]] · [[protocol]] · [[0002-beat-analysis-in-the-app]]
- Consumers: [[use-case-1]], [[use-case-4]]
