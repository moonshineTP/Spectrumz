---
status: accepted
date: 28-12-2026
updated: 29-12-2026
tags: [adr, architecture, delivery]
---

# Spectrumz files stream through a 1.49-second Playout buffer

On Play the App streams the Spectrumz file over the Link to the Board instead of uploading it whole. Streaming removes the song-length cap that 8 MB SDRAM imposes on a whole-file upload (about 3 minutes at 22.05 kHz, 16-bit mono) and avoids a ~29 s per minute transfer wait over the Link, while a 1.49 s Playout buffer in on-chip RAM rides out short stalls of the Link or Chrome tab. It holds 32,768 samples (64 KB): a power of two, so the ring index is a bitmask, and an exact fit for the 64 KB CCM, which only the CPU accesses.

## Considered options

- Whole-file upload, then Play: the simplest protocol, and the Board needs no Host while sounding; rejected for the ~3-minute SDRAM cap and ~29 s/min wait over the Link.
- Bare stream with a shallow buffer: rejected, because any Chrome tab stall causes an Underrun.

## Consequences

- The Board paces the stream by granting Credit over the Link ([ADR 0004](0004-link-over-st-link-vcp.md)), preventing buffer overflow and clock drift.
- The Beat map travels ahead of the PCM, so every Beat mark is in RAM before its sample sounds.
- The Board fills the Playout buffer in ~0.72 s but holds the Hole Scene for at least 3 s after START (66,150 silent DAC samples) before starting sound, keeping the transition visible and timed on the DAC clock.
- The Speaker chain trails the App by up to the Playout buffer depth, so the App's waveform cursor follows the Play position reported by the Board, not the sent byte count.
- The App tab stays open for the duration of Play, and stopping mid-song sends `STOP` over the Link.
