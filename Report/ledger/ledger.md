---
title: Spectrumz, sổ tra cứu vấn đáp
updated: 30-12-2026
tags: [spectrumz, ledger, viva, it4210]
twin: ledger-body.tex
---

# Spectrumz, sổ tra cứu vấn đáp

Nhóm Hug, IT4210 Hệ nhúng. Vấn đáp **31-12-2026 14:00 +07, phòng 803-B1**. Đường dẫn tính từ gốc repo; ký hiệu theo bản đặc tả `Report/spec/spec.pdf`. Sửa bản này thì sửa đồng bộ `ledger-body.tex`.

## Takeaway

- **Chia việc theo hạn chót.** Việc có hạn chót tính bằng mẫu ở Board, xử lý ngoại tuyến ở App. Board gọn đi mà vẫn giữ trọn hệ nhúng thật.
- **Một lõi số nguyên, ba nơi chạy.** Board, bản xem trước Host và App vẽ cùng một khung hình; test đối chiếu giữ bản xem trước không nói dối.
- **Credit biến Board thành đồng hồ chủ.** Đệm 64 KB trong CCM không tràn, lệch đồng hồ không tích tụ nhờ cấu trúc giao thức.

## Số liệu hay bị hỏi nhất

| Đại lượng | Giá trị | Đại lượng | Giá trị |
|---|---|---|---|
| PCM 22.05 kHz mono | 44,100 B/s (16 bit) | Link 921,600 baud 8N1 | 92,160 B/s (hữu ích 91.6 KB/s, dư 2.08×) |
| Playout buffer (CCM) | 64 KB (32,768 mẫu, 1.49 s) | Đầy đệm; chờ khởi phát | 0.72 s; 3 s (66,150 mẫu im lặng) |
| Nửa đệm DAC H = 256 | hạn chót 11.6 ms (TIM7 90 MHz) | Flip & quét LCD | 6–9 Flip/s (B ≤ 180); LCD ≈ 16 ms / ±40 ms |
| Kiểm thử tự động | C: 40 ca (3 link + 12 core + 6 scene + 19 input) | App & CI | 39 test; CI 3/3 xanh |

## Câu hỏi hay bị hỏi nhất (xếp theo xác suất bị hỏi cao → thấp)

