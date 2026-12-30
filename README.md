<p align="center">
  <img src="Docs/assets/spectrumz-hero.svg" alt="Spectrumz: Máy phát nhạc nhúng có chú mèo Dam Dam nhảy theo nhịp" width="100%"/>
</p>

<p align="center">
  <a href="https://github.com/moonshineTP/Spectrumz/actions/workflows/build.yml"><img src="https://github.com/moonshineTP/Spectrumz/actions/workflows/build.yml/badge.svg" alt="Build and test"/></a>
  <a href="https://moonshinetp.github.io/Spectrumz/App/"><img src="https://img.shields.io/badge/App-GitHub%20Pages-ff6b6b?logo=googlechrome&logoColor=white" alt="Open Spectrumz App"/></a>
  <img src="https://img.shields.io/badge/MCU-STM32F429I--DISC1-03234b?logo=stmicroelectronics&logoColor=white" alt="STM32F429I-DISC1"/>
  <img src="https://img.shields.io/badge/Audio-DAC%2012--bit-3d312a" alt="DAC 12-bit"/>
  <img src="https://img.shields.io/badge/LCD-ILI9341-0072b2" alt="ILI9341"/>
</p>

> **Spectrumz** là hệ thống phát nhạc nhúng tích hợp hoạt họa chú mèo **Dam Dam** đồng bộ theo nhịp qua một cáp USB duy nhất.
> - **App trên Chrome:** <https://moonshinetp.github.io/Spectrumz/App/>
> - **Học phần:** IT4210 Hệ nhúng, mã lớp `175676` · **Giảng viên hướng dẫn:** Th.s. Nguyễn Đức Tiến

---

## GIỚI THIỆU

**Mục tiêu sản phẩm:** Xây dựng máy phát nhạc nhúng trên kit **STM32F429I-DISC1** kết nối module khuếch đại và loa thụ động, đi kèm **App** chạy trên trình duyệt Chrome. App chuyển tệp âm thanh thành **file Spectrumz** gồm dòng PCM và Beat map, truyền xuống **Board** qua cáp ST-LINK sẵn có. Board phát âm thanh qua DAC và cập nhật khung hình **Dam Dam** trên LCD theo đúng pha nhịp.

**Hướng tiếp cận và mô hình hóa cốt lõi:** Hệ thống phân tách tác vụ theo hạn chót thời gian thực: **tác vụ có hạn chót tính bằng mẫu âm thanh thực thi trên Board; tác vụ xử lý ngoại tuyến đặt tại App.**

1. **Băng thông và điều khiển luồng bằng Credit:** Chuẩn UART 8N1 ở `921,600` baud đạt tốc độ truyền lý thuyết $R_L = 92{,}160\text{ B/s}$ và thông lượng hữu ích $\eta R_L \approx 91{,}600\text{ B/s}$ sau phần đầu khung, gấp **2.08 lần** tốc độ tiêu thụ $R_{\text{PCM}} = 44{,}100\text{ B/s}$ của PCM `22.05 kHz` mono 16-bit. Board cấp phép truyền cho App qua bản tin `STATUS` mỗi `20 ms`:
   $$K = \min\bigl(2(r + C),\; 2T\bigr), \qquad s + \text{len} \le K \;\Longrightarrow\; w - r \le C$$
   Bất biến $w - r \le C$ ngăn tràn Playout buffer dung lượng `64 KB` tương đương `32,768` mẫu và `1.49 s` âm thanh đặt trong vùng nhớ **CCM**, kể cả khi gói `STATUS` bị thất lạc. Đồng hồ DAC của Board quyết định biến $r$, nên Board giữ vai trò đồng hồ chủ và độ lệch thạch anh giữa Host với Board không tích tụ trong đệm.
