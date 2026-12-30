---
title: Scenes and Theme
updated: 30-12-2026
status: approved by the user on 29-12-2026 ("duyệt nhé"); written by the board session with the Frontend session and the host
tags: [spectrumz, ui, ux, theme, scenes]
---

# Scenes and Theme

The Board's LCD and the App walk the same five **Scenes**. Each of the first three waits for one App task, the fourth is the dance, and the last one leads back:

| # | Scene | VN | Board LCD shows | App task that leaves it |
|---|---|---|---|---|
| 1 | **Begin** | Chờ | Dam Dam seen from behind, small and dozing: the body is still and only the head nods; Holly "z"s stream up from its head, grow, and land as the "z" of the wordmark | **Kết nối** (Connect) |
| 2 | **Ready** | Sẵn sàng | same layout; only the face and neck turn to the front, so the cat looks over its shoulder; "● Đã kết nối" | **Chọn bài** (Convert), then **Nạp Spectrumz** (Play) |
| 3 | **Hole** | Hố | the screen spirals into a black hole that becomes a loading ring; it lasts at least 3 s, longer if the Playout buffer needs it | none: the Board leaves it at max(START + 3 s, buffer full or stream ended) |
| 4 | **Dance** | Nhảy | the hole opens like an iris onto Dam Dam dancing; notes rise from a glow line on the footer and fade | **Dừng** (Stop), or the song ends |
| 5 | **Outro** | Hết bài | Dam Dam turns its back and sleeps on the stage, then a short Hole leads back to Ready | none: it lasts 3.6 s |

User decisions of 29-12-2026 (verbatim, relayed by the Frontend session): "cho nó quay ngược người ngả lưng lên screen, nhảy kiểu du dương ấy, cho nó bí hiểm"; "kích thước nhỏ lại xíu, để title nằm xuống dưới tầm tỉ lệ vàng 1:1.61"; "cứ để chữ z to dần lên đến chữ z ở Spectrumz"; on Ready "chỉ quay mặt và cổ lại nhé, xong đến cảnh vòng xoáy và cho chờ nạp tầm 3 giây bắt buộc và đệm thêm nếu cần".

Second round, the same day (verbatim, relayed by the simulator session), which replaces the layout and motion of the first: the title is in the upper part, "thế thì chữ z sẽ đi một đoạn ngắn và liền mạch hơn"; "2-3 chữ z hiện lên liên tục"; "cảnh mèo ngủ không nên lắc thân. Chỉ gật gù đầu lên xuống nhẹ nhàng"; in Dance "những nốt nhạc trồi lên từ một đường gradient ở trên cái hộp đếm nhịp", "cái đường gradient chỉ nên dài ngang cái hộp thôi"; and finally "chốt. Spectrumz chia màn hình thành 1 phần nửa trên và 4 phần nửa dưới".

### End of a song

When a song plays to its end, the Outro walks back to Ready in 3.6 s (user, 30-12-2026: "hết nhạc mèo quay lưng đi ngủ → loading screen → quay lại trang ready"). **Dừng** skips this and goes straight to Ready.

| Time | LCD shows |
|---|---|
| 0 to 0.3 s | Dance stage without glow or notes, every bar dot out; the cat stands still, facing us |
| 0.3 to 2.2 s | the cat has turned its back on the same spot, at the same size; it nods as in Begin, 3/2 as far, and "z"s rise from its head. No wordmark, status line or footer hint |
| 2.2 to 2.8 s | the spiral swallows that stage |
| 2.8 to 3.6 s | the loading ring with the Song tag; it is full for the last 0.15 s |

Pressing **Phát** at any moment of this starts the next song's Hole at once, and a lost Link leads to Begin. The times and the pose are in `Src/core/scene.{h,c}` and the stage is `show_after` in `show.c`, so the kit, Renode and the App draw the same frames.

## Renders

Seven frames of the UC1 demo (`Src/port/metronome/`), dumped from the Board's SDRAM in Renode (240 × 320, shown at 2×).

