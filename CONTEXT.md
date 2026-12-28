---
title: Spectrumz context
updated: 28-12-2026
tags: [spectrumz, glossary]
---

# Spectrumz

A web App converts any audio file into a Spectrumz file and sends it to the Board, which plays it through an amplifier and a passive speaker while Dam Dam dances on the LCD. It succeeds the Dam Dam USB-speaker plan ([ADR 0001](docs/adr/0001-browser-app-replaces-usb-speaker.md)).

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

### Files

**Source file**:
An audio file the user gives the App, in any format the browser can decode.
_Avoid_: input, song file, track

**Spectrumz file**:
The intermediate file the App makes from one Source file, and the only payload the Board accepts.
_Avoid_: converted file, intermediate format

### Actions

**Convert**:
The App turning one Source file into one Spectrumz file.

**Connect**:
The App finding the Board through Chrome and opening a link to it.

**Play**:
The user pressing play in the App, after which the Board sounds the Spectrumz file.

### Show

**Dam Dam**:
The pixel-art cat the Board draws on its LCD.
_Avoid_: mascot, pet, sprite, mèo

**Palette**:
The fixed set of colors, baked into the firmware, that every Dam Dam frame uses.
_Avoid_: dải màu, color range

## Relationships

- One **Source file** converts into exactly one **Spectrumz file**.
- A **Play** delivers one **Spectrumz file** to the **Board**.
- Every **Dam Dam** frame draws only from the **Palette**.

## Example dialogue

> **Dev:** "When the user drops an mp3 into the **App**, does the **Board** ever see the mp3?"
> **Domain expert:** "No. The **App** converts the **Source file** into a **Spectrumz file**, and the **Board** only ever receives **Spectrumz files**."

## Flagged ambiguities

- **Spectrumz file** content is open: PCM only, PCM plus a beat map, or a fully baked show.
- "gửi file" on **Play** is open: the whole file lands before sound starts, or it streams while sound plays.
- Animation rate: the brief says 6 Hz, while Dam Dam v1.7 fixed f = 8 frames/s with flips locked to beat phase.
- **Connect** is open: Chrome may see the ST-LINK port, the user USB port, or both.
- Dam Dam v1.7 criteria "Tương thích" (any host, no install) and "Tự chủ" (zero host triggers) lapse, because the **App** now starts **Play**.