2. **Pha nhịp và luật lật khung số nguyên:** Board tra vị trí phát chính xác $n = r - 2H + d$ với $r$ là số mẫu rời Playout buffer và $d = (2H - \text{NDTR}) \bmod H$ là số mẫu DMA đã đọc trong nửa đệm hiện tại, tìm hai mốc nhịp $b_i \le n < b_{i+1}$, đặt $\text{span} = b_{i+1} - b_i$ và $\text{into} = n - b_i$:
   $$\varphi = \frac{\text{into}}{\text{span}}, \qquad k = \left\lceil \frac{f \cdot \text{span}}{f_s} \right\rceil, \qquad j = \left\lfloor \frac{\text{into} \cdot k}{\text{span}} \right\rfloor, \qquad f = 6\text{ Hz}$$
   Phép tính số nguyên thuần bảo đảm Board, bản xem trước trên máy tính và App xuất ra cùng một khung hình, đạt tốc độ từ `6` đến dưới `9 Flip/s` với $B \le 180$ BPM và luôn đặt lần lật $j = 0$ trùng đầu nhịp.
3. **Hiển thị hai lớp trên TouchGFX:** **Dam Dam** là ảnh pixel `64 × 72`, khi nhảy vẽ ở cỡ 2.7 lần, tức `172 × 194` điểm ảnh, gồm hai lớp đầu và thân chồng nhau `14` hàng tại cổ, dịch chuyển bằng hai thành phần `Image` trong hàm `handleTickEvent`.

**Hệ thống tài liệu:** [Báo cáo đặc tả](Report/spec/spec.pdf) · [Báo cáo kỹ thuật](Report/report/report.pdf) · [Phân chia công việc](Report/work-package/work-package.pdf) · [Báo cáo tiền khả thi](Report/prefeasibility/prefeasibility.pdf) · [Sổ tra cứu vấn đáp](Report/ledger/ledger.pdf) · [Hướng dẫn đọc tài liệu](Report/README.md).

**Tính năng sản phẩm:**
1. **Chuyển đổi tệp nhạc:** Giải mã các định dạng `mp3`, `wav`, `flac`, `ogg`, `m4a` sang PCM `22.05 kHz` mono 16-bit; nhân đôi mẫu lên `44.1 kHz` khi gọi `web-audio-beat-detector` để xác định lưới Beat mark và xuất tệp `.spz`.
2. **Kết nối và phát qua một cáp:** Lọc cổng ST-LINK mã nhà cung cấp `0x0483` qua Web Serial, bắt tay bằng `HELLO` và `HELLO_ACK`, phát luồng theo Credit với thời gian chờ nạp `3 s` tương đương `66,150` mẫu im lặng trên đồng hồ DAC.
3. **Điệu nhảy khóa theo trường canh:** một ô nhịp có `M` phách thì Dam Dam đi qua đúng `M` nút tư thế, tới nút nào đúng phách nấy, giữa hai nút là đường cong Bézier. **Vô Tư** cho `2/4` lắc đầu hai bên; **Du Dương** cho `3/4` lượn như sóng; **Hào Hứng** cho `4/4` nảy mỗi phách. Nhịp lạ ghép từ nhóm 2 và 3 phách: `5/4 = 3+2`, `6/8 = 3+3`, `7/8 = 2+2+3`.
4. **Board ảo và chấm bám nhịp:** Mô phỏng trọn giao thức ngay trên trình duyệt khi không có phần cứng, tích hợp công cụ tính F-measure trong cửa sổ `±70 ms`.
5. **Tương tác trực tiếp trên kit:** Nút nhấn `USER` tại `PA0` (`F7`) tạm dừng bài, nhấn lần nữa thì phát tiếp đúng chỗ cũ: `20` lần nhấn cho `10` lần dừng và `10` lần phát tiếp, mỗi lần không quá `100 ms`; nhạc đứng từ `1.2 s` trở lên thì mèo sững lại và lườm; cảm biến Gyroscope `L3GD20`/`I3G4250D` trên `SPI5` (`F8`) dùng bộ tích phân suy giảm kèm vùng chết để nghiêng thân mèo theo chiều nghiêng trái/phải của kit, phản hồi không quá `100 ms` và không trôi quá ngưỡng khi đặt yên `60 s`.

Minh họa một ô nhịp **Hào Hứng** với `M = 4`, 3 Flip mỗi nhịp và chấm đỏ đánh dấu Downbeat:

