<p align="center">
  <img src="docs/assets/spectrumz-hero.svg" alt="Spectrumz — Máy phát nhạc nhúng có chú mèo Dam Dam nhảy theo nhịp" width="100%"/>
</p>

<p align="center">
  <a href="https://github.com/moonshineTP/Spectrumz/actions/workflows/build.yml"><img src="https://github.com/moonshineTP/Spectrumz/actions/workflows/build.yml/badge.svg" alt="Build and test"/></a>
  <a href="https://moonshinetp.github.io/Spectrumz/App/"><img src="https://img.shields.io/badge/App-GitHub%20Pages-ff6b6b?logo=googlechrome&logoColor=white" alt="Open Spectrumz App"/></a>
  <a href="Report/spec/spec.pdf"><img src="https://img.shields.io/badge/Spec-12%20trang-0072b2" alt="Báo cáo đặc tả"/></a>
  <a href="Report/report/report.pdf"><img src="https://img.shields.io/badge/Report-4%20trang-0072b2" alt="Báo cáo kỹ thuật"/></a>
  <a href="Report/ledger/ledger.pdf"><img src="https://img.shields.io/badge/Ledger-1%20trang-2a201b" alt="Sổ tra cứu vấn đáp"/></a>
</p>

> **Spectrumz** là máy phát nhạc thị giác với biểu tượng chú mèo **Dam Dam** nhảy đúng nhịp chỉ qua một sợi cáp USB.
> - **App (Chrome):** <https://moonshinetp.github.io/Spectrumz/App/> *(có chế độ **Board ảo** chạy thử không cần phần cứng)*
> - **Học phần:** IT4210 Hệ nhúng (Mã lớp `175676`) · Giảng viên hướng dẫn: **Th.s. Nguyễn Đức Tiến** · Mẫu báo cáo: [ProjectSample](https://github.com/neittien0110/ProjectSample)

---

## GIỚI THIỆU

**Đề bài / Mục tiêu sản phẩm:** Xây dựng máy phát nhạc nhúng trên kit **STM32F429I-DISC1** nối ampli và loa thụ động, đi kèm một **App** trên trình duyệt Chrome. App đổi mọi file nhạc thành một **file Spectrumz** (PCM + Beat map), gửi xuống **Board** qua sợi cáp ST-LINK sẵn có; Board phát tiếng ra loa qua DAC và lật khung hình chú mèo **Dam Dam** trên LCD đúng pha nhịp.

**Hướng tiếp cận & Mô hình hóa cốt lõi:** Hệ thống chia việc theo một luật duy nhất: **việc có hạn chót tính bằng mẫu âm thanh chạy trên Board, việc xử lý ngoại tuyến nằm ở App.**

1. **Băng thông & điều khiển luồng bằng Credit:** UART 8N1 ở `921,600` baud chở tối đa $R_L = 92{,}160\text{ B/s}$ (hữu ích $\eta R_L \approx 91{,}600\text{ B/s}$ sau đầu khung), gấp **2.08 lần** tốc độ tiêu thụ $R_{\text{PCM}} = 44{,}100\text{ B/s}$ của PCM `22.05 kHz` mono 16-bit. Board cấp phép cho App qua `STATUS` mỗi `20 ms`:
   $$K = \min\bigl(2(r + C),\; 2T\bigr), \qquad s + \text{len} \le K \;\Longrightarrow\; w - r \le C$$
   Bất biến $w - r \le C$ chặn tràn Playout buffer (`64 KB`, `32,768` mẫu = `1.49 s` trong vùng **CCM**) ngay cả khi gói `STATUS` bị mất. Đồng hồ DAC của Board quyết định $r$, nên Board là đồng hồ chủ và độ lệch thạch anh giữa Host với Board không tích tụ trong đệm.
2. **Pha nhịp & luật lật khung số nguyên:** Board tra Play position $n = r - H$ trong Beat map ($b_i \le n < b_{i+1}$, $\text{span} = b_{i+1} - b_i$, $\text{into} = n - b_i$):
   $$\varphi = \frac{\text{into}}{\text{span}}, \qquad k = \left\lceil \frac{f \cdot \text{span}}{f_s} \right\rceil, \qquad j = \left\lfloor \frac{\text{into} \cdot k}{\text{span}} \right\rfloor, \qquad f = 6\text{ Hz}$$
   Mọi phép tính dùng số nguyên thuần, giúp Board, bản xem trước PC và App vẽ ra cùng một khung hình (`6` đến dưới `9 Flip/s` khi $B \le 180$ BPM; lần lật $j = 0$ luôn trùng đầu nhịp).
3. **Hiển thị hai lớp trên TouchGFX:** **Dam Dam** là pixel art `64 × 72` phóng 3 lần (`192 × 216`), gồm hai lớp đầu và thân chồng nhau `14` hàng ở cổ, dời bằng hai `Image` widget trong `handleTickEvent()`.

**Tài liệu:** [Báo cáo đặc tả](Report/spec/spec.pdf) (12 trang, SoT) · [Báo cáo kỹ thuật](Report/report/report.pdf) (4 trang) · [Phân chia công việc](Report/work-package/work-package.pdf) (2 trang) · [Báo cáo tiền khả thi](Report/prefeasibility/prefeasibility.pdf) (4 trang) · [Sổ tra cứu vấn đáp](Report/ledger/ledger.pdf) (1 trang) · [Hướng dẫn đọc tài liệu](Report/README.md).

**Sản phẩm:**
1. **Convert:** Giải mã mọi file nhạc Chrome hỗ trợ (`mp3`, `wav`, `flac`, `ogg`, `m4a`) về PCM `22.05 kHz` mono 16-bit, nhân đôi mẫu lên `44.1 kHz` khi gọi `web-audio-beat-detector` để rải Beat map, xuất file `.spz`.
2. **Connect & Play một cáp:** Tự lọc cổng ST-LINK (`0x0483`) qua Web Serial, bắt tay `HELLO`/`HELLO_ACK`, phát luồng theo Credit với mốc chờ khởi phát `3 s` (`66,150` mẫu im lặng trên đồng hồ DAC).
3. **Ba điệu nhảy theo Meter:** **Vô Tư** (`2/4`, đầu lắc trái–phải), **Du Dương** (`3/4`, đầu và thân lượn sóng, đầu trễ nửa nhịp), **Hào Hứng** (`4/4`, thân nảy mỗi nhịp, đầu ngẩng nhịp 2 và 4).
4. **Board ảo & Chấm nhịp:** Chạy trọn giao thức ngay trên trình duyệt khi không cắm kit, kèm công cụ chấm F-measure trong cửa sổ `±70 ms`.

- Ảnh minh họa một ô nhịp **Hào Hứng** (`M = 4`, 3 Flip/nhịp, chấm đỏ là Downbeat):

  ![Một ô nhịp Hào Hứng do lõi C11 vẽ](Report/common/figures/damdam-bar.png)

---

## TÁC GIẢ

- **Tên nhóm:** Hug
- **Giảng viên hướng dẫn:** Th.s. Nguyễn Đức Tiến
- **Phân chia công việc chi tiết (4 Use Case × 4 Work Packages = 16 gói việc cân bằng 25%/người):** Xem [Report/work-package/work-package.pdf](Report/work-package/work-package.pdf).
- **Thành viên trong nhóm:**

  | STT | Họ tên | MSSV | Use Case chủ trì & Gói công việc (`WP`) |
  |---:|---|---|---|
  | 1 | Phạm Gia Hưng | `20230036` | **UC1 — Hoạt họa Dam Dam & App** (`WP1.1`–`WP1.4`): Pixel-art 2 lớp & Theme 8 màu; biên đạo 3 Dance số nguyên ($f = 6\text{ Hz}$); máy trạng thái 4 Scene (`Begin/Ready/Hole/Dance`); giao diện App, Board ảo AudioWorklet & GitHub Pages |
  | 2 | Nguyễn Khắc Duy | `202400100` | **UC2 — Xử lý file Spectrumz** (`WP2.1`–`WP2.4`): Giải mã âm thanh về PCM `22.05 kHz` mono 16-bit; nhân đôi `44.1 kHz` tìm nhịp & dựng lưới Beat mark; lọc bass `< 200 Hz` ước lượng Meter/Downbeat; đóng gói nhị phân `SPZ1` (`.spz`) & xuất WAV |
  | 3 | Dương Thanh Minh | `20230047` | **UC3 — Nối mạch thiết bị & Vật lý** (`WP3.1`–`WP3.4`): Đấu nối trực tiếp `PA5/5V/GND` sang module ampli `PAM8403` + loa thụ động (không dùng breadboard); firmware `USART1` DMA vòng & Credit `64 KB` CCM; `TIM7` + `DAC` DMA vòng; màn hình LCD, nút bấm `PA0` & cảm biến Gyro `SPI5` sẵn trên kit |
  | 4 | Phạm Lâm Tùng | `20235867` | **UC4 — Kiểm thử, Đo thực & Phân tích tín hiệu** (`WP4.1`–`WP4.4`): Bộ `≤ 26` unit & parity tests C–JS cùng 3 job CI; phân tích phổ Nyquist/SNR `74 dB` & chấm F-measure `±70 ms` (`N1`); đo băng thông VCP, độ trôi đồng hồ mẫu & tải 10 phút `0 Underrun` (`N2`); quay chậm `240 fps` kiểm khớp hình–tiếng `±40 ms` (`N3`) |

---

## MÔI TRƯỜNG HOẠT ĐỘNG

- **Dev kit:** **STM32F429I-DISC1** — Cortex-M4F `180 MHz`, `2 MB` Flash, `192 KB` SRAM + `64 KB` CCM, `8 MB` SDRAM ngoài qua FMC, LCD ILI9341 `2.4"` (`240 × 320` RGB565), mạch nạp ST-LINK/V2-B tích hợp cổng COM ảo.
- **Host:** Trình duyệt Google Chrome hỗ trợ Web Audio API & Web Serial API; một cáp USB mini-B sang USB-A duy nhất.
- **Toolchain:** STM32CubeMX `6.18.1`, STM32CubeIDE `2.2.0`, STM32CubeF4 `1.28`, X-CUBE-TOUCHGFX, Node.js (test App), MSYS2 MINGW64 (build lõi C11 và bản xem trước SDL2).

**Lệnh dựng và kiểm thử cục bộ:**

```powershell
# 1. Kiểm thử App (28 test: giao thức, vòng đệm, luật 3 s, parity JS-C, Board ảo)
node --test "App/tests/*.test.mjs"

# 2. Dựng và chạy unit test lõi C11 + bản xem trước SDL2 (MSYS2 MINGW64)
# Cài gói: pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-make mingw-w64-x86_64-pkgconf mingw-w64-x86_64-SDL2
mingw32-make -C Src test all

# 3. Dựng toàn bộ 5 PDF báo cáo và kiểm giới hạn trang (cần TeX Live)
bash Report/build.sh
```

> *Lưu ý Windows:* `mingw32-make` không đọc được đường dẫn có dấu tiếng Việt; hãy clone vào thư mục không dấu hoặc truyền đường dẫn 8.3 cho `-C`.

**Bill of materials (triển khai tối giản, không dùng breadboard):**

| STT | Tên linh kiện | Thông số / Ý nghĩa |
|---:|---|---|
| 1 | Kit STM32F429I-DISC1 | MCU Cortex-M4F, DAC 12-bit (`PA5`), LCD ILI9341, nút bấm `PA0`, cảm biến Gyro `SPI5` sẵn trên bo, ST-LINK VCP |
| 2 | Module khuếch đại PAM8403 (`5 V`) | Ampli lớp D tích hợp sẵn tụ ghép chặn DC đầu vào & chiết áp, nối thẳng bằng 3 dây DuPont cái–cái (0 breadboard) |
| 3 | Loa thụ động | Trở kháng `4–8 Ω` (`2–3 W`), bắt trực tiếp vào ngõ ra `OUT+` / `OUT−` của module ampli |
| 4 | Cáp USB mini-B sang USB-A | Một cáp duy nhất cấp nguồn, nạp firmware và chở dữ liệu nhạc |

---

## SƠ ĐỒ SCHEMATIC

| Chân STM32F429 | Kết nối ngoại vi | Ghi chú |
|---|---|---|
| `PA5` (`DAC_OUT2`) | `L_IN` (hoặc `R_IN`) module PAM8403 | Tín hiệu `0–3 V` 12-bit (bật đệm nội DAC, qua tụ ghép AC sẵn trên module, SNR $\approx 74\text{ dB}$) |
| `GND` | `GND` module PAM8403 | Dây DuPont cái–cái trực tiếp, chung mass một điểm chống ù |
| `5V` (rào chân nguồn USB) | `5V` / `VCC` module PAM8403 | Cấp nguồn trực tiếp từ rào chân kit, không qua breadboard |
| `OUT+`, `OUT−` (PAM8403) | Hai cực loa thụ động `4–8 Ω` | Ngõ ra cầu H kéo loa trực tiếp |
| `PA0` & `SPI5` (`PF7/8/9`, `PC1`) | Nút bấm `USER` & cảm biến Gyro `L3GD20`/`I3G4250D` | Hàn sẵn trên kit: đáp ứng trọn yêu cầu cảm biến, nút bấm, màn hình không cần dây ngoài |
| `PA9`, `PA10` (`USART1`) | Cổng COM ảo ST-LINK | Nối sẵn trên bo qua cầu hàn `SB11`, `SB15` (`921,600` baud 8N1) |
| `LTDC`, `SPI5` | Màn hình ILI9341 `240 × 320` | Nối sẵn trên bo, DMA2D quét khung từ SDRAM |
| `FMC` | SDRAM `8 MB` | Nối sẵn trên bo, chứa đệm đôi khung hình |

---

## TÍCH HỢP HỆ THỐNG

```mermaid
flowchart LR
  subgraph H["Host: App trên Chrome"]
    F["Source file<br/>mp3, wav, flac, ogg, m4a"] --> D["Giải mã & Convert<br/>Web Audio 22.05 kHz mono"]
    D --> T["Tìm nhịp (44.1 kHz)<br/>web-audio-beat-detector"]
    T --> S["LinkSession<br/>giữ theo Credit (Web Serial)"]
  end

  S -->|"Link: ST-LINK VCP, 921,600 baud<br/>khung 0xA5 + CRC-16"| L

  subgraph B["Board: STM32F429I-DISC1 (180 MHz)"]
    L["USART1 DMA vòng<br/>link_feed + Playout buffer 64 KB (CCM)"] --> P["TIM7 (90 MHz) + DAC PA5 DMA vòng<br/>H = 256 mẫu (11.6 ms), n = r - H"]
    L --> M["beat_locate<br/>pha nhịp, k, j (số nguyên)"]
    P -->|"Play position n"| M
    M --> V["show_rig / show_place / show_shadow<br/>TouchGFX View (2 Image + bóng)"]
  end

  L -.->|"STATUS mỗi 20 ms<br/>Credit K, Play position n"| S
  P --> A["Lọc RC + Ampli 5 V + Loa"]
  V --> LCD["LCD ILI9341 240x320"]
```

- **Kiến trúc phần mềm & ngân sách tài nguyên:**

  | Thành phần | Chạy trên | Vai trò chính | Thư mục |
  |---|---|---|---|
  | **App** | Chrome (GitHub Pages) | Giải mã, tìm nhịp, dựng `.spz`, gửi theo Credit, Board ảo, chấm F-measure | `App/` |
  | **Lõi C11 dùng chung** | Board, Host SDL2, test | `link`, `player`, `beat`, `show`, `scene` — C11 thuần không gọi HAL | `Src/core/` |
  | **Pixel art** | Sinh lúc build | `make_damdam.py` sinh `damdam.h` & ảnh PNG đầu–thân cho TouchGFX | `Src/art/` |
  | **Firmware Board** | STM32F429I-DISC1 | Template TouchGFX Rev E + CubeMX (USART1/DAC DMA, TIM6/7, FreeRTOS) | `Src/port/board/` |
  | **Bản xem trước & Mô phỏng** | Host (SDL2), Renode | Kiểm thử hiển thị và mô phỏng ELF không cần phần cứng | `Src/port/pc/`, `Sim/` |

- **Ngân sách phần cứng trên STM32F429I-DISC1:**
  - **Băng thông Link:** `91.6 KB/s` hữu ích / `44.1 KB/s` PCM $\Rightarrow$ dư **2.08×**; đệm `64 KB` đầy sau `0.72 s`, chịu tab khựng tới `1.49 s`.
  - **RAM:** Playout buffer `64 KB` đặt trọn trong **CCM** (`0x10000000`, chỉ CPU truy cập); đệm DMA (`3 KB`) + FreeRTOS (`≤ 45 KB`) nằm trong `192 KB` SRAM chính; TouchGFX dùng `300 KB` đệm đôi RGB565 (`< 4%` của `8 MB` SDRAM).
  - **Giao thức khung (`0xA5`, `TYPE`, `LEN ≤ 1024`, payload, `CRC-16/CCITT-FALSE`):** `HELLO (0x01)` $\to$ `START (0x02)` $\to$ `BEATS (0x03)` $\to$ `PCM (0x04)` / `STOP (0x05)`; chiều về gồm `HELLO_ACK (0x81)`, `STATUS (0x82)` mỗi `20 ms`, `LOG (0x83)`. Chi tiết tại [docs/protocol.md](docs/protocol.md), thuật ngữ tại [CONTEXT.md](CONTEXT.md) và các quyết định kiến trúc tại [docs/adr/](docs/adr/).

---

## ĐẶC TẢ HÀM

Các hàm hợp đồng chính trong lõi C11 `Src/core/` (biên dịch sạch cho cả Host lẫn Cortex-M4F với `-Werror`):

```c
/**
 * @brief Đưa một byte nhận từ USART1 vào bộ tách khung Link.
 * @param l  trạng thái Link và Playout buffer
 * @param b  byte vừa nhận từ vòng đệm DMA
 * @return 1 khi đã nhận trọn một khung đúng CRC-16/CCITT-FALSE, ngược lại 0
 */
int link_feed(link_t *l, uint8_t b);

/**
 * @brief Tính Credit: tổng số byte PCM (tính từ START) mà Board còn nhận được.
 * @param l  trạng thái Link
 * @return K = min(2 * (rd + cap), 2 * total); App không bao giờ gửi vượt K
 */
uint32_t link_credit(const link_t *l);

/**
 * @brief Ngữ cảnh callback DMA của DAC lấy tối đa n mẫu (H = 256) khỏi Playout buffer.
 * @param l    trạng thái Link
 * @param dst  bộ đệm đích trước khi dịch 16 -> 12 bit
 * @param n    số mẫu cần lấy
 * @return số mẫu lấy được; nhỏ hơn n nghĩa là Underrun (độn im lặng)
 */
uint32_t link_pcm_read(link_t *l, int16_t *dst, uint32_t n);

/**
 * @brief Tra Play position n trong Beat map, tính pha nhịp và chỉ số Flip bằng số nguyên.
 * @param map     Beat map đã nạp trước khi phát
 * @param n       chỉ số mẫu đang ra loa (n = r - H)
 * @param cursor  con trỏ nhớ nhịp trước (O(1) khi phát xuôi, tìm nhị phân khi tua)
 * @param out     kết quả beat, flip j, flips k, phase_q16
 * @return false khi n nằm ngoài khoảng Beat map (mèo về tư thế nghỉ)
 */
bool beat_locate(const beat_map_t *map, uint32_t n, uint32_t *cursor, beat_pos_t *out);

/**
 * @brief Tính tọa độ đặt hai ảnh đầu–thân trên TouchGFX (đã gộp nửa độ nghiêng thân, cổ luôn kín)
 *        và kích thước bóng elip dưới chân Dam Dam.
 */
void show_place(const show_rig_t *rig, int16_t *body_x, int16_t *body_y,
                int16_t *head_x, int16_t *head_y);
void show_shadow(const show_rig_t *rig, int16_t *cx, int16_t *cy, int16_t *rx, int16_t *ry);
```

---

## KẾT QUẢ

### 1. Kiểm chứng tự động & Tình trạng triển khai

| Tầng kiểm chứng | Phạm vi | Kết quả |
|---|---|---|
| **Đơn vị C11** (`test_link`, `test_core`, `test_scene`) | CRC `0x29B1`, tách khung, bất biến Credit, `k`/`j` ở mép nhịp, cổ liền 3 Dance, 4 Scene & vòng nạp Q0.16 | **Qua** (7 nhóm + 5 ca scene) |
| **App & Đối chiếu JS–C** (`App/tests/*.test.mjs`) | File `.spz`, luật chờ `3 s`, F-measure, mã băm từng khung `240 × 320` JS khớp tuyệt đối lõi C, Board ảo | **Qua** (28/28 test) |
| **CI GitHub Actions** (`windows-msys2`, `arm-core`, `app`) | Dựng sạch Windows, biên dịch lõi cho Cortex-M4F với `-Werror`, chạy 28 test Node | **3/3 job xanh** |
| **Board thật (first light)** | Firmware HAL vẽ mèo bằng BSP/LTDC L8 trên STM32F429I-DISC1 (`27,340 B`, đọc khung qua SWD) | **Chạy cục bộ** *(chờ ghép audio DMA & TouchGFX)* |

### 2. Sáu tiêu chí nghiệm thu

| Mã | Tiêu chí | Ngưỡng đạt | Tình trạng |
|---|---|---|---|
| **N1** | Bám nhịp | `F-measure ≥ 0.80` trong `±70 ms` (bộ bài nhịp gõ + nhạc thật chuẩn) | Công cụ chấm xong, chờ chấm bộ bài |
| **N2** | Liền mạch | `0 Underrun` trong 10 phút phát | Đạt trên Board ảo; chờ đo Board |
| **N3** | Khớp hình, tiếng | Flip `j = 0` lệch tiếng trống `≤ ±40 ms` (quay 240 fps, gồm `≈ 16 ms` LCD) | Chờ đo Board |
| **N4** | Mượt | `≥ 6 Flip/s` ở mọi tempo | Đạt trên lõi C/JS; chờ đo Board |
| **N5** | Một cáp | Một cáp USB duy nhất cấp nguồn, nạp và chở nhạc | Đạt theo thiết kế |
| **N6** | Khởi phát | Tiếng ra sau `3 s` chờ nạp (không quá `3.5 s`) | Đệm đầy sau `0.72 s`; chờ đo Board |

### 3. Minh họa bốn Scene của hệ thống

| Begin (chờ kết nối) | Ready (đã kết nối) | Hole (nạp đệm 3 s) | Dance (nhảy theo nhịp) |
|:---:|:---:|:---:|:---:|
| ![Begin](docs/scenes/s1_begin_first_z.png) | ![Ready](docs/scenes/s3_ready.png) | ![Hole](docs/scenes/s5_hole_loading.png) | ![Dance](docs/scenes/s7_dance.png) |

*(Ảnh chụp thực tế mạch ghép loa và video demo 240 fps trên Board sẽ được bổ sung sau buổi đo bàn thử.)*
