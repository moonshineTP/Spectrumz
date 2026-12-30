---
title: Spectrumz context
updated: 29-12-2026
tags: [spectrumz, glossary]
---

# Spectrumz

A web App converts any audio file into a Spectrumz file and sends it to the Board, which plays it through an amplifier and a passive speaker while Dam Dam dances on the LCD.

> **Outbound hygiene (for all agents and authors):** Every external deliverable (`Report/spec/spec.pdf`, `Report/report/report.pdf`) must be self-contained. Never cite internal repository documents (`CONTEXT.md`, `docs/adr/`, `docs/protocol.md`, `docs/course-map.md`) or obsolete predecessor drafts in deliverables.

## Language

### Parts

**App**:
The Spectrumz web page at `moonshinetp.github.io/Spectrumz/App`, running in Chrome on the Host.
_Avoid_: website, client, frontend

**Host**:
The computer whose Chrome runs the App and holds the cable to the Board.
_Avoid_: PC, máy chủ, máy tính

**Board**:
The STM32F429I-DISC1 kit running Spectrumz firmware, with its on-board ILI9341 LCD.
_Avoid_: device, thiết bị, stm32, MCU

**Speaker chain**:
The amplifier and passive speaker that turn the Board's audio output into sound.
_Avoid_: loa or ampli on their own

**Link** (đường truyền):
The ST-LINK cable and its virtual COM port, carrying the stream to the Board and reports back to the App.
_Avoid_: USB, serial, cổng COM on their own

### Files

**Source file**:
An audio file the user gives the App, in any format the browser can decode.
_Avoid_: input, song file, track

**Spectrumz file**:
The file the App makes from one Source file, holding PCM plus a Beat map, and the only payload the Board accepts.
_Avoid_: converted file, intermediate format

**Song tag** (mã bài hát):
A word of 3 or 4 letters the App makes from the song's name and shows while the song loads; two songs may share one.
_Avoid_: song ID, song code

### Rhythm

**Beat map**:
The Beat marks, Meter and Downbeats the App finds over a whole song before Play.
_Avoid_: beat track, timeline

**Beat mark** (dấu nhịp):
The index of the PCM sample at which one beat starts.
_Avoid_: beat time, timestamp in seconds

**Meter** (trường canh):
The number M of beats per bar, from 2 to 7; 0 when unknown.
_Avoid_: time signature, nhịp điệu

**Downbeat** (nhịp mạnh):
The first beat of a bar.
_Avoid_: strong beat, accent

**Play position**:
The index of the PCM sample the Speaker chain is sounding now.
_Avoid_: playback time, current time

**Beat phase** (pha nhịp):
How far the Play position has moved through the current beat, from 0 to 1.
_Avoid_: progress, beat percent

### Actions

**Convert**:
The App turning one Source file into one Spectrumz file, Beat map included.

**Connect**:
The App opening the Link in Chrome and confirming by handshake that a Spectrumz Board answers.

**Play**:
The user pressing play in the App, which starts streaming one Spectrumz file to the Board.

### Delivery

**Playout buffer** (đệm phát):
The on-chip RAM ring on the Board holding PCM that has arrived but not yet sounded, about 1.5 s deep.
_Avoid_: cache, FIFO

**Underrun** (cạn đệm):
The Playout buffer running empty during Play, heard as a gap.
_Avoid_: lag, glitch

**Pause** (tạm dừng):
A stop of the sound that the Board starts and ends with its USER button. The Play position and Credit stand still, so the App stops sending by itself, and the song goes on from the same sample.
_Avoid_: Stop, which ends the song; stall, which nobody asked for

**Credit**:
The number of bytes the Board says its Playout buffer can take now.
_Avoid_: ack, window, quota

### Show

**Dam Dam**:
The pixel-art cat the Board draws on its LCD.
_Avoid_: mascot, pet, sprite, mèo

**Palette**:
The fixed set of colors, baked into the firmware, that every Dam Dam frame uses. It holds the Theme, a fade ramp for Snow and one for Holly, and Dam Dam's own tones.
_Avoid_: dải màu, color range

**Theme**:
The eight UI colours, ranked by screen share, that the Board's screens and the App share: Espresso, Mocha, Snow, Sand, Stone, Ash, Ink and Holly (the Downbeat red).
_Avoid_: colour scheme, skin, bảng màu

