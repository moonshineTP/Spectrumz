---
title: Link protocol and Spectrumz file
updated: 31-12-2026
tags: [spectrumz, protocol, link]
---

# Link protocol and Spectrumz file

One contract binds the App, the Board and the simulated Board. The Link is the ST-LINK virtual COM port at **921,600 baud, 8N1** ([ADR 0004](adr/0004-link-over-st-link-vcp.md)). All integers are little-endian.

## Spectrumz file

A Spectrumz file is the stream with its frames removed, so the App can save it and the stream can replay it byte for byte.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `SPZ1` |
| 4 | 4 | `sample_rate`, Hz (22,050) |
| 8 | 1 | `bits`, always 16 |
| 9 | 1 | `meter`, M = 2 to 7 beats per bar; 0 when unknown |
| 10 | 2 | reserved, zero |
| 12 | 4 | `total_samples` |
| 16 | 4 | `beat_count` |
| 20 | 4 | `first_downbeat`, index into the Beat marks of the first Downbeat |
| 24 | 4 × `beat_count` | Beat marks, ascending sample indices |
| … | 2 × `total_samples` | PCM, mono, signed 16-bit (s16le) |

The last Beat mark is a closing mark: the first grid point at or after `total_samples`, so the final beat keeps a full period and its Beat phase stays exact. A receiver accepts one mark at or past `total_samples`; Play never reaches it.

PCM is plain s16le, the same format as a WAV file, so the shared core plays it on the PC unchanged; the Board turns each sample into a 12-bit DAC code around mid-scale at the edge (`2048 + (sample * volume >> 12)`, volume 256 = full range). A PCM frame always carries an even number of bytes.

## Frame

| Field | Size | Note |
|---|---|---|
| `SYNC` | 1 | `0xA5` |
| `TYPE` | 1 | message type |
| `LEN` | 2 | payload length, at most 1,024 |
| payload | `LEN` | |
| `CRC` | 2 | CRC-16/CCITT-FALSE (poly `0x1021`, init `0xFFFF`) over `TYPE`, `LEN` and payload |

A receiver that sees a bad CRC drops the frame and scans for the next `SYNC`.

## Messages

| Type | Name | Direction | Payload |
|---|---|---|---|
| `0x01` | HELLO | App → Board | none |
| `0x02` | START | App → Board | file bytes 4–23 (20 bytes): `sample_rate`, `bits`, `meter`, reserved, `total_samples`, `beat_count`, `first_downbeat`; then, optionally, 4 bytes: the Song tag |
| `0x03` | BEATS | App → Board | up to 256 Beat marks, `u32` each |
| `0x04` | PCM | App → Board | up to 1,024 bytes of PCM |
| `0x05` | STOP | App → Board | none |
| `0x81` | HELLO_ACK | Board → App | `SPZ1`, `u16` firmware version, `u32` Playout buffer bytes, `u32` sample rate |
| `0x82` | STATUS | Board → App | `u8` state, `u8` reserved, `u16` Underruns, `u32` Play position, `u32` Credit, `u32` bytes buffered |
| `0x83` | LOG | Board → App | ASCII text |

The Song tag is a word of at most 4 ASCII letters or digits for the loading screen, padded with zeros. A Board takes START with or without it, so it checks for at least 20 bytes and never for exactly 20. The kit's `scene_draw()` takes the tag as a string.

Board states: `0` idle, `1` loading, `2` playing, `3` done, `4` paused.

## Play, step by step

```mermaid
sequenceDiagram
  participant A as App
  participant B as Board
  A->>B: HELLO
  B-->>A: HELLO_ACK (SPZ1, buffer bytes)
  A->>B: START
  A->>B: BEATS × ⌈beat_count / 256⌉
  loop while PCM remains
    B-->>A: STATUS (Credit) every 20 ms
    A->>B: PCM, only while bytes sent < Credit
  end
  Note over B: sounds once the Playout buffer is full or the stream has ended,<br/>and no sooner than 3 s (66,150 DAC samples) after START
  B-->>A: STATUS (state done)
```