| Ưu tiên / Câu hỏi | Trả lời ngắn, thẳng vào cơ chế |
|---|---|
| **1. Board chỉ là cái loa?** | Không: Board gánh mọi tác vụ thời gian thực có hạn chót cứng gồm DAC qua DMA vòng (11.6 ms/nửa đệm), nhận USART1 DMA, tách khung + CRC-16, cấp Credit, luồng FreeRTOS CMSIS-OS2, TouchGFX và tính pha nhịp khóa theo mẫu đã phát (§1.2–1.7). |
| **2. Board đã phát tiếng & chạy TouchGFX chưa? Dự phòng?** | Chưa ghép xong: mới có demo UC1 (HAL/BSP: bốn Scene, Dance, nút, Gyro trên Board thật); USART1 DMA + DAC TIM7 DMA đang dựng trên nền HAL rồi chuyển vào TouchGFX. Dự phòng demo: Board ảo trên App (chạy chung giao thức) và bản xem trước SDL2. |
| **3. UART không có flow control, sao đệm không tràn?** | Board gửi Credit `K = min(2(r + C), 2T)` trong STATUS mỗi 20 ms; App chỉ gửi khi `s + len ≤ K`, suy ra `w − r ≤ C` nên đệm 64 KB không bao giờ tràn dù STATUS mất (§1.4). |
| **4. Đồng hồ máy tính lệch Board thì sao?** | Đồng hồ DAC của Board quyết định `r` (mẫu rời Playout buffer), kéo tốc độ gửi của App qua Credit; lệch thạch anh không dồn vào đệm, còn pha nhịp đếm chính xác theo `n = r − 2H + d` lấy từ `NDTR` (§1.4–1.5). |
| **5. Sao không bám nhịp trên chip?** | Xử lý DSP âm thanh trên MCU tốn công hơn trọng tâm phần nhúng; tính ngoại tuyến trên App nhìn nhịp từ hai phía nên đúng ngay ô nhịp đầu và giúp Board chỉ cần số nguyên. |
| **6. Sao 22.05 kHz mono, 921,600 baud, 64 KB CCM?** | Stereo 44.1 kHz cần 176.4 KB/s vượt quá 92.16 KB/s của VCP; 22.05 kHz mono cần 44.1 KB/s nên còn dư 2.08× cho khung và tab khựng. Đệm 64 KB là lũy thừa của 2 (index bằng phép AND), đặt trọn vào CCM 64 KB (chỉ CPU truy cập) để dành 192 KB SRAM cho DMA/FreeRTOS. |
| **7. Sao dùng TouchGFX và chỉ 6 Flip/s?** | Chương 6 học phần dạy TouchGFX; vì widget `Image` chỉ dời nguyên khối nên `show_place` dời cả đầu và thân nửa độ nghiêng (cổ chồng 14 hàng không hở). Sàn `f = 6` Hz cho 6–9 Flip/s, `j = 0` trùng đầu nhịp, đủ mượt cho pixel art. |
| **8. Rơi byte hoặc rút cáp giữa chừng?** | CRC-16 sai thì bỏ khung và dò lại `0xA5`; Board ghi LOG, App dừng sau 1.5 s đứng yên. USB tự sửa lỗi nên mất khung chỉ do UART tràn nhận. App gửi HELLO mỗi 1 s giữ sống; im 3 s thì Board phát nốt đệm rồi về Begin, App báo mất kết nối. |
| **9. Không có Board / chưa có Meter tự động?** | Board ảo trong App chạy trọn giao thức qua `encodeFrame`/`FrameParser` (`stream.test.mjs`). Meter từ 2 tới 7 do người dùng chọn trong App; ước lượng tự động `< 200` Hz đang hoàn thiện, chưa rõ thì nhảy Hào Hứng. |

## Mô-đun cốt lõi & Đường dẫn

| File / Đường dẫn | Ý chính để chỉ khi vấn đáp |
|---|---|
| `Src/core/link.c` · `beat.c` | Tách khung `0xA5`, CRC-16, Playout buffer, Credit; `k = ⌈f·span/fs⌉`, `j = ⌊into·k/span⌋` toàn số nguyên |
| `Src/core/show.c` · `scene.c` | Dance theo Meter 2–7, 2 lớp đầu–thân, `show_place`/`show_shadow`; 4 Scene (`Begin/Ready/Hole/Dance`), vòng nạp Q0.16 |
| `Src/port/board/` (dự kiến) | Template TouchGFX STM32F429I-DISCO; USART1 DMA, DAC PA5 + TIM7 DMA vòng, FreeRTOS CMSIS-OS2 |
| `App/js/convert.js` · `session.js` · `board-mock.js` | Web Audio + nhân đôi 44.1 kHz cho `web-audio-beat-detector`; luồng `HELLO→START→BEATS→PCM`; Board ảo |
| Repo & App | <https://github.com/moonshineTP/Spectrumz> · <https://moonshinetp.github.io/Spectrumz/App/> |
| Tài liệu | `Report/spec/spec.pdf` (SoT 12 tr.) · `Report/report/report.pdf` (4 tr.) · `Report/prefeasibility/prefeasibility.pdf` (4 tr.) |

## Còn mở & Lệnh kiểm tra

- **Còn mở:** Firmware phát tiếng (USART1 DMA + `link_feed`, TIM7 + DAC DMA) trên nền demo UC1 → ghép TouchGFX → đo bàn thử (Bảng 5.2 đặc tả); chốt model ampli/loa; ước lượng Meter tự động.
- **Lệnh kiểm tra:** `mingw32-make -C Src test all` (lõi C) · `node --test "App/tests/*.test.mjs"` (39 test App) · mở App bấm *"Dùng Board ảo"*.