![Một ô nhịp Hào Hứng do lõi C11 vẽ](Report/common/figures/damdam-bar.png)

### Sơ đồ kịch bản

App và Board đi qua năm Scene theo một bài nhạc: số `1` đến `5` là đường chính, chữ `A` đến `G` là các nhánh rẽ.

<p align="center">
  <img src="Docs/assets/spectrumz-scene-flow.svg" alt="Sơ đồ kịch bản: App và Board chuyển qua các Scene Begin, Ready, Loading, Dance, Outro và trao đổi bản tin qua cáp USB" width="100%"/>
</p>

---

## TÁC GIẢ

- **Tên nhóm:** Hug · **Giảng viên hướng dẫn:** Th.s. Nguyễn Đức Tiến
- **Cơ cấu phân chia:** 4 Use Case × 4 Work Packages = 16 gói công việc phân bổ đều 25% mỗi thành viên, chi tiết tại [Report/work-package/work-package.pdf](Report/work-package/work-package.pdf).

| STT | Họ tên | MSSV | Use Case chủ trì và phạm vi công việc |
|---:|---|---|---|
| 1 | Phạm Gia Hưng | `20230036` | **UC1: Hoạt họa Dam Dam, App và Tương tác kit**, `WP1.1–WP1.4`: thiết kế pixel-art 2 lớp và bảng màu Theme 8 sắc; biên đạo Dance số nguyên cho Meter 2 tới 7, mỗi phách một nút, với $f = 6\text{ Hz}$; máy trạng thái 5 Scene gồm `Begin`, `Ready`, `Hole`, `Dance`, `Outro`; giao diện App, Board ảo AudioWorklet, GitHub Pages; chức năng `F7` nút `USER` `PA0` tạm dừng/phát tiếp và `F8` Gyro `SPI5` nghiêng mèo |
| 2 | Nguyễn Khắc Duy | `202400100` | **UC2: Xử lý file Spectrumz**, `WP2.1–WP2.4`: giải mã âm thanh sang PCM `22.05 kHz` mono 16-bit; nhân đôi `44.1 kHz` để phân tích nhịp và tạo lưới Beat mark; lọc dải trầm dưới `200 Hz` ước lượng Meter và Downbeat; đóng gói nhị phân `SPZ1` sang `.spz` và xuất WAV |
| 3 | Dương Thanh Minh | `20230047` | **UC3: Phần cứng và Firmware**, `WP3.1–WP3.4`: đấu nối mạch âm thanh sau chân `P2-21` `PA5`, module `PAM8403`, chốt nối thẳng hay lọc RC sau đo bàn thử theo giới hạn `100 mA` chân `5V`; lập trình `USART1` DMA vòng và Credit `64 KB` CCM; `TIM7` kích `DAC` DMA vòng; dựng nền LCD và FreeRTOS CMSIS-OS2 trên kit |
| 4 | Phạm Lâm Tùng | `20235867` | **UC4: Kiểm thử, Đo thực và Phân tích tín hiệu**, `WP4.1–WP4.4`: xây dựng bộ 75 test Node, 61 ca test C và 3 job CI; phân tích phổ Nyquist, SNR `74 dB` và chấm F-measure `±70 ms` cho `N1`; đo thông lượng VCP, dòng chân 5 V, độ trôi đồng hồ mẫu và độ ổn định 10 phút `0 Underrun` cho `N2`; quay chậm `240 fps` kiểm định đồng bộ hình–tiếng `±40 ms` cho `N3` |

---

## MÔI TRƯỜNG HOẠT ĐỘNG

- **Kit phát triển:** **STM32F429I-DISC1** dùng lõi Cortex-M4F xung `180 MHz`, `2 MB` Flash, `192 KB` SRAM, `64 KB` CCM, `8 MB` SDRAM ngoài qua FMC, màn hình ILI9341 `2.4"` độ phân giải `240 × 320` RGB565 và mạch nạp ST-LINK/V2-B tích hợp cổng COM ảo.
- **Máy trạm Host:** Trình duyệt Google Chrome hỗ trợ Web Audio API và Web Serial API, kết nối qua một cáp USB mini-B sang USB-A.
- **Bộ công cụ:** STM32CubeMX `6.18.1`, STM32CubeIDE `2.2.0`, STM32CubeF4 `1.28`, X-CUBE-TOUCHGFX, Node.js cho kiểm thử App, MSYS2 MINGW64 cho biên dịch lõi C11 và bản xem trước SDL2.