| Begin, first z | Begin, z merging | Ready | Hole, spiral |
|---|---|---|---|
| ![Begin, first z](scenes/s1_begin_first_z.png) | ![Begin, z merging](scenes/s2_begin_z_merging.png) | ![Ready](scenes/s3_ready.png) | ![Hole, spiral](scenes/s4_hole_spiral.png) |

| Hole, loading | Dance, iris opening | Dance |
|---|---|---|
| ![Hole, loading](scenes/s5_hole_loading.png) | ![Dance, iris opening](scenes/s6_dance_iris.png) | ![Dance](scenes/s7_dance.png) |

## Theme

Eight colours, ranked by share of the screen. The App's CSS variables and the Board's Palette carry exactly these, in slot = rank − 1 (Espresso 0 … Holly 7); CONTEXT.md defines the Palette as the Theme plus Dam Dam's tones. Five of them come from the cat's own tones in `Src/art/damdam.h`, so the UI and the cat are one family.

| Rank | Name | Hex | VN | Role | Source |
|---|---|---|---|---|---|
| 1 | Espresso | `#2A201B` | nâu đen | background | new |
| 2 | Mocha | `#3D312A` | nâu | raised surfaces: footer, cards, chips | new |
| 3 | Snow | `#FBF8F1` | trắng | wordmark, primary text, lit beat dot | art tone 0 |
| 4 | Sand | `#C9B9A3` | trắng ngà | secondary text, icons, lit Flip segment | art tone 2 |
| 5 | Stone | `#907E6D` | xám đá | hints (≥ 18 px), ring track, unlit dots | art tone 4 |
| 6 | Ash | `#6D5D4F` | xám tro | borders, dividers, unlit Flip segment | art tone 5 |
| 7 | Ink | `#0F0B09` | đen | the black hole, the cat's shadow, insets | new |
| 8 | Holly | `#FF6B6B` | đỏ giáng sinh | Downbeat dot, the "z", live dot, CTA, hole rim | today's Downbeat red |

Rules, from measured WCAG 2 contrast on Espresso: Snow 15.0, Sand 8.3, Holly 5.7, Stone 4.1, Ash 2.5.
- Text uses Snow or Sand. Stone only for text ≥ 18 px. Ash, Mocha and Ink never carry text.
- Holly stays under about 5 % of the screen. A Holly button carries an **Ink** label (7.1:1); Snow on Holly is only 2.6:1.
- Ink is the darkest colour on screen, so the hole reads as a hole. Ink on Espresso is 1.23:1, about today's shadow on navy.
- The cat never stands on Mocha: there the tabby shade drops to 1.99:1 and the stripe to 1.19:1. On Espresso every cat tone keeps the contrast it had on navy (outline 1.09, tabby shade 2.52, tabby 4.08).
- The cat's tones stay in Palette slots 16–29 as now. Slots 8–11 are Snow and 12–15 Holly, each mixed with Espresso at 80, 60, 40 and 20 %, for the fading notes and the glow; no UI slot is left free.

## Use cases

```mermaid
flowchart LR
  U((User))
  U --> C[UC1 Kết nối Board]
  U --> V[UC2 Chọn bài: Convert]
  U --> P[UC3 Nạp Spectrumz: Play]
  U --> S[UC4 Dừng]
  C -. Board: Begin to Ready .-> B1[(Board)]
  P -. Board: Ready to Hole to Dance .-> B1
  S -. Board: Dance to Ready .-> B1
  X[UC5 Link lost] -. Board: any to Begin .-> B1
```