**Scene** (cảnh):
One of the five screens that the Board and the App walk through together. **Begin**: Dam Dam turned away and dozing, waiting for Connect. **Ready**: connected, Dam Dam looking over its shoulder, waiting for a song and Play. **Hole**: the screen spirals into a loading ring for at least 3 s while the Playout buffer fills. **Dance**: the show, until Stop or the song ends. **Outro**: after the last sample Dam Dam turns its back and sleeps, then a short Hole leads back to Ready.
_Avoid_: page, view, mode, màn hình

**Tilt** (độ nghiêng):
How far the kit is turned like a steering wheel, screen towards the viewer, at most 30° either way. The gyroscope measures turn rates only, so the Tilt is their sum, and it leaks back to upright in a few seconds. During Dance it leans Dam Dam over feet that stay put; past 20° the face is startled.
_Avoid_: rotation, góc xoay, gyro

**Flip** (lật khung):
One change of Dam Dam's frame, timed by Beat phase.
_Avoid_: tick, refresh, redraw

**Dance** (điệu nhảy):
The motion Dam Dam repeats once per bar for a whole song, fixed by the Meter: **Vô Tư** for M = 2, **Du Dương** for M = 3, **Hào Hứng** for M = 4. Meters 5, 6 and 7 are danced as groups of 2 and 3 beats, Vô Tư for a 2 and Du Dương for a 3.
_Avoid_: role, animation, mode

**Node** (nút):
The pose Dam Dam reaches exactly on one beat. A bar has as many Nodes as its Meter, and the path through them closes at the end of the bar.
_Avoid_: keyframe, key pose, anchor

## Relationships

- One **Source file** converts into exactly one **Spectrumz file**.
- A **Spectrumz file** holds PCM and exactly one **Beat map**.
- A **Beat map** holds one **Beat mark** per beat and one **Meter** per song; counting from the first **Downbeat**, every M-th **Beat mark** is a **Downbeat**.
- The **Meter** alone picks the **Dance**, which has one **Node** per beat of the bar; an unknown **Meter** falls back to **Hào Hứng** without a **Downbeat** accent.
- The **Board** derives **Beat phase** from the **Play position** and the two **Beat marks** around it.
- A **Play** streams one **Spectrumz file** to the **Board**, **Beat map** first, then PCM.
- The **Board** starts sounding once its **Playout buffer** is full or the stream has ended, and never sooner than 3 s after START, so the **Play position** trails the stream by up to the buffer depth and the wait before the music is at least 3 s.
- The **App** sends PCM only within the last **Credit** the **Board** granted, and the **Board** reports its **Play position** back over the same **Link**.
- Every **Dam Dam** frame draws only from the **Palette**.
- The **App** and the **Board** always show the same **Scene**; each of **Begin**, **Ready** and **Hole** waits for one App action or condition, and a lost **Link** sends both back to **Begin**.

## Example dialogue

> **Dev:** "When the user drops an mp3 into the **App**, does the **Board** ever see the mp3?"
> **Domain expert:** "No. The **App** converts the **Source file** into a **Spectrumz file**, and the **Board** only ever receives **Spectrumz files**."
> **Dev:** "So the **Board** still has to find the beat?"
> **Domain expert:** "No, the **Beat map** already holds every **Beat mark**. The **Board** only compares its **Play position** with them to get the **Beat phase**, and flips Dam Dam's frame by that."

## Flagged ambiguities

- **Spectrumz file** content: resolved 28-12-2026, PCM plus a **Beat map** ([ADR 0002](docs/adr/0002-beat-analysis-in-the-app.md)).
- "gửi file" on **Play**: resolved 28-12-2026, the file streams through a ~1.5 s **Playout buffer** ([ADR 0003](docs/adr/0003-stream-through-playout-buffer.md)).
- Animation rate: resolved 28-12-2026, 6 Hz is the floor f of the flip rule. Each beat holds k = ⌈60f/B⌉ **Flips** at **Beat phase** j/k, so Dam Dam changes frame 6 to under 9 times a second for tempos up to 180 BPM.
- **Connect**: resolved 28-12-2026, Chrome opens the ST-LINK virtual COM port and the **Board** proves itself by handshake ([ADR 0004](docs/adr/0004-link-over-st-link-vcp.md)).
- Where the **Meter** comes from is open: the App's beat library yields tempo and first beat only, so the **Meter** is either picked by the user in the **App** or estimated from accents at each **Beat mark**.