**Lệnh dựng và kiểm thử cục bộ:**

```powershell
# Kiểm thử App: 75 test gồm giao thức, vòng đệm, luật 3 s, đối chiếu JS-C và Board ảo
node --test "App/tests/*.test.mjs"

# Biên dịch và kiểm thử lõi C11 cùng bản xem trước SDL2 trên MSYS2 MINGW64
# Cài gói: pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-make mingw-w64-x86_64-pkgconf mingw-w64-x86_64-SDL2
mingw32-make -C Src test all

# Dựng toàn bộ 5 tệp PDF báo cáo và kiểm tra giới hạn trang bằng TeX Live
bash Report/build.sh
```

> Trên Windows, `mingw32-make` không đọc được đường dẫn có dấu tiếng Việt; hãy lưu mã nguồn tại thư mục không dấu hoặc truyền đường dẫn 8.3 cho tham số `-C`.

**Danh mục linh kiện:**

| STT | Tên linh kiện | Thông số và chức năng |
|---:|---|---|
| 1 | Kit STM32F429I-DISC1 | MCU Cortex-M4F, DAC 12-bit chân `P2-21` `PA5`, LCD ILI9341, cảm biến Gyro `SPI5` và cổng COM ảo ST-LINK |
| 2 | Module khuếch đại PAM8403, 2 kênh, có núm âm lượng | Mạch âm thanh chưa chốt: nối thẳng hay qua lọc RC sẽ quyết định sau khi nghe và đo ở bàn thử |
| 3 | Loa thụ động | Trở kháng `4–8 Ω`, công suất `2–3 W`, nối vào ngõ ra của module khuếch đại |
| 4 | Cáp USB mini-B sang USB-A | Một cáp duy nhất đảm nhiệm cấp nguồn, nạp firmware và truyền luồng dữ liệu |

---

## SƠ ĐỒ SCHEMATIC

<p align="left">
  <img src="Docs/assets/spectrumz-schematic.svg" alt="Sơ đồ đấu nối kit STM32F429I-DISC1, mạch khuếch đại và loa thụ động" width="838"/>
</p>

Tín hiệu âm thanh lấy ở chân `P2-21` (`PA5`). Chân `P2-22` ngay cạnh là `PA4`, đường VSYNC của LCD, nên phải đếm chân trước khi cắm. Nguồn `5 V` ở `P1-1` và `P1-2`; mass ở `P1-63`, `P1-64`, `P2-11`, `P2-29` và `P2-63` theo UM1670 Rev 6, Bảng 7; thêm `P2-64` theo sơ đồ MB1075 Rev E-01, trang 2.

Mạch âm thanh chưa chốt: nối thẳng hay qua lọc RC sẽ quyết định sau khi nghe và đo ở bàn thử. Chân `5 V` của kit chỉ cấp dưới `100 mA` cho mạch ngoài theo UM1670, mục 7.4. Nếu vượt, nhóm giới hạn âm lượng hoặc cấp nguồn rời và phát biểu lại `N5`.