| UC | Trigger | Main flow | Ends in |
|---|---|---|---|
| UC1 Kết nối | user presses **Kết nối Board** | Chrome picks the port, HELLO, HELLO_ACK | both sides in **Ready** |
| UC2 Chọn bài | user drops an audio file | decode, Beat map, Meter; the App previews the dance on its LCD mirror | Spectrumz file held by the App; Board stays in **Ready** |
| UC3 Nạp | user presses **Nạp Spectrumz** | START, BEATS, PCM within Credit | **Hole** for at least 3 s and until the Playout buffer is full, then **Dance** |
| UC4 Dừng | user presses **Dừng**, or the song ends | STOP, or Board state done | **Ready**: at once on STOP; through **Outro** when the song ends |
| UC5 Link lost | cable pulled, tab closed | no frame for 3 s (a playing Board first plays out its buffer) | Board in **Begin**; App shows **Begin** with "mất kết nối Board" |

Each scene keeps exactly one task. "Dùng Board ảo" is also a Connect: the in-page Board answers HELLO_ACK, so it lands in Ready too, and it is the offline path. A converted song survives a fall back to Begin, so after reconnecting the user can Nạp again without converting twice. The App's scene machine mirrors the Board's 1:1: HELLO_ACK → Ready, Nạp → Hole, STATUS state 2 → Dance, STOP → Ready, Link lost → Begin. STATUS state 3 → Outro, then Ready after 3.6 s.

## Sequence

```mermaid
sequenceDiagram
  actor U as User
  participant A as App
  participant B as Board
  Note over A,B: App Begin / Board Begin (z's rise)
  U->>A: Kết nối Board
  A->>B: HELLO
  B-->>A: HELLO_ACK
  Note over A,B: App Ready / Board Ready
  U->>A: drop audio (Convert)
  U->>A: Nạp Spectrumz
  A->>B: START, BEATS
  Note over B: Hole: spiral in, 600 ms
  loop until the buffer is full and 3 s have passed
    B-->>A: STATUS (state 1 loading, buffered, Credit)
    A->>B: PCM within Credit
    Note over A,B: ring arc = buffered / buffer bytes, on both
  end
  B-->>A: STATUS (state 2 playing)
  Note over A,B: Hole releases, iris opens, 400 ms, then Dance
  B-->>A: STATUS (state 3 done)
  Note over A,B: Outro: nap, spiral, ring, 3.6 s, then Ready
```

## Board scene machine

```mermaid
stateDiagram-v2
  [*] --> Begin
  Begin --> Ready: HELLO
  Ready --> Hole: START
  Hole --> Dance: state playing (3 s passed, and buffer full or stream ended)
  Hole --> Ready: STOP
  Dance --> Ready: STOP
  Dance --> Outro: state done
  Outro --> Ready: 3.6 s have passed
  Outro --> Hole: START
  Ready --> Begin: link silent 3 s
  Hole --> Begin: link silent 3 s (stream dropped)
  Dance --> Begin: link silent 3 s, after the buffer plays out
  Outro --> Begin: link silent 3 s
```

Liveness (docs/protocol.md, 10ff629): the App sends HELLO after 1 s without any frame, so the Link never goes quiet, even during the 2 s drain after the last PCM. HELLO moves the Board only from Begin to Ready. The App falls back to Begin, with "mất kết nối Board", after 3 s without HELLO_ACK or STATUS.

## Board LCD layout (240 × 320)

