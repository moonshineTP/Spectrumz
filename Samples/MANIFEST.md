---
title: Spectrumz test samples
created: 29-12-2026
tags: [spectrumz, test-data, beat-tracking]
---

# Spectrumz test samples

All four levels are tracked in git and every track is redistributable: levels 1 and 2 are synthetic or CC BY 4.0, level 3 is Vietnamese vocal music under CC0 1.0 and CC BY 4.0, and level 4 is non-English vocal music under CC BY 3.0 and CC BY-SA 3.0. The earlier commercial V-pop and J-pop drafts stay out of the repository.

| Level | Folder | Content | Truth |
|---|---|---|---|
| 1 | `L1-metronome/` | 8 time signatures (6 common, 2 odd), synthetic | `truth/*.beats` |
| 2 | `L2-instrumental/` | 6 light dance instrumentals, CC BY 4.0 | composer BPM |
| 3 | `L3-vietsong/` | 10 Vietnamese vocal tracks, CC0 1.0 / CC BY 4.0 | none |
| 4 | `L4-worldsong/` | 6 non-English vocal tracks, CC BY 3.0 / CC BY-SA 3.0 | none |

Every level holds `wav/ mp3/ flac/ ogg/ m4a/`. Levels 2 to 4 are 45 s clips; full songs are in `source/`.
Clips start at 30 s, except the hand-picked ones in `CUTS` (see the script). The files in `source/` use mixed formats and bitrates to exercise Convert.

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
| 5/4 | 108 (3+2) | 5 | 172.8 | 0.305 |
| 7/8 | 168 (2+2+3) | 7 | 96 | 0.184 |