| Chân header và STM32F429 | Kết nối ngoại vi | Ghi chú kỹ thuật |
|---|---|---|
| `P2-21`, `PA5` / `DAC_OUT2` | `L` của ampli `PAM8403` | Tín hiệu `0–3 V` 12-bit, SNR $\approx 74\text{ dB}$; tránh chân `P2-22` `PA4` VSYNC ngay cạnh |
| `P2-64`, `GND` | `G` của ampli | Mass của tín hiệu âm thanh, đi cặp với dây `P2-21` |
| `P1-64`, `GND` | `power −` của ampli | Dây về của nguồn, đi cặp với dây `5V` |
| `P1-2`, nguồn `5V` | `power +` của ampli | Giới hạn dưới `100 mA` theo UM1670 mục 7.4; đo dòng ở bàn thử trước khi chốt cấp nguồn trực tiếp hay nguồn rời |
| `lout +`, `lout −` của ampli | Hai cực loa thụ động `4–8 Ω` | Ngõ ra kéo loa, không cực nào nối `GND`; `R`, `rout +`, `rout −` để trống |
| `PA0` và `SPI5` gồm `PF7/8/9`, `PC1` | Nút `USER` và cảm biến Gyro `L3GD20`/`I3G4250D` trên kit | `F7`: nút `USER` tạm dừng/phát tiếp (`20` lần nhấn: `10` dừng, `10` phát tiếp, `≤ 100 ms`); `F8`: Gyro tích phân suy giảm kèm vùng chết nghiêng thân mèo (`≤ 100 ms`, `0` trôi trong `60 s` yên) |
| `PA9`, `PA10` của `USART1` | Cổng COM ảo ST-LINK | Nối sẵn trên bo qua cầu hàn `SB11`, `SB15`, cấu hình `921,600` baud 8N1 |
| `LTDC`, `SPI5` | Màn hình ILI9341 `240 × 320` | Nối sẵn trên bo, DMA2D quét khung từ SDRAM |
| `FMC` | SDRAM `8 MB` | Nối sẵn trên bo, lưu đệm đôi khung hình cho TouchGFX |

---

## TÍCH HỢP HỆ THỐNG

```mermaid
flowchart LR
  subgraph H["Host: App trên Chrome"]
    F["Source file<br/>mp3, wav, flac, ogg, m4a"] --> D["Giải mã và Convert<br/>Web Audio 22.05 kHz mono"]
    D --> T["Tìm nhịp tại 44.1 kHz<br/>web-audio-beat-detector"]
    T --> S["LinkSession<br/>truyền theo Credit qua Web Serial"]
  end

  S -->|"Link: ST-LINK VCP, 921,600 baud<br/>khung 0xA5 + CRC-16"| L

  subgraph B["Board: STM32F429I-DISC1 180 MHz"]
    L["USART1 DMA vòng<br/>link_feed và Playout buffer 64 KB CCM"] --> P["TIM7 90 MHz + DAC PA5 DMA vòng<br/>H = 256 mẫu, 11.6 ms, n = r - 2H + d"]
    L --> M["beat_locate<br/>pha nhịp, k, j số nguyên"]
    P -->|"Play position n"| M
    M --> V["show_rig, show_place, show_shadow<br/>TouchGFX View 2 lớp và bóng"]
  end

  L -.->|"STATUS mỗi 20 ms<br/>Credit K và Play position n"| S
  P --> A["Mạch âm thanh chưa chốt và Loa"]
  V --> LCD["LCD ILI9341 240x320"]
```

- **Phân tầng phần mềm:**

  | Thành phần | Môi trường chạy | Vai trò chính | Thư mục |
  |---|---|---|---|
  | **App** | Chrome, GitHub Pages | Giải mã, tìm nhịp, tạo `.spz`, truyền theo Credit, Board ảo và chấm F-measure | `App/` |
  | **Lõi C11 dùng chung** | Board, Host SDL2, bộ test | Năm mô-đun `link`, `player`, `beat`, `show`, `scene` viết bằng C11 thuần không gọi HAL | `Src/core/` |
  | **Tài nguyên pixel** | Sinh khi biên dịch | `make_damdam.py` sinh tệp `damdam.h` cùng ảnh PNG đầu và thân cho TouchGFX | `Src/art/` |
  | **Firmware Board** | STM32F429I-DISC1 | Project CubeMX, dựng và nạp bằng STM32CubeIDE: FreeRTOS với ba task `screen`, `report`, `input`; HAL cho USART1, DAC, DMA, TIM6/7 và nút `USER`; BSP của ST cho LCD và Gyro. App điều khiển Scene và truyền nhạc qua Link. TouchGFX chưa ghép ([hướng dẫn](Src/port/board/README.md)) | `Src/port/board/` |
  | **Xem trước và mô phỏng** | Host SDL2 và Renode | Kiểm thử hiển thị và mô phỏng tệp ELF độc lập với phần cứng | `Src/port/pc/`, `Sim/` |

