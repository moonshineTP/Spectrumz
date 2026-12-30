<p align="center">
  <img src="Docs/assets/spectrumz-hero.svg" alt="Spectrumz: máy phát nhạc nhúng có chú mèo Dam Dam nhảy theo nhịp" width="100%"/>
</p>

<p align="center">
  <a href="https://moonshinetp.github.io/Spectrumz/App/"><img src="https://img.shields.io/badge/App-GitHub%20Pages-ff6b6b?logo=googlechrome&logoColor=white" alt="Mở Spectrumz App"/></a>
</p>

> **Spectrumz** biến file nhạc thành một màn trình diễn nhúng: âm thanh phát từ kit STM32F429I-DISC1 và chú mèo Dam Dam nhảy trên LCD theo đúng nhịp.
> - **App trên Chrome:** <https://moonshinetp.github.io/Spectrumz/App/>
> - **Học phần:** IT4210 Hệ nhúng, mã lớp `175676` · **Giảng viên hướng dẫn:** Th.s. Nguyễn Đức Tiến

---

## Ý tưởng

Spectrumz tách bài toán theo hạn chót thời gian. Phần xử lý nặng như giải mã âm thanh, tìm nhịp và ước lượng Meter chạy trên App. Phần phát âm thanh và hoạt họa chạy trên Board theo từng mẫu âm thanh. Hai bên trao đổi qua một cáp USB duy nhất, nên người dùng chỉ cần cắm kit là có thể biểu diễn.

## Use case

### 1. Tạo bài hát từ file nhạc

Người dùng thả file `mp3`, `wav`, `flac`, `ogg` hoặc `m4a` vào App. App giải mã về PCM `22.05 kHz` mono 16-bit, tìm Beat map, ước lượng Meter cùng Downbeat, rồi đóng gói thành tệp Spectrumz `.spz`. Người dùng xem trước vũ đạo và điểm bám nhịp ngay trên App.

### 2. Phát nhạc và hoạt họa trên kit

Người dùng kết nối Board rồi bấm **Phát**. Board phát âm thanh qua DAC, module khuếch đại và loa thụ động; màn hình LCD chạy năm Scene từ **Begin** đến **Outro**. Dam Dam đi qua từng tư thế theo phách, còn các chấm nhịp và thông tin bài hát cập nhật theo vị trí phát.

### 3. Điều khiển trực tiếp trên kit

Người dùng tạm dừng hoặc phát tiếp bằng nút **USER**. Nghiêng kit sang trái hoặc phải thì thân mèo nghiêng theo nhờ cảm biến góc. Khi nhạc đứng yên quá lâu, mèo sững lại và lườm. Nếu cáp bị rút, Board phát nốt phần đệm rồi trở về **Begin** để đón kết nối mới.

### 4. Dùng không cần kit

App có **Board ảo** mô phỏng giao thức ngay trong trình duyệt. Người dùng vẫn chuyển file, phát thử, xem hoạt họa và chấm độ bám nhịp khi chưa có phần cứng.

## Tính năng

| Nhóm | Chức năng |
|---|---|
| **Chuyển đổi âm thanh** | Nhận `mp3`, `wav`, `flac`, `ogg`, `m4a`; xuất PCM `22.05 kHz` mono 16-bit và tệp `.spz` |
| **Phân tích nhịp** | Tạo Beat map; ước lượng Meter từ 2 đến 7 và vị trí Downbeat; chấm bám nhịp bằng F-measure trong cửa sổ `±70 ms` |
| **Năm Scene** | `Begin`, `Ready`, `Hole`, `Dance`, `Outro` chạy đồng bộ trên LCD của Board và gương trên App |
| **Vũ đạo theo Meter** | Mỗi phách là một nút tư thế; các Meter `5/4`, `6/8`, `7/8` ghép từ nhóm 2 và 3 phách |
| **Tương tác kit** | Nút `USER` tạm dừng/phát tiếp; gyro nghiêng mèo; phản ứng khi nhạc đứng yên; tự về `Begin` khi mất Link |
| **Board ảo** | Mô phỏng trọn luồng kết nối, nạp bài, phát nhạc và hoạt họa mà không cần phần cứng |

### Năm Scene

| Scene | Điều xảy ra |
|---|---|
| **Begin** | Dam Dam quay lưng, ngủ gật; những chữ "z" bay lên ghép thành wordmark. Board chờ kết nối. |
| **Ready** | Mèo quay mặt về phía người xem; App đã sẵn sàng chọn bài và phát. |
| **Hole** | Màn hình xoắn vào hố đen rồi mở thành vòng nạp. Scene kéo dài ít nhất `3 s`, đủ thời gian nạp đệm trước khi phát. |
| **Dance** | Vòng nạp mở như mống mắt; Dam Dam nhảy theo phách, nốt nhạc bay lên từ đường sáng dưới chân. |
| **Outro** | Hết bài, mèo quay lưng ngủ trên sân khấu, vòng nạp khép lại rồi hệ thống tự về **Ready**. |

Ba điệu nhảy chính gồm **Vô Tư** cho `2/4` lắc đầu hai bên, **Du Dương** cho `3/4` lượn như sóng và **Hào Hứng** cho `4/4` nảy mỗi phách.