| Element | Scene | Where | Colour |
|---|---|---|---|
| Dam Dam | Begin, Ready | ZOOM 2 (128 × 144), x 56–184, head top y 122 (0.382 × 320, the upper golden line), feet y 266. Begin: back head + back body; the body is still and the head nods, head.y −2 to +4 px over 3 s: a 2 s droop, a 1 s lift, eased both ways. Ready: front head + back body, so it looks over its shoulder, warming up in a light Hào Hứng on a synthetic 4/4 clock at 104 BPM (user, 30-12-2026: "kiểu phấn khích ấm đầu nhẹ, hừng hực nhẹ"); rig amplitudes × 1/2, where zoom 2 alone would give 2/3, head slack 8 / 8 / 4 px | art tones: `ART_HEAD_BACK` / `ART_BODY_BACK`, same silhouettes as the front, ringed tail curling up the right side as a "?"; PNGs at zoom 2: `damdam_head_back_x2.png`, `damdam_body_back_x2.png`, and `damdam_head_x2.png` for Ready |
| Shadow | Begin, Ready | ground y 266, rx 35 − h/2, ry 4 (zoom-3 values × 2/3) | Ink |
| Wordmark "Spectrum" + "z" | Begin, Ready | Font12 at ×3 (189 × 36), centred on y 64, which splits the screen 1 : 4: y 46–82; the "z" slot is x 193–214 | Snow, "z" in Holly |
| Flying "z"s | Begin | one leaves the head top, (146, 108), at ×1 every second and flies 2.5 s, so 2 or 3 are in the air; each arcs out right and up into the wordmark's "z" slot, growing to ×3. The wordmark's own "z" first appears when the first one lands, 2.5 s into Begin; later ones merge into it | Holly |
| Status line | Begin, Ready | centred under the wordmark, top at y 90: dot, 5 px gap, text | Begin "○ Chưa kết nối": hollow Stone dot; Ready "● Đã kết nối": Holly dot; text Sand |
| Footer with hint line | Begin, Ready | full-width Mocha band, y 286–320, one 15 px line centred: "Mở App, bấm Kết nối" / "Chọn bài, bấm Nạp Spectrumz" | Sand on Mocha |
| Dam Dam | Dance | 2.7 screen pixels per art pixel, 90 % of zoom 3 (172 × 194), x 34–206, head top y 65, feet y 259: 27 px above the footer, the height the user chose on the kit on 30-12-2026. Rigs still count in zoom-3 pixels and are scaled when drawn, so an art pixel is 2 or 3 pixels wide. Shadow rx 47, ry 5 on y 259 | art tones: `ART_HEAD`, `ART_BODY`; `ART_HEAD_PANIC` and `ART_HEAD_SULK` replace the head only |
| Ring | Hole | centre (120, 160), radius 48, 6 px wide; arc = min(t / 3 s, buffered / buffer bytes) | Stone track, Holly arc, Snow percent |
| Footer, beat dots, Flips | Dance | half-width footer (FOOT_W 120); one dot per Node of the Dance, lit on the Node the cat is at and Holly only on a known Downbeat. An unknown Meter shows the two dots of its two Nodes, never Holly (user, 30-12-2026) | Mocha, Snow / Holly / Stone, Sand / Ash |
| LED sign | Dance, Outro | hangs on two cables from the top edge: case x 60–179, y 6–34, as wide as the footer box. 56 × 11 LEDs of 1 px at pitch 2: the middle 7 rows show "<Song tag>.SPZ" coming in from the right, one letter per beat, with 8 dark columns between two passes. The 2 rows above and below stay unlit, so the margin round the text is LEDs too, and the whole name fits (user, 30-12-2026). The highest hop, in 4/4, reaches y 45 from 60 BPM up. No tag, no sign | name Snow, ".SPZ" Holly, unlit LEDs Espresso on Ink, case Mocha |
| Sign light | Dance | from the middle of the sign's bottom (120, 35), behind everything else: rays 30° apart that turn 33/1024 of a turn per beat and dim with distance, about 60 glints that change every beat, and at y 35–44 the floor's glow line turned over. A glare puts the light out and keeps the text; in the Outro the sign hangs dark | Mocha and the Snow fade ramp, glints Snow |
| Glow line | Dance | x 60–179, y 276–285, exactly as long as the footer box and resting on it; brightest at the centre, 3 steps dimmer at both ends, fading upward | Holly and its fade ramp |
| Notes | Dance | one per beat, out of the glow near one end, alternating left and right, over the shadow and behind the cat. Each hops during its first beat, leaps outward beside the cat, then slows; it lives 3 beats and starts fading halfway | a beamed pair in Holly on a Downbeat, an eighth note in Snow on other beats, all Snow when the Meter is unknown |

