---
status: accepted
date: 28-12-2026
updated: 31-12-2026
tags: [adr, architecture, rhythm]
---

# Beat analysis runs in the App; the Board follows a Beat map

The Spectrumz file carries PCM plus a Beat map (Beat marks as sample indices, Meter, and Downbeats) that the App computes over the whole Source file during Convert, before Play. Offline analysis sees each beat from both sides, so it is simpler and more accurate than causal tracking on the Board, and Dam Dam performs its Dance on the beat from the first bar. The Board keeps the real-time work: sounding PCM through the Speaker chain, tracking Play position, and timing Flips by Beat phase.

## Considered options

- PCM only, Board tracks beats online: rejected, because real-time DSP on the Board adds disproportionate complexity.
- Precomputed Flip stream (one frame index every 1/6 s): rejected, because it leaves the Board too little embedded work to defend.

## Consequences

- Beat phase becomes an exact interpolation, φ(n) = (n − bᵢ)/(bᵢ₊₁ − bᵢ), with integer Flip rule k = ⌈f · span / fₛ⌉ (floor f = 6 Hz), j = ⌊into · k / span⌋.
- Beat and Meter algorithms run in JavaScript with zero warm-up delay on the Board.
- F-measure scoring (±70 ms, target F ≥ 0.80) grades the App's Beat map, while firmware tests grade timing on the Board.
- That score needs known beats, so only built-in and synthesized songs get one. Every other song is analysed again after a known change of speed and length (a retake). Two answers that both pass N1 agree to at least F = 0.50 within ±140 ms, so a lower agreement proves a failure without any marked beats. The same answer each time proves nothing.
- The App finds beats with `web-audio-beat-detector` 8.2.39, pinned. At 22,050 Hz the library breaks: after each peak it skips `sampleRate/4 − 1` = 5,511.5 samples, so every later index is fractional, it finds one peak, and it throws "no detectable beats". The App therefore analyses a 44,100 Hz copy (each sample doubled; the library's 240 Hz low-pass removes the images) and streams the 22,050 Hz PCM untouched.
- The library keeps the loudest peaks only and stops at 30. When the Downbeats alone make 30, it times bars, then doubles that rate into 90 to 180 BPM, which misses the beat in bars of 3, 5 or 7. `App/js/tempo.js` tries tempo × M / 2^k for those M on the bass onsets, and replaces the library's tempo only when another one scores F ≥ 0.80 there and beats it.
- That check needs a bass onset on most beats and a true tempo within 90 to 180 BPM. A slow song, or a waltz with bass on the Downbeat only, passes it unchanged and is left to the next step.
- The library answers 90 to 180 BPM only and follows the loudest bass, so it reads slow songs twice as fast, waltzes at 4/3, and puts the first beat between the beats. `pickBeat()` in `App/js/tempo.js` lists the tempi that fit the bass (under 200 Hz) or the treble (over 2,000 Hz), the library's among them, and ranks them with 28 measurements whose weights were learnt off line. It answers 55 to 185 BPM. The first beat is where both bands strike hardest together, so a bass line that plays only between the beats still misleads it.