## Kiến trúc

```mermaid
flowchart LR
  subgraph Host["App trên Chrome"]
    F["File nhạc"] --> C["Convert và phân tích nhịp"]
    C --> V["Xem trước Dam Dam"]
  end

  subgraph Kit["Kit STM32F429I-DISC1"]
    L["Nhận luồng qua USB"] --> A["Phát âm thanh"]
    L --> D["Hoạt họa Dam Dam trên LCD"]
  end

  V -->|"Một cáp USB"| L
```

## Insight thiết kế

- **Chia việc theo hạn chót:** App xử lý ngoại tuyến những bước không cần thời gian thực. Board giữ phần phát âm thanh và hoạt họa chạy đều theo mẫu âm thanh, nên tải tính toán trên vi điều khiển nhẹ và ổn định.
- **Một cáp USB cho cả nguồn, nạp và dữ liệu:** Board là đồng hồ chủ của luồng phát. Board cấp Credit theo vùng đệm `64 KB` trong CCM, tương đương khoảng `1.49 s` âm thanh, để App không gửi vượt sức tiêu thụ. UART `921,600` baud có thông lượng hữu ích khoảng `91.6 KB/s`, dư `2.08` lần so với dòng PCM `44.1 KB/s`. Nhờ vậy độ lệch đồng hồ giữa Host và Board không tích tụ trong bộ đệm.
- **Pha nhịp bằng số nguyên:** Board tính vị trí phát từ số mẫu đã ra khỏi bộ đệm và tiến độ DMA, rồi chia pha bằng số nguyên. Cách này giữ lần lật đầu tiên của mỗi phách trùng đúng thời điểm phát tiếng, đạt ít nhất `6 Flip/s`, và cho cùng một khung hình trên Board, bản xem trước máy tính và App.
- **Dam Dam hai lớp trên LCD:** Hình mèo pixel `64 × 72` được vẽ ở cỡ `2.7` lần thành hai lớp đầu và thân, chồng nhau `14` hàng ở cổ. Hai lớp dịch chuyển độc lập để đầu nghiêng và gật mà cổ vẫn liền, kết hợp bóng ellipse và bảng màu 8 sắc để hoạt họa mượt trên màn hình `240 × 320`.

## Phần cứng

Spectrumz chạy trên kit **STM32F429I-DISC1**: vi điều khiển Cortex-M4F `180 MHz`, LCD ILI9341 `240 × 320`, DAC 12-bit và cảm biến góc trên `SPI5`. Tín hiệu âm thanh đi từ DAC qua module khuếch đại **PAM8403** tới loa thụ động. Một cáp USB mini-B đảm nhiệm đồng thời cấp nguồn, nạp firmware và truyền dữ liệu.

<p align="center">
  <img src="Docs/assets/spectrumz-schematic.svg" alt="Sơ đồ kết nối kit STM32F429I-DISC1, module khuếch đại PAM8403 và loa thụ động" width="838"/>
</p>

## Hình ảnh

| Begin: chờ kết nối | Ready: đã kết nối | Hole: nạp đệm | Dance: nhảy theo nhịp |
|:---:|:---:|:---:|:---:|
| ![Begin](Docs/scenes/s1_begin_first_z.png) | ![Ready](Docs/scenes/s3_ready.png) | ![Hole](Docs/scenes/s5_hole_loading.png) | ![Dance](Docs/scenes/s7_dance.png) |

Minh họa một ô nhịp **Hào Hứng** với `M = 4`, ba Flip mỗi nhịp và chấm đỏ đánh dấu Downbeat:

![Một ô nhịp Hào Hứng](Report/common/figures/damdam-bar.png)

## Tài liệu

- [Thuật ngữ](GLOSSARY.md): nhạc lý, bố cục file `.spz`, cách tính Meter và Credit, kèm hình
- [Báo cáo đặc tả](Report/spec/spec.pdf)
- [Báo cáo kỹ thuật](Report/report/report.pdf)
- [Báo cáo tiền khả thi](Report/prefeasibility/prefeasibility.pdf)
- [Phân chia công việc](Report/work-package/work-package.pdf)
- [Sổ tra cứu vấn đáp](Report/ledger/ledger.pdf)
- [Hướng dẫn đọc tài liệu](Report/README.md)
- [Giao thức Link](Docs/protocol.md), [Scene và Theme](Docs/scenes.md), [Use case](Docs/use-case/README.md)

## Tác giả

Nhóm **Hug**, học phần IT4210 Hệ nhúng.

| Thành viên | MSSV | Phụ trách |
|---|---:|---|
| Phạm Gia Hưng | `20230036` | Hoạt họa Dam Dam, năm Scene, App và tương tác trên kit |
| Nguyễn Khắc Duy | `202400100` | Xử lý âm thanh, Beat map, Meter và định dạng Spectrumz |
| Dương Thanh Minh | `20230047` | Phần cứng, firmware, LCD và mạch âm thanh |
| Phạm Lâm Tùng | `20235867` | Kiểm chứng, đo thực và phân tích tín hiệu |