- **Ngân sách tài nguyên trên STM32F429I-DISC1:**
  - **Băng thông Link:** Thông lượng hữu ích `91.6 KB/s` so với dòng PCM `44.1 KB/s` tạo hệ số dư **2.08×**; đệm `64 KB` nạp đầy sau `0.72 s` và chịu gián đoạn tạm thời từ trình duyệt tới `1.49 s`.
  - **Bộ nhớ RAM:** Playout buffer `64 KB` nằm trọn trong vùng **CCM** địa chỉ `0x10000000` do chỉ CPU truy cập; đệm DMA và ngăn xếp FreeRTOS nằm trong `192 KB` SRAM chính và đo từ tệp `.map` khi dựng firmware; TouchGFX dùng `300 KB` đệm đôi RGB565 chiếm dưới `4%` dung lượng `8 MB` SDRAM.
  - **Giao thức khung:** Mỗi khung gồm byte mở `0xA5`, `TYPE`, `LEN ≤ 1024`, dữ liệu tải và `CRC-16/CCITT-FALSE`. Chiều đi gồm `HELLO 0x01`, `START 0x02`, `BEATS 0x03`, `PCM 0x04` và `STOP 0x05`; chiều về gồm `HELLO_ACK 0x81`, `STATUS 0x82` mỗi `20 ms` và `LOG 0x83`. Chi tiết đặc tả tại [Docs/protocol.md](Docs/protocol.md), bảng thuật ngữ tại [CONTEXT.md](CONTEXT.md) và các quyết định kiến trúc tại [Docs/adr/](Docs/adr/).

---

## ĐẶC TẢ HÀM

Các hàm hợp đồng chính trong lõi C11 `Src/core/`, biên dịch không cảnh báo cho cả Host lẫn Cortex-M4F với cờ `-Werror`:

```c
/**
 * @brief Đưa một byte nhận từ USART1 vào bộ tách khung Link.
 * @param l  trạng thái Link và Playout buffer
 * @param b  byte vừa nhận từ vòng đệm DMA
 * @return 1 khi đã nhận trọn một khung đúng CRC-16/CCITT-FALSE, ngược lại 0
 */
int link_feed(link_t *l, uint8_t b);

/**
 * @brief Tính Credit: tổng số byte PCM tính từ START mà Board còn tiếp nhận được.
 * @param l  trạng thái Link
 * @return K = min(2 * (rd + cap), 2 * total); App không gửi vượt ngưỡng K
 */
uint32_t link_credit(const link_t *l);

/**
 * @brief Ngữ cảnh callback DMA của DAC lấy tối đa n mẫu khỏi Playout buffer.
 * @param l    trạng thái Link
 * @param dst  bộ đệm đích trước khi dịch từ 16 xuống 12 bit
 * @param n    số mẫu cần lấy, mặc định H = 256
 * @return số mẫu lấy được; nhỏ hơn n tương ứng với một Underrun và đệm im lặng
 */
uint32_t link_pcm_read(link_t *l, int16_t *dst, uint32_t n);

/**
 * @brief Tra Play position n trong Beat map, tính pha nhịp và chỉ số Flip bằng số nguyên.
 * @param map     Beat map đã nạp trước khi phát
 * @param n       chỉ số mẫu đang phát ra loa, n = r - 2H + d từ NDTR
 * @param cursor  con trỏ nhớ nhịp trước, O(1) khi phát xuôi và tìm nhị phân khi tua
 * @param out     kết quả beat, flip j, flips k, phase_q16
 * @return false khi n nằm ngoài khoảng Beat map
 */
bool beat_locate(const beat_map_t *map, uint32_t n, uint32_t *cursor, beat_pos_t *out);

/**
 * @brief Tính tọa độ đặt hai ảnh đầu và thân trên TouchGFX và kích thước bóng elip dưới chân Dam Dam.
 */
void show_place(const show_rig_t *rig, int16_t *body_x, int16_t *body_y,
                int16_t *head_x, int16_t *head_y);
void show_shadow(const show_rig_t *rig, int16_t *cx, int16_t *cy, int16_t *rx, int16_t *ry);
```