The footer changes width on purpose. Begin and Ready need the full 240 px for a hint line (192 px at most). Dance needs only the beat dots and Flips, and a half-width stage under the cat frames the dance. The jump is never seen: the Hole covers the whole screen between Ready and Dance, STOP goes back to the Ready scene, which redraws everything, and the Outro has a Hole of its own. Text uses Snow or Sand only. Stone appears as dots and tracks, never as text below 18 px.

## Dance path

The user's rule of 30-12-2026: the Dance is fixed by the Meter and moves with the beats. A bar of M beats has **M Nodes**. A Node is a pose, and Dam Dam reaches Node b exactly on beat b of the bar (Flip 0); between two beats every part follows a curve from one Node to the next. After the last Node the path closes on the first, so one bar is one full cycle.

| Meter | Groups | Dance | Songs that open in it |
|---|---|---|---|
| 2 | 2 | Vô Tư | 2/4; fast 6/8 counted in two (6/8 is 1.2 % of 739 Billboard songs) |
| 3 | 3 | Du Dương | 3/4 (2.0 %); 8.1 % of 114,000 Spotify tracks |
| 4 | 4 | Hào Hứng | 4/4 (93.2 %); 12/8 counted in four (3.2 %) |
| 5 | 3 + 2 | Du Dương, then Vô Tư | 5/4: 1.6 % of 114,000 Spotify tracks, 0.1 % of Billboard |
| 6 | 3 + 3 | Du Dương to the right, then to the left | slow 6/8 counted in six |
| 7 | 2 + 2 + 3 | Vô Tư twice, then Du Dương | 7/4 and 7/8: 0.1 % of Billboard, but with 5 the most common irregular Meter in rock |
| 0 | none | Hào Hứng without a Downbeat | Meter unknown: two Nodes in turn, by the parity of the beat count |

