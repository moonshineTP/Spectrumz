---
status: accepted
date: 28-12-2026
tags: [adr, architecture, scope]
---

# Browser App replaces the USB-speaker path

Dam Dam prefeasibility v1.7 (23-11-2026) made the Board a UAC1 USB speaker: any host app played audio, the OS decoded it, and the Board alone tracked beat and meter from raw PCM. After a review with the lecturer on 28-12-2026, the team judged on-device audio handling too costly and moved decoding, plus any preprocessing the Board does not need to own, into a browser App that sends the Board one Spectrumz file per song.

## Consequences

- Chrome on the Host becomes a hard requirement, and only audio played through the App reaches the Board.
- The App, not the OS mixer, now fixes sample rate and sample format, so the Spectrumz file format is the one contract between the two halves.
- The v1.7 criteria "Tương thích" and "Tự chủ" lapse and need replacements before the success table is rewritten.
