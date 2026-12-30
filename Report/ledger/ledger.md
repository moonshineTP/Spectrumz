---
title: Spectrumz, sổ tra cứu vấn đáp
updated: 30-12-2026
tags: [spectrumz, ledger, viva, it4210]
twin: [ledger-body.tex, ledger-ide.tex]
---

# Spectrumz, sổ tra cứu vấn đáp

Nhóm Hug, IT4210 Hệ nhúng. Vấn đáp **31-12-2026 14:00 +07, phòng 803-B1**. Đường dẫn tính từ gốc repo; ký hiệu theo bản đặc tả `Report/spec/spec.pdf`. Sửa bản này thì sửa đồng bộ `ledger-body.tex` (trang 1) và `ledger-ide.tex` (trang 2).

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
| Kiểm thử tự động | C: 44 ca (3 link + 14 core + 8 scene + 19 input) | App & CI | 131 test; CI 3/3 xanh |

## Câu hỏi hay bị hỏi nhất (xếp theo xác suất bị hỏi cao → thấp)

| Ưu tiên / Câu hỏi | Trả lời ngắn, thẳng vào cơ chế |
|---|---|
| **1. Board chỉ là cái loa?** | Không: Board gánh mọi tác vụ thời gian thực có hạn chót cứng gồm DAC qua DMA vòng (11.6 ms/nửa đệm), nhận USART1 DMA, tách khung + CRC-16, cấp Credit, vẽ hoạt hình qua LTDC và tính pha nhịp khóa theo mẫu đã phát (§1.2–1.7). Không cần RTOS: việc gấp nằm ở ngắt có mức ưu tiên, vòng lặp chính chỉ vẽ. |
| **2. Board đã phát tiếng & chạy TouchGFX chưa? Dự phòng?** | Chưa ghép xong: mới có demo UC1 (HAL/BSP: năm Scene, Dance, nút, Gyro trên Board thật); USART1 DMA đã chạy hai chiều trên kit, DAC TIM7 DMA đang ghép; TouchGFX là bước sau. Dự phòng demo: Board ảo trên App (chạy chung giao thức) và bản xem trước SDL2. |
| **3. UART không có flow control, sao đệm không tràn?** | Board gửi Credit `K = min(2(r + C), 2T)` trong STATUS mỗi 20 ms; App chỉ gửi khi `s + len ≤ K`, suy ra `w − r ≤ C` nên đệm 64 KB không bao giờ tràn dù STATUS mất (§1.4). |
| **4. Đồng hồ máy tính lệch Board thì sao?** | Đồng hồ DAC của Board quyết định `r` (mẫu rời Playout buffer), kéo tốc độ gửi của App qua Credit; lệch thạch anh không dồn vào đệm, còn pha nhịp đếm chính xác theo `n = r − 2H + d` lấy từ `NDTR` (§1.4–1.5). |
| **5. Sao không bám nhịp trên chip?** | Xử lý DSP âm thanh trên MCU tốn công hơn trọng tâm phần nhúng; tính ngoại tuyến trên App nhìn nhịp từ hai phía nên đúng ngay ô nhịp đầu và giúp Board chỉ cần số nguyên. |
| **6. Sao 22.05 kHz mono, 921,600 baud, 64 KB CCM?** | Stereo 44.1 kHz cần 176.4 KB/s vượt quá 92.16 KB/s của VCP; 22.05 kHz mono cần 44.1 KB/s nên còn dư 2.08× cho khung và tab khựng. Đệm 64 KB là lũy thừa của 2 (index bằng phép AND), đặt trọn vào CCM 64 KB (chỉ CPU truy cập) để dành 192 KB SRAM cho đệm DMA và ngăn xếp. |
| **7. Sao chưa dùng TouchGFX, sao chỉ 6 Flip/s?** | TouchGFX (chương 6) là bước sau; hiện nhóm tự vẽ rồi đưa lên LTDC. Ảnh chỉ dời nguyên khối nên `show_place` dời cả đầu và thân nửa độ nghiêng (cổ chồng 14 hàng không hở). Sàn `f = 6` Hz cho 6–9 Flip/s, `j = 0` trùng đầu nhịp, đủ mượt cho pixel art. |
| **8. Rơi byte hoặc rút cáp giữa chừng?** | CRC-16 sai thì bỏ khung và dò lại `0xA5`; Board ghi LOG, App dừng sau 1.5 s đứng yên. USB tự sửa lỗi nên mất khung chỉ do UART tràn nhận. App gửi HELLO mỗi 1 s giữ sống; im 3 s thì Board phát nốt đệm rồi về Begin, App báo mất kết nối. |
| **9. Không có Board / chưa có Meter tự động?** | Board ảo trong App chạy trọn giao thức qua `encodeFrame`/`FrameParser` (`stream.test.mjs`). Meter từ 2 tới 7 do người dùng chọn trong App; ước lượng tự động `< 200` Hz đang hoàn thiện, chưa rõ thì nhảy Hào Hứng. |

## Mô-đun cốt lõi & Đường dẫn

