---
title: Hướng dẫn chạy kit thật (UC3)
updated: 31-12-2026
tags: [spectrumz, uc3, physical, bring-up]
---

# Hướng dẫn chạy kit thật (UC3)

Trang này dành cho Minh. Làm từ trên xuống, **bước nào chưa đạt thì dừng ở bước đó** và xem mục [Khi hỏng](#khi-hỏng). Bước 1 và 2 không cần mua gì, không cần cài gì ngoài Chrome.

| Bước | Cần có | Thời gian | Được gì |
|---|---|---|---|
| 1. Nối App | Kit, cáp USB mini-B, Chrome | 10 phút | Hình chạy theo nhạc, chưa có tiếng |
| 2. Phát 10 phút | Như trên | 15 phút | Số liệu N2 |
| 3. Cắm ampli, kiểm tụ | PAM8403 có chân kim, 4 dây cái-cái, đồng hồ đo điện | 15 phút | Biết nối loa có an toàn không |
| 4. Nối loa | Loa 4 đến 8 Ω, từ 0.5 W | 10 phút | Có tiếng |
| [Máy dự phòng](../port/board/README.md#build-and-flash) | Máy của Minh, mạng để tải CubeIDE và CubeMX | Vài giờ, phần lớn là chờ tải | Máy Minh tự nạp được kit và chạy được App |

Không cần breadboard hay điện trở. Bo ampli chỉ có lỗ tròn thì phải hàn chân kim trước, vì dây xỏ qua lỗ sẽ chập chờn.

## 1. Nối App

**Nạp firmware của nhánh `main` trước**, theo [hướng dẫn CubeIDE](../port/board/README.md#build-and-flash). Kit đang chạy bản nào thì xem [hồ sơ nghiệm thu](../../Docs/acceptance.md#which-firmware-the-kit-runs).

1. Cắm cáp vào cổng USB ở phía ST-LINK (CN1). Màn hình hiện mèo ngủ.
2. Mở <https://moonshinetp.github.io/Spectrumz/App/> bằng Chrome trên máy tính.
3. Ở ô **1 Convert**, bấm bài có sẵn **4/4 · Hào Hứng**. Với file tự thả vào, App tự đoán loại nhịp và phách đầu nhịp.
4. Bấm **Kết nối Board**, chọn cổng ST-LINK. Mèo trên kit thức dậy.
5. Bấm **▶ Phát**. Kit nạp khoảng 3 giây rồi mèo nhảy.
6. Bấm nút xanh **USER**: mèo dừng. Bấm lần nữa: nhảy tiếp đúng chỗ cũ. Nghiêng kit sang hai bên: mèo nghiêng theo.

**Đạt khi:** đi đủ năm cảnh (ngủ, chờ, nạp, nhảy, kết), ô **Underrun** và **Khung lỗi CRC** đều bằng 0.

## 2. Phát 10 phút

Thả một file nhạc dài hơn 10 phút, bấm **▶ Phát**, để tab App hiện trên màn hình và không cho máy ngủ.

**Đạt khi:** sau 10 phút, **Underrun** vẫn bằng 0. Ghi cả số **Khung lỗi CRC**, kể cả khi khác 0: bản sửa lỗi đường truyền mới chỉ thử một bài 10 giây, nên đây là phép thử thật đầu tiên của nó.

## 3. Cắm ampli, kiểm tụ

**Rút USB trước khi cắm dây. Chưa nối loa.**

| Chữ trên bo PAM8403 | Chân kit | Lưu ý |
|---|---|---|
| `power +` | `P1-2` (5V) | Không được chạm vào `B`: PA5 chỉ chịu tối đa 4 V |
| `power −` | `P1-64` (GND) | |
| `G` | `P2-64` (GND) | |
| `B` | `P2-21` (PA5) | Chân **phía trong** của hàng in chữ "PA4". Chân phía ngoài là tín hiệu màn hình |
| `rout +`, `rout −` | Để trống | Chỉ nối loa ở bước 4, không bao giờ nối xuống GND. Đây là ngõ ra của `B` |
| `L`, `lout +`, `lout −` | Để trống | |

Soát lại từng dây, vặn núm âm lượng về giữa, rồi cắm USB.

**Vì sao phải kiểm tụ:** khi im lặng, kit vẫn giữ PA5 ở 1.46 V. Tụ ở ngõ vào của bo chặn điện áp một chiều này. Thiếu tụ, ampli khuếch đại nó và đẩy dòng một chiều qua loa, loa có thể nóng rồi cháy.

**Cách A, đồng hồ đo điện:** đặt thang DC 20 V, đo giữa `rout +` và `rout −`, vừa đo vừa vặn núm từ đầu tới cuối.

| Đọc được | Nghĩa là |
|---|---|
| Dưới 0.1 V ở mọi vị trí núm | Có tụ, sang bước 4 |
| Từ 0.1 V trở lên | Không nối loa. Rút USB, báo lại |

Ngưỡng 0.1 V suy từ datasheet PAM8403: khi có tụ, hai ngõ ra chỉ lệch nhau khoảng 10 mV. Cách này chưa ai thử trên bo của nhóm, nên hãy ghi lại số đọc được.

**Cách B, không có đồng hồ:** cần Python, STM32CubeIDE và nhánh `main` tải về máy. Đóng App, mở terminal tại `Src/physical` rồi chạy lệnh dưới. Đạt khi có dòng `PASS speaker: capacitor in the input`.

```powershell
python kit.py wiring --expect speaker
```

## 4. Nối loa

1. Rút USB. Nối hai cực loa vào `rout +` và `rout −`. Vặn núm về mức nhỏ.
2. Cắm USB, mở App, phát lại bài ở bước 1, rồi vặn núm lên từ từ.
3. Sờ vào chip ampli sau một phút. Ấm là bình thường, nóng rát thì rút USB ngay.

**Đạt khi:** tiếng gõ nghe rõ và khớp với bước nhảy.

**Muốn to hơn:** sửa `audio_out_volume` trong [`audio_out.c`](../port/board/Core/Src/audio_out.c), dựng và nạp lại theo [hướng dẫn CubeIDE](../port/board/README.md). Giá trị hiện tại là 26, mức cao nhất cho **loa 8 Ω 0.5 W**. Theo tính toán từ giới hạn 100 mA của chân 5V, mức cao nhất là **26 với loa 8 Ω** và **18 với loa 4 Ω**, nên **thay bằng loa 4 Ω thì phải hạ xuống 18** trước khi vặn núm lên.

**Có thêm đồng hồ đo dòng:** mắc nối tiếp giữa `P1-2` và `power +` khi đang phát to nhất. Cần dưới 100 mA (WP3.1).

## Khi hỏng

| Hiện tượng | Làm gì |
|---|---|
| Chrome không thấy cổng nào | Đổi cáp, vì nhiều cáp chỉ sạc. Kiểm tra đã cắm đúng cổng ST-LINK |
| App báo không mở được cổng | Đóng CubeIDE và các tab App khác, vì mỗi lúc chỉ một chương trình dùng được cổng |
| Mèo đứng hình hoặc App mất kết nối | Bấm nút đen **RESET** trên kit, tải lại trang, nối lại |
| Underrun hoặc lỗi CRC khác 0 | Chụp cả ô số liệu và **Nhật ký Link**, gửi vào PR |
| Màn hình trắng hoặc nhiễu sau khi cắm dây | Rút USB ngay. Dây `B` đang cắm nhầm sang `P2-22` |
| Có hình, không có tiếng | Vặn núm, soát dây `B` và `G`, xem loa có ở `rout` không, rồi chạy `python kit.py tone` để nghe 1 giây âm 440 Hz |
| Chưa rõ lỗi do dây hay do code | `python kit.py wiring` kiểm dây (cần CubeIDE), `python kit.py link` kiểm giao thức (chỉ cần Python). Đóng App trước khi chạy |

**Đường lui:** nếu vẫn chưa có tiếng, dừng sửa và rút dây ampli. Buổi vấn đáp dùng kit cho phần hình, và **Dùng Board ảo** trong App cho phần tiếng.

## Ghi kết quả

Chép bảng này vào bình luận của PR #10. Bước nào chưa làm thì ghi "chưa làm".

| Việc | Cần đạt | Kết quả |
|---|---|---|
| App nối kit, đủ năm cảnh | Đủ | |
| USER dừng và phát tiếp, nghiêng kit | Đúng | |
| Phát 10 phút: Underrun (N2) | 0 | |
| Phát 10 phút: Khung lỗi CRC | Ghi số | |
| Điện áp `rout +` tới `rout −`, hoặc `kit.py wiring` | Dưới 0.1 V, hoặc PASS | |
| Có tiếng, khớp nhịp | Có | |
| Máy Minh dựng, nạp được kit và chạy được App | Được | |
| Dòng chân 5V khi to nhất | Dưới 100 mA | |

## Phần Minh cần giải thích được

Mở sẵn các file này trong CubeIDE. Mỗi câu dưới đây ứng với một hàm để chỉ cho thầy xem.

| Câu hỏi | Ý chính | Chỉ vào |
|---|---|---|
| Nhận UART thế nào mà không mất byte? | DMA chạy vòng tự ghi vào bộ đệm, CPU chỉ đến lấy phần mới | `take()` trong `link_uart.c` |
| Byte bị nhiễu thì sao? | Khung sai CRC-16 bị bỏ, việc nhận vẫn tiếp tục | `link_feed()` trong `link.c` |
| Ai giữ cho bộ đệm 64 KB không tràn? | Kit báo Credit mỗi 20 ms, App chỉ gửi trong mức đó | `board_poll()` trong `board.c` |
| Âm thanh phát đều nhờ đâu? | TIM7 gõ nhịp 22,048 Hz cho DAC, DMA đưa mẫu. Phát xong nửa nào thì nạp lại nửa đó | `refill()` trong `audio_out.c` |
| Vì sao hình khớp tiếng? | Vị trí phát đọc từ bộ đếm DMA, nên hình đi theo mẫu đang ra loa | `audio_out_played()` trong `audio_out.c` |
| Vì sao cần ampli và tụ? | DAC chỉ kéo được tải từ 5 kΩ, loa 8 Ω thì không. Tụ chặn mức 1.46 V một chiều | Bảng dây ở bước 3 |
| Dùng FreeRTOS ở đâu? | Ba task: `report` gửi trạng thái, `input` đọc nút và con quay, `screen` vẽ. Vẽ lâu nhất nên ưu tiên thấp nhất. Âm thanh và UART vẫn ở trong ngắt | `StartScreen()`, `StartReport()`, `StartInput()` trong `freertos.c` |