**Credit** is cumulative: the total PCM bytes, counted from START, that the Board can hold right now. A lost STATUS costs nothing, because the next one carries a newer Credit. The **Play position** counts only samples actually sounded, so an Underrun pauses it and Beat phase stays locked to the sound.

**When sound starts.** The Board sounds at the later of two moments: the Playout buffer is full or the whole song has arrived, and 3 s after START. It counts that 3 s in DAC samples (66,150 at 22,050 Hz), which it outputs as silence meanwhile, so the wait runs on the same clock as the music. The kit already starts from three quarters of a full buffer, because a PCM frame lost on the way leaves a gap that the App, out of Credit, never fills. During the wait the state is loading (1), the Play position stays 0, and Credit stops growing once the buffer is full. The screen shows the wait on both sides, and the 3 s minimum lives in the shared scene constants.

## Pause

Only the Board starts and ends a pause, with its USER button; the App obeys. There is no pause message: the Board reports state paused (4) in STATUS, and flow control does the rest.

```mermaid
sequenceDiagram
  participant A as App
  participant B as Board
  Note over B: USER pressed: the DAC falls silent
  B-->>A: STATUS (state 4, Play position and Credit standing still)
  A->>B: PCM up to the last Credit, then nothing
  loop while paused
    B-->>A: STATUS every 20 ms
    A->>B: HELLO every 1 s
  end
  Note over B: USER pressed again: the DAC goes on at the next sample
  B-->>A: STATUS (state 2, Credit growing again)
  A->>B: PCM
```

- Nothing is lost and nothing repeats, because the Board stops reading its Playout buffer and the Credit follows the Play position. However long the pause is, the buffer cannot overflow.
- The Link stays alive: STATUS and HELLO go on, so neither side reaches its 3 s limit.
- The App's rule for a lost frame (a Play position standing still for 0.2 s after the last PCM) does not count time spent paused.
- STOP ends a paused song. If the App falls silent for 3 s during a pause, the Board drops the song and shows Begin.

A paused stream shows two things at once: the Board is a peer on the Link, not a loudspeaker, and a stalled stream recovers without a gap.

## Liveness

The App sends HELLO whenever 1 s passes without it sending any frame: while idle, after the last PCM, and after done. HELLO never changes the Board's state, except that it takes the Board from its Begin screen to Ready. Each HELLO gets a HELLO_ACK.

On Connect the App sends STOP right after the first HELLO_ACK. A page closed or reloaded in the middle of a song sends no STOP, and a new page that connects within 3 s would keep that song alive with its HELLOs, starved of PCM. In Ready a STOP changes nothing.

| Side | Silent for | Then |
|---|---|---|
| Board, idle, loading or paused | 3 s with no valid frame | drops any stream and shows Begin |
| Board, playing | 3 s with no valid frame | plays out the Playout buffer, then shows Begin |
| App, connected | 3 s with no HELLO_ACK or STATUS | shows Begin with "mất kết nối Board" |

## Lost PCM frame

A PCM frame carries no offset, so a frame dropped for a bad CRC is gone without a trace: later audio arrives 512 samples early, so from there to the end of the song the sound runs 23 ms ahead of the Dance for each lost frame, and the Board runs dry before `total_samples`. Left alone it would never report done, and the cat would glare for ever instead of going to sleep. The Board writes a LOG line for each dropped frame. So once all PCM is sent, `buffered` is 0 and the Play position has not moved for 0.2 s outside a pause, with STATUS coming in all that time, the App sends the missing samples, `total_samples` minus the Play position, as silence. The bytes sent then pass the Credit on purpose: the Board never got the lost ones, so the silence fits its empty buffer. The Board then reaches the end, reports done and walks through the Outro, and the App tells the user how many samples were lost. If silence does not help within 1.5 s, the App ends Play and sends STOP, so both sides show Ready. A drop is a fault signal, not an expected event: USB retries its own errors, so a loss points at a UART receive overrun on the Board. An offset field in PCM would let the Board fill the gap with silence and keep Beat phase; it stays out until a drop is seen on the bench.