| File / Đường dẫn | Ý chính để chỉ khi vấn đáp |
|---|---|
| `Src/core/link.c` · `beat.c` | Tách khung `0xA5`, CRC-16, Playout buffer, Credit; `k = ⌈f·span/fs⌉`, `j = ⌊into·k/span⌋` toàn số nguyên |
| `Src/core/show.c` · `scene.c` | Dance theo Meter 2–7, 2 lớp đầu–thân, `show_place`/`show_shadow`; 5 Scene (`Begin/Ready/Hole/Dance/Outro`), vòng nạp Q0.16 |
| `Src/port/board/` | Project CubeMX, dựng và nạp bằng CubeIDE: HAL cho USART1 DMA, DAC PA5 + TIM7 DMA vòng, nút USER; BSP cho LCD và Gyro |
| `App/js/convert.js` · `session.js` · `board-mock.js` | Web Audio + nhân đôi 44.1 kHz cho `web-audio-beat-detector`; luồng `HELLO→START→BEATS→PCM`; Board ảo |
| Repo & App | <https://github.com/moonshineTP/Spectrumz> · <https://moonshinetp.github.io/Spectrumz/App/> |
| Tài liệu | `Report/spec/spec.pdf` (SoT 12 tr.) · `Report/report/report.pdf` (4 tr.) · `Report/prefeasibility/prefeasibility.pdf` (4 tr.) |

## Còn mở & Lệnh kiểm tra

- **Còn mở:** Firmware phát tiếng (USART1 DMA + `link_feed`, TIM7 + DAC DMA) trên nền demo UC1 → ghép TouchGFX → đo bàn thử (Bảng 5.2 đặc tả); chốt model ampli/loa; ước lượng Meter tự động.
- **Lệnh kiểm tra:** `mingw32-make -C Src test all` (lõi C) · `node --test "App/tests/*.test.mjs"` (131 test App) · mở App bấm *"Dùng Board ảo"*.

# Trang 2: dựng từ nguồn trên Cube

Bản LaTeX của trang này là `ledger-ide.tex`, có thêm hai hình chụp CubeMX và CubeIDE. Trang 2 chỉ có trong sổ, không nằm trong báo cáo.

`board.ioc` (CubeMX) → **GENERATE** → `Src/port/board` (HAL + BSP của ST, code nhóm ở `USER CODE`) → **Import** → CubeIDE build ra `board.elf` → **Run** qua ST-LINK → Board hiện Begin ↔ USART1 921,600 baud ↔ App bấm Phát. Thư mục `Src/core` và `Src/port/metronome` liên kết vào project CubeIDE. TouchGFX là project riêng, chưa ghép vào chương trình chính.

## Thao tác theo thứ tự

| Việc | Bấm | Đúng khi thấy | Nhớ |
|---|---|---|---|
| Sơ đồ chân | CubeMX: **File > Load Project**, chọn `Src/port/board/board.ioc` | PA5 `AUDIO_OUT`, PA9 và PA10 `STLINK`, PA0 `B1` | Bấm đúp `.ioc` trong CubeIDE 2.2 mở CubeMX riêng, khác slide chương 3. |
| Sinh code | **Ctrl+S** rồi **GENERATE CODE** | `Core/Src` mới, khối `USER CODE` giữ nguyên | Mất 4–5 phút. FMC: **Write recovery time** ≥ 3, không thì CubeMX từ chối. |
| Import | CubeIDE: **File > Import > General > Existing Projects into Workspace**, chọn `Src/port/board` | Project `board`, có `spectrumz-core` và `spectrumz-uc1` | **Không** tích **Copy projects into workspace**: thư mục liên kết sẽ gãy. |
| Build | **Project > Build Project**, nút búa | `0 errors, 0 warnings`; **Build Analyzer** hiện Flash, RAM | GCC 14.3 của CubeIDE, `-O2`. |
| Nạp | **Run > Run Configurations > STM32 C/C++ Application > board Debug > Run**; lần sau chỉ bấm **Run** | `Download verified successfully`, LCD hiện Begin | Board khởi động lại: vào App bấm **Kết nối Board** lần nữa. |
| Gỡ lỗi | **F11**; **Window > Show View > Live Expressions**, thêm `link_uart_stats` | `rx_frames` tăng, `crc_errors` đứng ở 0 | Đọc RAM qua SWD, chương trình vẫn chạy. |

## Năm file mở sẵn, theo đường đi của dữ liệu

| File | Chỉ vào | Nói |
|---|---|---|
| `main.c` | `MX_..._Init()`, `while (1)` | CubeMX sinh phần khởi tạo, nhóm thêm ba lời gọi trong `USER CODE`. Việc gấp nằm ở ngắt. |
| `io.c` | `HAL_GPIO_EXTI_Callback` | Nút USER (EXTI0) và con quay (TIM3) chạy trong ngắt, vòng lặp chính chỉ đọc kết quả. |
| `link_uart.c` | `HAL_UARTEx_RxEventCallback` | DMA tự ghi byte vào vòng 2,048 B; ngắt đọc vị trí DMA rồi đưa từng byte cho `link.c`. |
| `link.c` | `link_crc16`, `link_feed` | Tách khung, kiểm CRC, giữ đệm nhạc 64 KB. Không gọi HAL nên test được trên PC. |
| `audio_out.c` | `refill`, hai callback của DAC | TIM7 kéo DAC, DMA chạy vòng; nửa đệm nào phát xong thì chép 256 mẫu mới, hạn 11.6 ms. |