Since 30-12-2026 Dam Dam has a Dance for every Meter from 2 to 7 (`docs/scenes.md`, "Dance path"): five Nodes for 5/4, seven for 7/8.
Odd meters are rare but above the 1% bar for 5/4: the Echo Nest `time_signature = 5` value
covers 1,826 of 114,000 tracks (1.60%) in the [Spotify Tracks dataset](https://huggingface.co/datasets/maharshipandya/spotify-tracks-dataset)
and 594 of 41,099 tracks (1.45%) in the [2010s Spotify set](https://fxjollois.github.io/donnees/spotify_dataset.csv).
Echo Nest has no separate 7/8 bucket; the [uncommon-meter dataset](https://github.com/anime-song/uncommon-meter-beat-dataset)
lists 7/8 in 22 of its 114 targeted tracks, so 7/8 stays as the asymmetric 2+2+3 case.
Measured in the App on 30-12-2026: Convert reads both odd samples at a wrong tempo, 8/5 of the true one for 5/4 and 4/7 for 7/8. So Dam Dam's Nodes fall beside the beats of these two songs until the beat detection (UC2) handles them. The Dance itself is right when the Beat marks are: the kit demo plays exact marks for every Meter.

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
licensed under [Creative Commons: By Attribution 4.0](https://creativecommons.org/licenses/by/4.0/).
The files outside `source/` are 45 s excerpts, re-encoded.

## Level 3: Vietnamese vocal

BPM and style are the values in each Internet Archive item description, not measurements.
The level has no beat truth. The audio of every track is by Linh Hương Linux, who released it in the
[Internet Archive prior-art vault](https://archive.org/details/linhhuong-prior-art-lh26-voc-0001).

| # | Title | Artist | Style | BPM | Licence | Source |
|---|---|---|---|---|---|---|
| 01 | Trang Sách Cũ | Linh Hương Linux | V-Pop ballad, female vocal | 72 | CC BY 4.0 | [lh26-voc-0001](https://archive.org/details/linhhuong-prior-art-lh26-voc-0001) |
| 02 | Chủ Nhật Hóa Người Lạ | Linh Hương Linux | V-Pop ballad, female vocal | 128 | CC BY 4.0 | [lh26-voc-0010](https://archive.org/details/linhhuong-prior-art-lh26-voc-0010) |
| 03 | Bên Em Nhưng Anh Nhớ Ai | Linh Hương Linux | 2-Step / UK garage sad-pop | 122 | CC0 1.0 | [lh26-pop-1002](https://archive.org/details/linhhuong-prior-art-lh26-pop-1002) |
| 04 | Quán Nhỏ Đêm Mưa | Linh Hương Linux | slow vocal jazz ballad | 82 | CC0 1.0 | [lh27-jazz-1001](https://archive.org/details/linhhuong-prior-art-lh27-jazz-1001) |
| 05 | Cà Phê Sáng Phố Cổ | Linh Hương Linux | bossa nova jazz | 102 | CC0 1.0 | [lh27-jazz-1002](https://archive.org/details/linhhuong-prior-art-lh27-jazz-1002) |
| 06 | Đèn Vàng Góc Phố | Linh Hương Linux | midnight swing jazz, male vocal | 99 | CC0 1.0 | [lh27-jazz-1005](https://archive.org/details/linhhuong-prior-art-lh27-jazz-1005) |
| 07 | Ánh Nến Đêm Đông | Linh Hương Linux | winter Christmas ballad | 76 | CC0 1.0 | [lh26-xmas-1002](https://archive.org/details/linhhuong-prior-art-lh26-xmas-1002) |
| 08 | Mở Cửa Đón Xuân Sang | Linh Hương Linux | spring pop | 118 | CC0 1.0 | [lh27-spring-1001](https://archive.org/details/linhhuong-prior-art-lh27-spring-1001) |
| 09 | Pháo Hoa Đêm Giao Thừa | Linh Hương Linux | synth-pop | 112 | CC0 1.0 | [lh27-spring-1002](https://archive.org/details/linhhuong-prior-art-lh27-spring-1002) |
| 10 | Gió Mùa Đông Bắc Về | Linh Hương Linux | acoustic indie-pop duet | 96 | CC0 1.0 | [lh27-spring-1003](https://archive.org/details/linhhuong-prior-art-lh27-spring-1003) |

The files outside `source/` are 45 s excerpts from 30 s, re-encoded. They are modified versions.
Excerpts of CC BY 4.0 tracks remain under CC BY 4.0 with attribution to Linh Hương Linux;
CC0 excerpts carry no conditions and are credited here anyway. Full notices are in `THIRD_PARTY.md`.

## Level 4: non-English vocal

All six tracks come from Jamendo under the licences in the table. The level has no beat truth.
The files outside `source/` are 45 s excerpts from 30 s, re-encoded. They are modified versions.
Excerpts of CC BY 3.0 tracks remain under CC BY 3.0 with attribution; excerpts of CC BY-SA 3.0
tracks are shared under the same CC BY-SA 3.0. Full notices are in `THIRD_PARTY.md`.

| # | Title | Artist | Language and style | Licence | Source |
|---|---|---|---|---|---|
| 01 | personne a part moi | Udigrudi | French, indie rock | CC BY 3.0 | [1237273](https://www.jamendo.com/track/1237273) |
| 02 | En tu mente | Loon Attic | Spanish, rock/pop | CC BY-SA 3.0 | [74363](https://www.jamendo.com/track/74363) |
| 03 | CHANTAGEM_EMOCIONAL [Qualidade Alta] | GRUPO SEQUENCIAL | Portuguese, pop/samba | CC BY 3.0 | [1397387](https://www.jamendo.com/track/1397387) |
| 04 | 3376 ft STUF - 日曜日 | SMOKESEMPAI 3376 | Japanese, hip-hop/trap | CC BY-SA 3.0 | [1719037](https://www.jamendo.com/track/1719037) |
| 05 | Icarus Part 2. (이카루스) | NABAN | Korean, heavy metal | CC BY-SA 3.0 | [1548588](https://www.jamendo.com/track/1548588) |
| 06 | Образование (remastered) | Russian Rednecks | Russian, punk / industrial / country | CC BY 3.0 | [1386589](https://www.jamendo.com/track/1386589) |
