---
title: Spectrumz test samples
created: 29-12-2026
tags: [spectrumz, test-data, beat-tracking]
---

# Spectrumz test samples

Levels 1 and 2 are tracked in git. The audio of levels 3 and 4 stays local (`.gitignore`): these are
commercial recordings and the repository is public.

| Level | Folder | Content | Truth |
|---|---|---|---|
| 1 | `L1-metronome/` | 6 time signatures, synthetic | `truth/*.beats` |
| 2 | `L2-instrumental/` | 6 light dance instrumentals, CC BY 4.0 | composer BPM |
| 3 | `L3-vpop/` | 10 V-pop favourites | none |
| 4 | `L4-jpop/` | 6 J-pop favourites | none |

Every level holds `wav/ mp3/ flac/ ogg/ m4a/`. Levels 2 to 4 are 45 s clips; full songs are in `source/`.
Clips start at 30 s, except the hand-picked ones in `CUTS` (see the script).

```powershell
python scripts/make_samples.py metronome
```

```powershell
python scripts/make_samples.py convert
```

## Level 1: metronome

| Signature | BPM | Meter the App can show | App tempo | F (±70 ms) |
|---|---|---|---|---|
| 2/4 | 112 | 2 | 112 | 0.994 |
| 3/4 | 96 | 3 | 96 | 0.993 |
| 4/4 | 120 | 4 | 120 | 0.994 |
| 2/2 | 92 | 2 | 92 | 0.993 |
| 3/8 | 150 | 3 | 100 | 0.398 |
| 6/8 | 104 (dotted quarter) | 2 | 104 | 0.994 |

## Level 2: instrumental

| Track | Meter (by genre) | Composer BPM | App tempo (clip) |
|---|---|---|---|
| Casa Bossa Nova | 4/4 | 116 | 116.21 |
| Glee Club Polka | 2/4 | 116 | 115.99 |
| Samba Isobel | 2/4 | 95 | 152.28 |
| Devonshire Waltz Moderato | 3/4 | 93 | 124.09 |
| Frost Waltz | 3/4 | 99 | 115.86 |
| Starting Out Waltz Allegretto | 3/4 | 138 | 129.34 |

Attribution (required by the licence): these six tracks are by Kevin MacLeod (incompetech.com),
licensed under [Creative Commons: By Attribution 4.0](http://creativecommons.org/licenses/by/4.0/).
The files outside `source/` are 45 s excerpts, re-encoded.

## Levels 3 and 4: songs

Tempo is what the App detected on 29-12-2026. No beat truth exists, so agreement between the full song
and the clip shows stability, not correctness. Store length is the iTunes Store Vietnam listing.

| File | Length (s) | Store (s) | Tempo, full | Tempo, clip |
|---|---|---|---|---|
| 01 Sẽ quên em nhanh thôi, Soobin | 176 | 175 | 142 | 142 |
| 02 xương rồng, Dangrangto & DONAL | 254 | 245 | 130.2 | 130.9 |
| 03 Thu Đợi, Wren Evans & itsnk | 311 | 311 | 97.3 | **115.2** |
| 04 Không Cần Lo Cho Tao, MCK | **260** | 156 | 154 | 154 |
| 05 Người xoa dịu, Ân ngờ | 216 | 204 | 133 | 133 |
| 06 Nghe kể năm 90s, Ân ngờ | 235 | 236 | 127 | 127 |
| 07 Hướng Dương, Changg | 219 | 219 | 127 | 127.2 |
| 08 Phóng Đổ Tim Em, Wren Evans | 134 | 134 | 136 | 136 |
| 09 Tò Te Tí, Wren Evans | 195 | 195 | 160 | 160 |
| 10 Có Chàng Trai Viết Lên Cây, Phan Mạnh Quỳnh | 310 | 306 | 178 | **91.5** |
| 01 Ichizu, King Gnu | 190 | 191 | 160 | 160 |
| 02 Sakayume, King Gnu | 319 | 308 | 90.2 | 90.5 |
| 03 Peace Sign, Kenshi Yonezu | 264 | 239 | 100 | 100 |
| 04 Lemon, Kenshi Yonezu | 274 | 256 | 174 | 174 |
| 05 Hana, Fujii Kaze | 262 | 247 | 123 | 123 |
| 06 Matsuri, Fujii Kaze | 249 | 226 | 97 | 97 |

The automatic Meter read "unknown" on all sixteen: `estimateMeter` (UC2) was not yet written.

Track 04's clip runs from 130.85 s to 175.85 s: 5 bars of lead-in, the chorus at 7.8 s into the clip,
then the beat solo from 20.3 s. The points come from signal analysis, not from listening.
The clip reads 154 BPM as wav, mp3, flac and ogg, but 102.7 BPM as m4a.