## Thầy hỏi kỹ phần cứng: trả lời rồi chỉ code

Trong CubeIDE, **Ctrl+Shift+T** gõ tên hàm để nhảy tới, **F3** vào hàm đang trỏ, **Alt+←** quay lại.

| Câu hỏi | Trả lời | Code |
|---|---|---|
| Nút bấm chạy sao? | Ngắt ngoài EXTI0 ở PA0, cạnh lên. Ngắt chỉ ghi giờ của cạnh đầu tiên rồi thoát. | `HAL_GPIO_EXTI_Callback` (`io.c`); chân ở `gpio.c` |
| Chống dội phím? | SysTick đọc chân mỗi 1 ms; mức mới phải đứng yên hơn 20 ms mới tính, dội một lần là đếm lại. | `io_tick_1ms` → `button_step` (`input.c`); test 20 lần nhấn có dội: `test_bounce` |
| Đầu to hay đầu nhỏ? | Đầu nhỏ: 22,050 = `0x5622` đi trên dây là `22 56 00 00`. Ghép bằng dịch bit nên CPU nào cũng đúng. | `link_rd_u32`, `link_wr_u32` (`link.h`); App: `getUint32(..., true)` |
| Checksum tính sao? | CRC-16: đa thức `0x1021`, bắt đầu `0xFFFF`, tính trên TYPE, LEN, dữ liệu. Dịch trái từng bit, bit rơi ra là 1 thì XOR. HELLO là `A5 01 00 00 AC FB`. | `link_crc16`; so khớp ở `S_CRC1` trong `link_feed`, sai thì bỏ khung |
| Sao không dùng khối CRC của chip? | Khối CRC của F4 chỉ tính CRC-32 với đa thức cố định; khung của nhóm cần CRC-16. | `link_encode` gắn CRC vào khung gửi |
| Con quay đọc thế nào? | TIM3 ngắt 100 Hz, đọc qua SPI5. Giây đầu đứng yên lấy mốc 0, sau đó cộng dồn tốc độ quay thành góc; góc tự rò về 0 để mèo không trôi. | `HAL_TIM_PeriodElapsedCallback` → `tilt_step` |
| Sao mèo ngả ngược? | Con quay đo tốc độ, không đo góc. Giữ 30° trong 3 s, góc rò bớt nên quay về lố -19°, chừng 6 s mới hết. Demo thì lắc, đừng giữ. | `TILT_TAU_MS` 3,000 (`input.h`) |
| LCD vẽ thế nào? | LTDC tự quét khung hình trong SDRAM. Nhóm vẽ vào khung phụ rồi tráo lúc LCD nghỉ, nên hình không xé. | `uc1_step`: `expand`, `present` |
| Dùng cảm ứng không? | Không: nhóm chọn nút USER và nghiêng kit. Chip cảm ứng nằm trên I2C3, chân đã giữ sẵn. | `board.ioc`: PA8, PC9 |

## Cấu hình cần thuộc

| Khối | Cấu hình |
|---|---|
| Đồng hồ | HSE 8/8 × 360/2 = 180 MHz; APB1 45, timer của nó 90; APB2 90 |
| USART1 | 921,600 8N1; RX `DMA2 Stream2` vòng, TX `Stream7` |
| DAC kênh 2 | PA5; TIM7 90 MHz / 4,082 = 22,048 Hz; `DMA1 Stream6` vòng |
| Mức ngắt | số nhỏ chen số lớn: DAC 11, UART 12, SysTick 14, nút và con quay 15 |

## Câu về IDE

- **HAL ở đâu, sao thấy C thuần?** HAL nằm ở `Drivers/`, được gọi trong `Core/Src`, `io.c`, `uc1.c`. Lõi `Src/core` cố ý không gọi HAL để test trên máy tính.
- **Vì sao `MX_LTDC_Init` không được gọi?** `BSP_LCD_Init` đã cấu hình LTDC và SDRAM; gọi thêm là làm hai lần.
- **Hai chân cam PD6, PC10?** B2, R2 của LCD 18 bit; RGB565 không dùng.

## TouchGFX (chương 6)

Bước sau, trên project riêng: **Create New**, board **STM32F429 Discovery Kit** (slide ghi STM32F429I-DISCO Rev E); kéo PNG đầu và thân vào **Images**; **F5** mô phỏng, **F4** sinh code; viết `handleTickEvent()`. Đường dẫn không dấu, không khoảng trắng. Mẫu board tải qua mạng ở lần đầu, nên tải trước.
