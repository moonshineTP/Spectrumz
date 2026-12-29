---
status: accepted
date: 28-12-2026
tags: [adr, architecture, delivery]
---

# Spectrumz files stream through a 2-second Playout buffer

On Play the App streams the Spectrumz file to the Board instead of uploading it whole. Streaming removes the song-length cap that SDRAM puts on a whole-file upload (about 3 minutes at 22.05 kHz, 16-bit mono) and starts sound within about 2 s, while a ~1.5 s Playout buffer in on-chip RAM rides out short stalls of the link or the Chrome tab. It holds 32,768 samples (64 KB): a power of two, so the ring index is a mask, and small enough for the 64 KB CCM, which only the CPU touches.

## Considered options

- Whole-file upload, then play: the simplest protocol, and the Board needs no Host while sounding; rejected for the length cap and the wait, about 3 s per minute of music over USB full speed.
- Bare stream with a shallow buffer: rejected, because any tab stall turns into an Underrun.

## Consequences

- The Board must pace the stream, so the link needs flow control; the link decision settles how.
- The Beat map travels ahead of the PCM, so every Beat mark is known before its sample sounds.
- The speaker trails the App by up to the buffer depth, so any playhead, waveform or lyrics in the App follow the Play position the Board reports, not the send position.
- The App and its tab stay open for the whole song, and pause and seek become commands on the link.
