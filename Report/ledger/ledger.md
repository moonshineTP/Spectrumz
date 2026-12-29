---
title: Spectrumz, sổ tra cứu vấn đáp
updated: 29-12-2026
tags: [spectrumz, ledger, viva, it4210]
twin: ledger-body.tex
---

# Spectrumz, sổ tra cứu vấn đáp

Nhóm Hug, IT4210 Hệ nhúng. Vấn đáp **31-12-2026 14:00 +07, phòng 803-B1**. Đường dẫn tính từ gốc repo; ký hiệu và mã mục như §1.4 theo bản đặc tả. Bản LaTeX một trang của sổ này là `ledger-body.tex`, cũng là trang cuối của báo cáo; sửa bản này thì sửa cả bản kia.

## Takeaway

- **Chia việc theo hạn chót.** Việc nào có hạn chót tính bằng mẫu thì ở Board, việc còn lại ở App. Board nhỏ đi mà vẫn là hệ nhúng thật.
- **Một lõi số nguyên, ba nơi chạy.** Board, PC và App vẽ cùng một khung hình; phép thử đối chiếu giữ cho bản xem trước không nói dối.
- **Credit biến Board thành đồng hồ.** Đệm không tràn, đồng hồ không trôi, nhờ cấu trúc của giao thức chứ không nhờ may.

## Đường dẫn chính

| | |
|---|---|
| Repo | <https://github.com/moonshineTP/Spectrumz> |
| App (Chrome) | <https://moonshinetp.github.io/Spectrumz/App/> |
| Đặc tả, báo cáo | `Report/spec/spec.pdf` (lý thuyết, phân tích, thiết kế, hiện thực, kiểm thử, triển khai); `Report/report/report.pdf` |
| Nguồn sự thật | `CONTEXT.md` thuật ngữ; `docs/adr/` quyết định 0001–0006; `docs/protocol.md` Link; `docs/course-map.md` slide ứng với mã |

## Mô-đun quan trọng

| File | Ý chính để nói | Nguồn |
|---|---|---|
| `Src/core/link.c` | tách khung, CRC-16, Playout buffer C = 32,768 mẫu, Credit | ch.4; §1.4 |
| `Src/core/beat.c` | k = ⌈f·span/fs⌉, j = ⌊into·k/span⌋, toàn số nguyên | §1.5 |
| `Src/core/show.c` | ba Dance, đầu và thân hai lớp, `show_place` dời cả hai ảnh nửa độ nghiêng | ADR 0006 |
| `Src/port/board/` (chưa có; dự kiến) | template TouchGFX; USART1 DMA, DAC kênh 2 + TIM7 + DMA vòng, FreeRTOS | ch.3, 5, 6 |
| `App/js/convert.js` | Web Audio giải mã về 22.05 kHz; beat detector; lưới nhịp | ADR 0002 |
| `App/js/session.js` | HELLO, START, BEATS, rồi PCM trong Credit | `protocol.md` |
| `App/js/board-mock.js` | Board ảo: nửa Board của giao thức chạy trong trình duyệt | §5.1 |

## Số liệu hay bị hỏi

| Đại lượng | Giá trị | Đại lượng | Giá trị |
|---|---|---|---|
| PCM 22.05 kHz mono | 44,100 B/s | Link 921,600 baud 8N1 | 92,160 B/s, dư 2.08 lần |
| Playout buffer | 64 KB, 1.49 s | đầy sau; tiếng ra | 0.72 s; 3 s (chờ nạp) |
| Nửa đệm DAC H = 256 | hạn chót 11.6 ms | Flip | 6 tới dưới 9 lần/s khi B ≤ 180 |
| Kiểm thử C | 7 nhóm test, qua | App | 24 test qua; CI 3 job xanh |

## Câu hỏi khó

| Câu hỏi | Trả lời |
|---|---|
| Board chỉ là cái loa? | Board giữ mọi việc có hạn chót: DAC qua DMA vòng (11.6 ms mỗi nửa), tách khung và CRC, cấp Credit, luồng FreeRTOS, TouchGFX, pha nhịp khóa theo mẫu đã phát (§1.2–1.7) |
| Board đã phát được tiếng chưa? | Chưa: USART1 DMA và DAC theo TIM7 DMA đang viết trên nền HAL của bản first light (firmware đầu tiên vẽ mèo); lõi Link và Credit đã qua test. Dự phòng: Board ảo, bản PC |
| Sao bỏ bám nhịp trên chip? | Giảng viên đánh giá quá tốn (28-12-2026); phân tích cả bài thấy nhịp từ hai phía nên đúng ngay ô nhịp đầu (ADR 0002) |
| UART không có điều khiển luồng? | Board báo Credit, tức tổng số byte nó còn nhận được tính từ đầu bài: hai lần (số mẫu đã phát + 32,768). App không gửi vượt Credit, nên đệm không bao giờ tràn (§1.4) |
| Đồng hồ máy tính lệch Board? | Board kéo dữ liệu, đồng hồ DAC là chủ; lệch không dồn vào đệm, pha nhịp đếm mẫu đã phát (§1.4) |
| Rơi một byte trên dây? | CRC sai thì bỏ khung, dò lại `0xA5`. Mất khung PCM thì tiếng sau sớm 512 mẫu; Board ghi LOG, App dừng sau 1.5 s đứng yên. USB tự sửa lỗi, nên đó là UART tràn nhận |
| Rút cáp giữa chừng? | App gửi HELLO sau mỗi 1 s không gửi gì; im 3 s thì Board phát nốt đệm rồi về màn hình chờ, App báo "mất kết nối Board" (`protocol.md`) |
| Sao chỉ 6 Flip mỗi giây? | f = 6 là sàn, j = 0 rơi đúng đầu nhịp; pixel art đổi tư thế theo nhịp, không cần 60 khung/s (§1.5) |
| Meter lấy từ đâu? | Người dùng chọn 2, 3, 4; ước lượng tự động đang hoàn thiện; chưa biết thì nhảy Hào Hứng, không nhấn Downbeat |
| Sao TouchGFX mà không vẽ LTDC? | Chương 6 dạy TouchGFX; ảnh chỉ dời nguyên khối nên hai ảnh cùng dời nửa độ nghiêng, cổ vẫn liền (ADR 0006) |
| Không có Board thì sao? | Board ảo chạy cùng giao thức; `stream.test.mjs` đưa mọi byte qua bộ tách khung (§5.1) |

## Còn mở

- Board: phát tiếng (USART1 DMA + `link_feed`, TIM7 + DAC DMA) trên nền first light, rồi TouchGFX, rồi đo theo Bảng 5.2 của đặc tả.
- Tên, MSSV, giảng viên, mã lớp, ampli và loa: điền vào `Report/common/team.tex`.
- Meter tự động; trường vị trí trong khung PCM khi bàn thử thấy mất khung.

## Lệnh kiểm tra

```powershell
mingw32-make -C Src test all
```

```powershell
node --test "App/tests/*.test.mjs"
```

Rồi mở App, bấm "Dùng Board ảo".
