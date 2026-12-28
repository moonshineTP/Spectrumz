---
status: accepted
date: 28-12-2026
tags: [adr, architecture, rhythm]
---

# Beat analysis runs in the App; the Board follows a Beat map

The Spectrumz file carries PCM plus a Beat map (Beat marks as sample indices, the Meter, the Downbeats) that the App computes over the whole song before Play. Offline analysis sees each beat from both sides, so it is easier and more accurate than the causal tracker and online meter learner that Dam Dam v1.7 put on the MCU, and Dam Dam dances on the beat from the first bar. The Board keeps the real-time work: sounding PCM, counting samples, and flipping frames by Beat phase.

## Considered options

- PCM only, Board tracks beats as in v1.7: rejected, because real-time DSP on the MCU is the cost the lecturer flagged.
- Fully baked show, one frame index every 1/6 s: rejected, because it leaves the Board too little embedded work to defend.

## Consequences

- Beat phase becomes an exact interpolation, φ(n) = (n − bᵢ)/(bᵢ₊₁ − bᵢ), and the v1.7 flip rule k = ⌈60f/B⌉, j = ⌊φk⌋ carries over unchanged.
- The v1.7 cat states (mới nghe, bắt nhịp, quen) and the meter learner's warm-up drop out; beat and meter algorithms move to JavaScript.
- The v1.7 test ladder and F-measure scoring now grade the App's analysis, while firmware tests grade timing on the Board.
- The App finds the beats with `web-audio-beat-detector` 8.2.39, pinned. At 22,050 Hz the library breaks: after each peak it skips `sampleRate/4 − 1` = 5,511.5 samples, so every later index is fractional, it finds one peak, and it throws "no detectable beats". The App therefore analyses a 44,100 Hz copy (each sample doubled; the library's 240 Hz low-pass removes the images) and streams the 22,050 Hz PCM untouched.