Shares: [McGill Billboard sample of 739 Hot 100 songs, 1958 to 1991](https://songcage.com/blog/time-signatures/), counted by opening meter, and the `time_signature` column of the [Spotify Tracks dataset](https://huggingface.co/datasets/maharshipandya/spotify-tracks-dataset), which is estimated by software and has no value above 5. Together 2, 3, 4 and 5 cover every Meter found in at least 1 % of songs; 6 and 7 are extra.

Nodes, in pixels at zoom 3. `*` marks the strong beats, one at the head of each group. `hop` is the height of the jump that leaves the Node and lands on the next beat.

| Meter | Beat | body x | body y | lean | head x | head y | hop |
|---|---|---|---|---|---|---|---|
| 2 | 1* | -3 | 3 | -5 | -12 | 2 | 6 |
| | 2 | 3 | 0 | 5 | 12 | -3 | 3 |
| 3 | 1* | 0 | 5 | 0 | -9 | 4 | 0 |
| | 2 | 4 | -2 | 12 | 8 | -3 | 0 |
| | 3 | -4 | -2 | -12 | 2 | -3 | 0 |
| 4 | 1* | 0 | 3 | 0 | 0 | 6 | 21 |
| | 2 | -4 | 0 | -6 | -5 | -9 | 14 |
| | 3* | 4 | 1 | 6 | 5 | 4 | 17 |
| | 4 | 0 | 0 | 0 | 0 | -11 | 14 |
| 5 | 1* | 0 | 5 | 0 | -9 | 4 | 0 |
| | 2 | 4 | -2 | 12 | 8 | -3 | 0 |
| | 3 | -4 | -2 | -12 | 2 | -3 | 5 |
| | 4* | -3 | 3 | -5 | -12 | 2 | 6 |
| | 5 | 3 | 0 | 5 | 12 | -3 | 3 |
| 6 | 1* | 0 | 5 | 0 | -9 | 4 | 0 |
| | 2 | 2 | 0 | 7 | 0 | -1 | 0 |
| | 3 | 4 | -3 | 12 | 8 | -4 | 0 |
| | 4* | 0 | 4 | 0 | 9 | 3 | 0 |
| | 5 | -2 | 0 | -7 | 0 | -1 | 0 |
| | 6 | -4 | -3 | -12 | -8 | -4 | 0 |
| 7 | 1* | -3 | 5 | -5 | -12 | 4 | 8 |
| | 2 | 3 | 0 | 5 | 12 | -3 | 3 |
| | 3* | -2 | 3 | -3 | -8 | 2 | 5 |
| | 4 | 2 | 0 | 3 | 8 | -3 | 3 |
| | 5* | 0 | 4 | 0 | -9 | 4 | 0 |
| | 6 | 4 | -2 | 12 | 8 | -3 | 0 |
| | 7 | -4 | -2 | -12 | 2 | -3 | 5 |
| 0 | even | -2 | 0 | -3 | 0 | 4 | 14 |
| | odd | 2 | 0 | 3 | 0 | -8 | 14 |

**The curve.** Between Node P1 (this beat) and P2 (the next), with P0 before and P3 after them in the closed bar, each column is a cubic Bézier curve whose inner control points are P1 + (P2 − P0) / 6 and P2 − (P3 − P1) / 6. The path passes through every Node and has no corner there. With t the Beat phase at the Flip, in 1/1024:

`p(t) = ½ · [2·P1 + (P2 − P0)·t + (2·P0 − 5·P1 + 4·P2 − P3)·t² + (3·P1 − P0 − 3·P2 + P3)·t³]`

The jump is a second curve on body y alone, `−4 · hop · t · (1 − t)`: a parabola that is 0 on both beats. Everything is integer math with one rounding at the end, so the kit, Renode and the App draw the same frame. The LED sign and its light move by the same beat position and by nothing else: they redraw on a Flip like the cat, and a pause freezes them. The head stays inside the art's slack as before.

## Button and Tilt

Both act in Dance only; the other Scenes ignore them. The rules live in `Src/core/input.{h,c}`, so the kit, Renode and the App's virtual board behave alike.

| Input | Rule | Effect |
|---|---|---|
| USER button (F7) | a press counts once, after the level has held 20 ms | pauses the song; the next press resumes it from the same sample. Holding the button does nothing more. It never changes the Dance: the song's Meter alone picks that |
| Standstill: the Play position does not move, because of a pause or an Underrun | up to 1.0 s nothing special; `STALL_FALL_MS` 200 for the fall; `STALL_MS` 1,200 in all | from 1.0 s Dam Dam goes stiff, falls to the ground and lowers its head. From 1.2 s it glares (`ART_HEAD_SULK`), and the notes and the glow are gone. Tilt is ignored from 1.0 s on. It dances again as soon as the sound goes on |
| Tilt (F8) | turn rates below 2°/s are noise; the rest add up to an angle, held within ±30° and leaking back with a time constant of 3 s | the neck moves by 90 % of 72 × tan(angle), 37 px on the LCD at 30°; the feet, shadow and notes stay. The head always keeps 2 px to the edge of the screen |
| Tilt past 20° | on at 20°, off at 15° | the startled face, `ART_HEAD_PANIC` |

The pause here is the rule of the screen and of the kit demo, which has no Link. How a Board tells the App that it is paused (Board state 4 in STATUS) belongs to the Link protocol (`docs/protocol.md`); the Virtual Board does it.

The kit has no gravity sensor, so a kit held tilted lets Dam Dam stand up again, and turning it back then leans the cat the **other** way: the angle that leaked away is missing. After a turn of 30° in 1/3 s, held for a time *t* and turned back as fast, the upright kit shows −28° · (1 − e^(−(t + 0.33 s) / 3 s)):

| Held at 30° for | Lean on the upright kit | |
|---|---|---|
| 0 s | −2.9° (−3 px) | gone after 0.6 s |
| 1 s | −10.1° (−12 px) | gone after 4.3 s |
| 2 s | −15.2° (−19 px) | gone after 5.6 s |
| 3 s | −18.8° (−24 px) | gone after 6.2 s |
| 3.4 s or more | past −20° | the startled face shows |

So in a demo, rock the kit left and right **without holding it tilted**. A gyroscope measures how fast the kit turns, not where it points; only an accelerometer would give the true angle.

The user chose the steering-wheel axis, the startled face, the pause and its 1.2 s limit on 29-12-2026. On 30-12-2026 the user tried a pause that takes a hold of 1 s on the kit and went back to this one, because a press that stops the song at once feels more natural.

## Hole timing

| Phase | Time | Motion |
|---|---|---|
| Spiral in | 0–600 ms after START | the Ready frame at START turns and shrinks towards the centre, twisting harder near the middle; an Ink disc grows to radius 56 |
| Loading | until max(START + HOLE_MIN_MS, state playing) | Ink disc, ring arc = min(t / HOLE_MIN_MS, buffered / buffer bytes); the Song tag in Snow at 2x, 12 px above the disc, when START carries one |
| Release | 400 ms, ease-out | Dance shows through the hole: the hole's Ink rim, 24 px wide with a 2 px Holly edge, widens from the centre past the corners; outside the rim the finished loading frame stays until the rim passes |

HOLE_MIN_MS = 3000 (user: "chờ nạp tầm 3 giây bắt buộc và đệm thêm nếu cần"). Two rules bind both sides:
1. The release starts at max(START + HOLE_MIN_MS, STATUS state 2).
2. Dance is drawn under the iris from the first release frame, so the cat already dances while the iris opens.

Ruled (fef1594, docs/protocol.md "When sound starts"): the Board sounds at max(buffer full or song fully arrived, START + 3 s). The 3 s are 66,150 silent DAC samples, so the wait is sample-exact; during it the Board reports state loading with Play position 0. State 2 and the release coincide, the music starts as the iris opens, and no protocol message changes, because Credit simply stops while the buffer is full. HOLE_MIN_MS = 3000 lives in Src/core/scene.h with the other scene constants.

**Dừng** stays visible in Hole and cancels the load (Hole → Ready).

Cost on the Board: the L8 prototype warps every pixel through polar tables (radius 76.8 KB + angle 153.6 KB in SDRAM, built once at boot), a full 240 × 320 remap per spiral frame. In the TouchGFX build, measure the spiral's frame time on the first flash. If it misses a frame, pre-render the spiral as N frames, or warp at half resolution.

Shared constants: times and ratios, not pixels, live as `#define`s in `Src/core/scene.h` (simulator session), next to the pure `scene_pose(scene, t_ms)` that returns the rig and the flying "z"; every port draws from it. `App/tests/gen_vectors.c` prints them as a "consts" line, plus a "palette" line that prints `show_palette`, and `parity.test.mjs` asserts the App's tables match. That second line matters now: the frame hash covers Palette indices only, so an RGB change would otherwise slip past CI. The App scales radii by its stage: ring radius = 48/240 of the stage width.

## App side

| Scene | App layout (one viewport, no scroll) | Technique |
|---|---|---|
| Begin | wordmark, sleeping cat, CTA "Kết nối Board" (Holly, Ink label), secondary "Dùng Board ảo" | static |
| Ready | "● Đã kết nối", drop zone "Chọn bài", CTA "Nạp Spectrumz" once a song is converted | static |
| Hole | the scene root spirals into an Ink disc; an SVG ring shows buffered / buffer bytes | Web Animations API: rotate + scale 600 ms ease-in; ring by stroke-dasharray |
| Dance | LCD mirror (Dance only), transport, "Chi tiết" panel with stats, Link log, beat check, downloads | iris by clip-path: circle() growing to the half-diagonal, 400 ms |

With prefers-reduced-motion, the Hole becomes a 200 ms cross-fade. App-only elements use the Theme: waveform Sand, Beat marks Ash, Downbeats and the "z" Holly, Play position Snow, send cursor and buffer band Stone, errors Holly text, success Snow text. Green, yellow and violet leave the App.
