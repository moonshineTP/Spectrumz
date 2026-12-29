# SPECTRUMZ

[![Build and test](https://github.com/moonshineTP/Spectrumz/actions/workflows/build.yml/badge.svg)](https://github.com/moonshineTP/Spectrumz/actions/workflows/build.yml)

Thả một bài hát vào App, bấm phát: bo STM32F429I-DISC1 phát nhạc ra loa thụ động, còn mèo Dam Dam trên màn hình nhún đúng nhịp.

- **App:** <https://moonshinetp.github.io/Spectrumz/App/> (Chrome)
- **Môn học:** IT4210 Hệ nhúng, bài tập lớn. Báo cáo theo mẫu [ProjectSample](https://github.com/neittien0110/ProjectSample).

## GIỚI THIỆU

__Đề bài/Mục tiêu sản phẩm:__ Máy phát nhạc nhúng gồm STM32F429I-DISC1, ampli và loa thụ động, đi kèm một App trên trình duyệt. App chuyển nhạc thành file Spectrumz, bo phát file đó ra loa, và mèo Dam Dam nhảy theo nhạc trên màn hình.

__Hướng tiếp cận:__ Xử lý âm thanh nặng nằm ở App, phần thời gian thực nằm ở bo.

- App giải mã mọi định dạng mà Chrome hỗ trợ, đổi về PCM 22.05 kHz mono, rồi dùng thư viện tìm nhịp để dựng bản đồ nhịp (Beat map) cho cả bài.
- App gửi file Spectrumz (PCM + Beat map) qua sợi cáp ST-LINK sẵn có, dùng Web Serial của Chrome. Bo xin dữ liệu theo Credit, nên không bao giờ tràn bộ đệm.
- Bo giữ khoảng 1.5 s nhạc trong bộ đệm phát, đẩy mẫu ra DAC qua DMA, và lật khung hình mèo theo pha nhịp tính từ Beat map.

Lý do của từng lựa chọn nằm trong các [ADR](docs/adr/), và các thuật ngữ được định nghĩa trong [CONTEXT.md](CONTEXT.md).

__Tài liệu:__ [báo cáo đặc tả](Report/spec/spec.pdf) (12 trang), [báo cáo kỹ thuật](Report/report/report.pdf) (4 trang) và [sổ tra cứu vấn đáp](Report/ledger/ledger.pdf). Người mới bắt đầu từ [Report/README.md](Report/README.md).

__Sản phẩm:__

1. Chuyển mọi file nhạc Chrome giải mã được (mp3, wav, flac, ogg, m4a) thành file Spectrumz.
2. Nhận ra bo qua Chrome và phát nhạc chỉ với một sợi cáp USB.
3. Phát ra loa thụ động qua ampli, có bộ đệm khoảng 1.5 s chịu được trục trặc ngắn của đường truyền.
4. Mèo Dam Dam nhảy đúng nhịp, lật ít nhất 6 khung hình mỗi giây, với ba điệu chọn theo trường canh: **Vô Tư** (2/4, đầu lắc qua lại), **Du Dương** (3/4, đầu và thân lượn như sóng), **Hào Hứng** (4/4, thân nhún mỗi nhịp, đầu ngẩng ở nhịp 2 và 4).
5. Mèo được vẽ theo kiểu pixel art, đầu và thân là hai lớp chồng nhau nên cổ không bao giờ hở khi nhảy.

- Ảnh chụp minh họa: _(bổ sung sau buổi ghép trên bo)_

## TÁC GIẢ

- Tên nhóm: **Hug**
- Thành viên trong nhóm

  |STT|Họ tên|MSSV|Công việc|
  |--:|--|--|--|
  |1|_(điền)_|_(điền)_|_(điền)_|
  |2|_(điền)_|_(điền)_|_(điền)_|
  |3|_(điền)_|_(điền)_|_(điền)_|

## MÔI TRƯỜNG HOẠT ĐỘNG

- Dev kit: **STM32F429I-DISC1**, gồm Cortex-M4F 168 MHz, 2 MB flash, 256 KB RAM, SDRAM 8 MB, màn hình ILI9341 2.4 inch 240 × 320 và ST-LINK/V2-B có cổng COM ảo.
- Máy tính: Chrome có Web Serial, cáp USB mini-B sang USB-A.
- Công cụ: STM32CubeMX 6.18.1, STM32CubeIDE 2.2.0, gói STM32CubeF4 1.28.
- Build lõi và bản xem thử trên máy tính Windows (máy trạm hoặc laptop):
  1. Cài [MSYS2](https://www.msys2.org/), mở cửa sổ **MSYS2 MINGW64** và cài gói:
     `pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-make mingw-w64-x86_64-pkgconf mingw-w64-x86_64-SDL2`
  2. Từ thư mục repo: `mingw32-make -C Src test all`. Lệnh chạy test của lõi và Link, rồi tạo `Src/build/pc/damdam.exe`.
  3. `mingw32-make` không đọc được đường dẫn có dấu tiếng Việt; hãy clone vào thư mục không dấu, hoặc gọi `-C` bằng đường dẫn 8.3 của thư mục.

  CI trên GitHub chạy đúng các bước này trên một máy Windows sạch ở mỗi lần push.

  __Bill of materials__

  STT|Tên linh kiện|Ý nghĩa
  --|--|--|
  1|STM32F429I-DISC1|xử lý, DAC phát tiếng, màn hình
  2|Module khuếch đại _(điền model)_|khuếch đại tín hiệu từ DAC
  3|Loa thụ động _(điền Ω, W)_|phát tiếng
  4|Cáp USB mini-B sang USB-A|cấp nguồn, nạp firmware, chở dữ liệu nhạc

## SƠ ĐỒ SCHEMATIC

|STM32F429|Module ngoại vi|Ghi chú|
|--|--|--|
|PA5 (DAC_OUT2)|IN của ampli|tín hiệu âm thanh|
|GND|GND của ampli|chung mass|
|_(theo model ampli)_|VCC của ampli|nguồn cho ampli|
|PA9, PA10 (USART1)|cổng COM ảo của ST-LINK|nối sẵn trên bo|
|LTDC, SPI5|màn hình ILI9341|nối sẵn trên bo|
|FMC|SDRAM 8 MB|nối sẵn trên bo, chứa bộ nhớ khung hình|

Đầu ra OUT+ và OUT− của ampli nối vào hai cực của loa thụ động.

## TÍCH HỢP HỆ THỐNG

```mermaid
flowchart LR
  subgraph PC["Máy tính: Chrome"]
    F["File nhạc<br/>mp3, flac, wav..."] --> D["Giải mã, resample<br/>Web Audio API"]
    D --> T["Tìm nhịp<br/>web-audio-beat-detector"]
    T --> S["Gửi theo Credit<br/>Web Serial"]
  end
  S -->|"cáp ST-LINK, 921,600 baud"| L
  subgraph B["Bo STM32F429I-DISC1"]
    L["link: tách khung,<br/>bộ đệm phát 2 s"] --> P["player: DAC DMA,<br/>đếm Play position"]
    L --> M["beat: pha nhịp, Flip"]
    P --> M
    M --> V["show + TouchGFX: chọn điệu theo trường canh,<br/>dời ảnh đầu và thân của Dam Dam"]
  end
  P --> A["Ampli + loa"]
```

- **Phần cứng:** máy tính chạy Chrome và App; bo STM32F429I-DISC1 nhận nhạc, phát tiếng, vẽ mèo; ampli và loa thụ động biến tín hiệu DAC thành âm thanh.
- **Phần mềm:**

  |Thành phần|Chạy trên|Vai trò|Thư mục|
  |--|--|--|--|
  |App|Chrome, GitHub Pages|giải mã, tìm nhịp, gửi file Spectrumz|`App/`|
  |Lõi dùng chung|bo và máy tính|giao thức Link, pha nhịp, phát, biên đạo ba điệu|`Src/core/`|
  |Hình mèo|sinh lúc build|pixel art 64 × 72, hai lớp đầu và thân|`Src/art/`|
  |Firmware bo|STM32F429I-DISC1|project TouchGFX từ template DISCO Rev E: FreeRTOS, HAL do CubeMX sinh, nối lõi với phần cứng|`Src/port/board/`|
  |Bản giả lập|máy tính (SDL2), Renode|chạy lõi không cần bo, để kiểm thử|`Src/port/pc/`, `Sim/`|

  Giao thức trên cáp và định dạng file Spectrumz: [docs/protocol.md](docs/protocol.md).

## ĐẶC TẢ HÀM

- Một số hàm quan trọng của lõi `Src/core/`:

  ```C
  /**
   * Đưa một byte nhận từ UART vào bộ tách khung.
   * @param  l  trạng thái Link
   * @param  b  byte vừa nhận
   * @return 1 khi đã có trọn một khung đúng CRC, ngược lại 0
   */
  int link_feed(link_t *l, uint8_t b);

  /**
   * Ngữ cảnh âm thanh lấy tối đa n mẫu từ bộ đệm phát.
   * @param  l    trạng thái Link
   * @param  dst  nơi chép mẫu
   * @param  n    số mẫu cần
   * @return số mẫu chép được; ít hơn n nghĩa là cạn đệm (Underrun)
   */
  uint32_t link_pcm_read(link_t *l, int16_t *dst, uint32_t n);

  /**
   * Credit: tổng số byte PCM, tính từ START, mà bo còn nhận được lúc này.
   * App chỉ gửi khi số byte đã gửi còn nhỏ hơn Credit.
   */
  uint32_t link_credit(const link_t *l);

  /**
   * Tìm nhịp chứa Play position n, tính pha nhịp và lần lật khung j.
   * @return false khi n nằm trước nhịp đầu hoặc sau nhịp cuối
   */
  bool beat_locate(const beat_map_t *map, uint32_t n, uint32_t *cursor, beat_pos_t *out);
  ```

## KẾT QUẢ

- Ảnh chụp kèm chú thích và video demo _(bổ sung sau buổi ghép trên bo)_.
