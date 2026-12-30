---
title: Dựng máy dự phòng (CubeIDE và CubeMX)
updated: 30-12-2026
tags: [spectrumz, uc3, board, cubemx, cubeide]
---

# Dựng máy dự phòng (CubeIDE và CubeMX)

Trang này dành cho Minh. Làm xong thì máy Minh tự dựng, nạp được kit và chạy được App, thay cho máy của Hưng nếu buổi vấn đáp 14:00 ngày 31-12 có sự cố. **Cài ngay tối 30-12**, vì các bộ cài nặng vài GB.

Mọi thiết lập đã nằm trong repo, nên không phải gõ lại: `board.ioc` giữ cấu hình chân và ngoại vi của CubeMX, `.project`, `.cproject` và `board Debug.launch` giữ cấu hình dựng và nạp của CubeIDE.

## 1. Cài

| Phần mềm | Bản | Lấy ở đâu | Nhớ |
|---|---|---|---|
| STM32CubeIDE | **2.2.0** | [st.com](https://www.st.com/en/development-tools/stm32cubeide.html), cần tài khoản ST | Để thư mục mặc định `C:\ST`. Khi được hỏi, chọn cài cả **ST-LINK drivers** |
| STM32CubeMX | **6.18.1** | [st.com](https://www.st.com/en/development-tools/stm32cubemx.html) | CubeIDE 2.2 không còn kèm CubeMX, phải cài riêng |
| Git | bất kỳ | [git-scm.com](https://git-scm.com/downloads) | Để mọi lựa chọn mặc định |
| Python | 3.8 trở lên | [python.org](https://www.python.org/downloads/) | Tích **Add python.exe to PATH**. Chỉ cần khi chạy App ngoại tuyến hoặc dùng `kit.py` |
| Google Chrome | bất kỳ | | App cần Web Serial, Firefox không có |

Cài đúng số bản. Bản CubeMX mới hơn sẽ đòi chuyển đổi `board.ioc`.

## 2. Lấy code

Hai lệnh này chỉ tải phần code, bỏ kho nhạc mẫu nặng hơn 600 MB:

```powershell
git clone --depth 1 --filter=blob:none --sparse -b feat/link-sound https://github.com/moonshineTP/Spectrumz.git C:\Spectrumz
```

```powershell
git -C C:\Spectrumz sparse-checkout set Src App
```

Đường dẫn nên ngắn, không dấu, không khoảng trắng. Khi PR #8 đã merge thì thay `feat/link-sound` bằng `main`.

## 3. Dựng và nạp

1. Mở CubeIDE, chọn workspace `C:\Spectrumz-ws`, tức là nằm ngoài thư mục code.
2. **File > Import > General > Existing Projects into Workspace**, chọn `C:\Spectrumz\Src\port\board`. **Không** tích **Copy projects into workspace**, vì project chỉ trỏ sang `Src/core` bằng đường dẫn tương đối; mã firmware khác đã nằm sẵn trong `Core/Src` và `Core/Inc`.
3. **Project > Build Project**. Đúng khi dòng cuối là `0 errors, 0 warnings`.
4. Cắm kit vào cổng ST-LINK (CN1), đóng tab App nếu đang mở.
5. **Run > Run Configurations > STM32 C/C++ Application > board Debug > Run**. Từ lần sau chỉ cần nút **Run**.

**Đạt khi:** cửa sổ Console có `Download verified successfully` và màn hình kit hiện mèo ngủ.

## 4. Thử App

Mở <https://moonshinetp.github.io/Spectrumz/App/>, bấm **Kết nối Board**, chọn bài có sẵn **4/4 · Hào Hứng**, rồi **▶ Phát**. Các việc cần nhìn nằm ở bước 1 của [HUONG-DAN.md](../../Physical/HUONG-DAN.md#1-nối-app).

**Phòng thi mất mạng:** chạy App từ thư mục code. Cách này cần Python; sáu bài có sẵn và file `.spz` không cần mạng, còn đổi file mp3 thì cần.

```powershell
cd C:\Spectrumz; python -c "import http.server as h; h.SimpleHTTPRequestHandler.extensions_map['.js']='text/javascript'; h.test(h.SimpleHTTPRequestHandler, port=8765, bind='127.0.0.1')"
```

Lệnh dài hơn `python -m http.server`, vì có máy Windows khai sai kiểu của file `.js`, khiến trang hiện ra mà bấm không ăn. Để cửa sổ đó mở, rồi vào <http://localhost:8765/App/index.html>.

## 5. Mở cấu hình trong CubeMX

**File > Load Project**, chọn `C:\Spectrumz\Src\port\board\board.ioc`. Đối chiếu với bảng này; đủ các dòng là máy Minh có đúng cấu hình của nhóm.

| Tab | Mở mục | Phải thấy |
|---|---|---|
| Pinout & Configuration | hình con chip | PA5 `AUDIO_OUT`, PA9 `STLINK_RX`, PA10 `STLINK_TX`, PA0 `B1` |
| | Connectivity > USART1 | 921,600 baud, 8N1; DMA2 Stream2 (RX, Circular), DMA2 Stream7 (TX) |
| | Analog > DAC | OUT2, Trigger **Timer 7**; DMA1 Stream6, Circular |
| | Timers > TIM7 | Period 4082 − 1, tức 90 MHz / 4,082 = 22,048 Hz |
| | System Core > NVIC | DAC 11, USART1 và DMA của nó 12, TIM6 14, EXTI0 15 |
| | System Core > SYS | Timebase Source **TIM6**, vì FreeRTOS giữ SysTick |
| | Middleware > FREERTOS | CMSIS_V2; ba task `screen`, `report`, `input`; queue `presses` |
| Clock Configuration | | HSE 8 MHz, SYSCLK 180 MHz, APB1 45, APB2 90 |

**Chỉ xem, đừng bấm GENERATE CODE trước buổi vấn đáp.** Code sinh ra đã nằm trong repo, còn sinh lại mất 4 đến 5 phút và cần gói STM32F4 **1.28.3** (**Help > Manage embedded software packages**). Nếu thầy yêu cầu sinh lại thì cứ làm: code của nhóm nằm giữa `USER CODE BEGIN` và `USER CODE END` nên được giữ nguyên.

## 6. Khi máy không dựng được

Hưng gửi riêng file `spectrumz-kit.bin`, dựng sẵn từ đúng nhánh này. Chép vào `C:\Spectrumz`, đóng App và CubeIDE, rồi nạp bằng công cụ đi kèm CubeIDE:

```powershell
& (Get-ChildItem C:\ST\STM32CubeIDE_*\STM32CubeIDE\plugins\*cubeprogrammer.win32*\tools\bin\STM32_Programmer_CLI.exe | Select-Object -First 1) -c port=SWD -w C:\Spectrumz\spectrumz-kit.bin 0x08000000 -v -rst
```

**Đạt khi:** có dòng `Download verified successfully`.

| Hiện tượng | Làm gì |
|---|---|
| `No ST-LINK detected` | Đổi cáp, vì nhiều cáp chỉ sạc. Cắm lại vào CN1. Vẫn không thấy thì chạy lại bộ cài CubeIDE để cài driver ST-LINK |
| CubeIDE hỏi nâng cấp firmware của ST-LINK | Kit này đang chạy tốt với CubeIDE 2.2.0. Nếu vẫn bị hỏi thì đồng ý, và không rút cáp giữa chừng |
| Lỗi thiếu `board.h`, `screen.h` hoặc thư mục `spectrumz-core` | Project đã bị chép vào workspace. Xóa khỏi workspace, **không** tích **Delete project contents on disk**, rồi import lại |
| Nạp được nhưng App không nối được | Mỗi lúc chỉ một chương trình dùng được cổng. Đóng phiên Debug, đóng các tab App khác, tải lại trang |

## 7. Đã thử tới đâu

Ngày 30-12-2026, trên máy của Hưng: tải nhánh về một thư mục mới, import vào một workspace mới, CubeIDE 2.2.0 dựng xong với `0 errors, 0 warnings`. File tạo ra giống từng byte với bản đang chạy trên kit, nên máy Minh dựng đúng thì cũng sẽ ra bản đó. Chưa ai thử các bước này trên một máy chưa cài gì.

## 8. Diễn tập

Làm trọn một lượt **trước 09:00 ngày 31-12**, trên đúng máy sẽ mang đi, rồi chép bảng vào bình luận của PR #8.

| Việc trên máy Minh | Kết quả |
|---|---|
| CubeIDE dựng `0 errors, 0 warnings` | |
| **Run** nạp được, kit hiện mèo ngủ | |
| CubeMX mở được `board.ioc`, khớp bảng ở mục 5 | |
| App nối kit, đi đủ năm cảnh | |
| App chạy từ `localhost` khi tắt Wi-Fi | |

Mang theo: máy, sạc, **hai** cáp mini-B truyền được dữ liệu, kit, và file `spectrumz-kit.bin`.