---

## KẾT QUẢ

### 1. Kiểm chứng tự động và tình trạng triển khai

| Tầng kiểm chứng | Phạm vi kiểm thử | Kết quả |
|---|---|---|
| **Đơn vị C11 và Board:** `test_link`, `test_core`, `test_scene`, `test_input`, `test_board`, `test_stage`, `test_demo` | CRC `0x29B1`, tách khung, bất biến Credit, `k` và `j` tại mép nhịp, mỗi phách đúng một nút, cổ liền ở Meter 2 tới 7, 5 Scene, cung vòng nạp Q0.16, nút `USER`, độ nghiêng, luật `1.2 s`, Board ảo với App/DAC giả lập | **Đạt:** 61 ca gồm 3 link, 14 core, 8 scene, 19 input, 8 board, 5 stage, 4 demo |
| **App và đối chiếu JS–C:** `App/tests/*.test.mjs` | Tệp `.spz`, luật chờ `3 s`, F-measure, mã băm từng khung `240 × 320` giữa JS và lõi C, Board ảo | **Đạt:** 75/75 test trên Windows và trên CI |
| **CI GitHub Actions:** `windows-msys2`, `arm-core`, `app` | Biên dịch sạch trên Windows, biên dịch lõi cho Cortex-M4F với `-Werror`, thực thi 75 test Node | **3/3 job xanh** |
| **Demo UC1 trên kit thật:** `Src/port/metronome/` | Năm Scene và các Dance theo bài nhịp gõ không tiếng, vẽ bằng BSP/LTDC; nút `USER` và Gyro; số đo đọc qua SWD | **Đạt `N4`** ngày 30-12-2026: ít nhất `6.000 Flip/s` ở Meter 2 tới 7, sót `0/452`; Gyro không trôi sau `69 s` yên; chờ ghép Link, DAC và TouchGFX |

### 2. Sáu tiêu chí nghiệm thu

| Mã | Tiêu chí | Ngưỡng đạt | Tình trạng |
|---|---|---|---|
| **N1** | Bám nhịp | `F-measure ≥ 0.80` trong `±70 ms` trên bộ bài nhịp gõ và nhạc thật có đáp án chuẩn | Công cụ chấm hoàn tất, chờ chấm bộ bài |
| **N2** | Liền mạch | `0 Underrun` trong 10 phút phát liên tục | Đạt trên Board ảo; chờ đo trên Board |
| **N3** | Khớp hình và tiếng | Flip `j = 0` lệch tiếng trống `≤ ±40 ms` khi quay `240 fps`, đã tính `≈ 16 ms` quét LCD | Chờ đo trên Board |
| **N4** | Mượt | `≥ 6 Flip/s` ở mọi tempo | Đạt trên lõi C và JS; đo trên Board với demo metronome: `6.000 Flip/s` ở 60, 120, 180 BPM, không sót Flip nào |
| **N5** | Một cáp | Một cáp USB duy nhất cấp nguồn, nạp firmware và truyền dữ liệu | Đạt theo thiết kế |
| **N6** | Khởi phát | Âm thanh phát sau `3 s` chờ nạp và không vượt quá `3.5 s` | Đo trên kit ngày 30-12-2026: DAC bắt đầu phát `3.03 s` sau START; chờ nghe qua loa |

### 3. Minh họa các Scene của hệ thống

| Begin: chờ kết nối | Ready: đã kết nối | Hole: nạp đệm 3 s | Dance: nhảy theo nhịp |
|:---:|:---:|:---:|:---:|
| ![Begin](Docs/scenes/s1_begin_first_z.png) | ![Ready](Docs/scenes/s3_ready.png) | ![Hole](Docs/scenes/s5_hole_loading.png) | ![Dance](Docs/scenes/s7_dance.png) |
