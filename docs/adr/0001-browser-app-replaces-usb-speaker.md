---
status: accepted
date: 28-12-2026
updated: 29-12-2026
tags: [adr, architecture, scope]
---

# Browser App owns Convert and offline preprocessing

Running the Board as a standalone USB speaker (Host OS decodes audio, Board tracks tempo and Meter in real time from raw PCM) places disproportionate audio-processing cost on the Board. Instead, decoding and offline preprocessing live in the browser App, which runs Convert on each Source file to produce one Spectrumz file for the Board.

## Consequences

- Chrome on the Host is required, and audio reaches the Board through the App.
- The App fixes the sample rate and sample format, so the Spectrumz file is the single data contract between App and Board.
- The Board keeps only sample-timed real-time work: feeding the Speaker chain through the DAC, granting Credit, tracking Play position and Beat phase, and performing Dam Dam Flips on TouchGFX.
