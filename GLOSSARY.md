---
title: Thuật ngữ Spectrumz
updated: 31-12-2026
tags: [spectrumz, glossary, music-theory]
---

# Thuật ngữ Spectrumz

GLOSSARY.md là tài liệu đi kèm trực tiếp với báo cáo project ở [README](README.md). Nó là bước đệm để hiểu nhanh về các thuật ngữ mà sản phẩm sử dụng. Nội dung được chắt lọc từ [Báo cáo đặc tả](Report/spec/spec.pdf) , nơi chứa đầy đủ phần diễn đạt, đi kèm chứng-minh-khái-niệm (Proof-of-Concept) chặt chẽ. 

Ta đi theo đường của một bài nhạc, hiểu sơ qua về Nhạc lý, và cách Spectrumz nắm bắt nó, dẫn đến những bước nhảy thanh thoát của Dam Dam:

```mermaid
flowchart LR
  subgraph APP["App: chuẩn bị, không có hạn chót"]
    A["File nhạc"] --> B["PCM<br/>22,050 Hz"] --> C["Tempo<br/>Beat mark"] --> D["Độ nhấn<br/>Meter, Downbeat"] --> E["File .spz"]
  end
  subgraph BOARD["Board: phát, hạn chót theo mẫu"]
    F["Playout buffer"] --> G["Play position"] --> H["Beat phase<br/>Flip, Dance"]
  end
  E -->|"Link, trong giới hạn Credit"| F
```

## 1. Nhạc lý

Gõ chân theo một bài hát thì mỗi cái gõ là một **phách**. Cứ vài phách lại có một phách nặng hơn hẳn, và quãng giữa hai phách nặng là một **ô nhịp**. Dam Dam chỉ cần biết hai điều đó: phách rơi vào lúc nào, và phách nào mở đầu ô.

<p align="center">
  <img src="Docs/assets/spectrumz-beat.svg" alt="Hai ô nhịp 4/4 ở 120 BPM với chín Beat mark; một phách được phóng to, chia thành ba Flip, và Play position 59,535 rơi vào Flip 1" width="838"/>
</p>

| Thuật ngữ | Ký hiệu | Nghĩa |
|---|:---:|---|
| **Phách** (beat) | | Một cái gõ chân. Trong tài liệu của nhóm, chữ "nhịp" đứng một mình cũng có nghĩa này |
| **Tempo** | $B$ | Số phách mỗi phút, đơn vị BPM. Một phách dài $60 f_s / B$ mẫu |
| **Beat mark** | $b_i$ | Chỉ số mẫu PCM nơi phách thứ $i$ bắt đầu |
| **Ô nhịp** (bar) | | Nhóm phách lặp lại đều đặn |
| **Meter** (trường canh) | $M$ | Số phách trong một ô, từ 2 tới 7. Giá trị 0 nghĩa là chưa rõ |
| **Downbeat** (nhịp mạnh) | | Phách đầu ô |
| **Độ nhấn** (accent) | $a_i$ | Độ mạnh của tiếng bass tại phách thứ $i$ |
| **Beat map** | | Mọi Beat mark, cộng Meter và Downbeat đầu tiên của cả bài |

**Số chỉ nhịp và Meter.** Bản nhạc ghi 3/4 hay 6/8: số trên đếm phách, số dưới cho biết loại nốt làm một phách. Spectrumz chỉ giữ số phách thật sự nghe được. Bài 6/8 chậm có $M = 6$; bài 6/8 nhanh, người nghe gõ hai cái mỗi ô, có $M = 2$.

### Meter chọn điệu nhảy

Mỗi phách của ô ứng với một tư thế, gọi là **Node**. Dam Dam tới Node đúng lúc phách vang lên, rồi lượn theo một đường cong sang Node kế tiếp. Số Node bằng $M$, nên Meter một mình quyết định **Dance**.

| $M$ | Nhóm phách | Dance |
|:---:|:---:|---|
| 2 | 2 | **Vô Tư**: lắc đầu hai bên |
| 3 | 3 | **Du Dương**: lượn như sóng |
| 4 | 4 | **Hào Hứng**: nảy mỗi phách |
| 5 | 3 + 2 | Du Dương rồi Vô Tư |
| 6 | 3 + 3 | Du Dương sang phải rồi sang trái |
| 7 | 2 + 2 + 3 | Vô Tư hai lần rồi Du Dương |
| 0 | | Hào Hứng, không nhấn Downbeat |

## 2. File `.spz`

**File Spectrumz** là thứ duy nhất Board nhận: một header 24 byte, bảng Beat mark, rồi PCM. **PCM** là âm thanh số chưa nén; ở đây mỗi mẫu dài 16 bit, một kênh, $f_s = 22{,}050$ mẫu mỗi giây.

<p align="center">
  <img src="Docs/assets/spectrumz-spz-layout.svg" alt="Bố cục từng byte của file .spz: header 24 byte, bảng Beat mark u32, khối PCM s16le, kèm ví dụ little-endian của số 22,050" width="838"/>
</p>

- **Little-endian:** byte thấp đứng trước. Cả Cortex-M4 lẫn máy tính x86 đều đọc số theo thứ tự này.
- **Beat mark là chỉ số mẫu**, không phải giây. Board đếm mẫu để phát tiếng, nên chỉ cần so hai số nguyên là biết đang ở phách nào.
- **Mốc đóng:** Beat mark cuối cùng nằm ở hoặc sau mẫu cuối của bài. Nhờ nó, phách cuối vẫn có đủ hai đầu để tính pha.
- **Kích thước:** `24 + 4 × beat_count + 2 × total_samples` byte. Bài 3 phút ở 120 BPM có 361 Beat mark và dài 7,939,468 byte, trong đó bảng Beat mark chỉ chiếm 1,444 byte.
- **File cũng là luồng truyền:** App cắt nó thành các khung `START`, `BEATS`, `PCM` mà không đổi byte nào.

## 3. Tìm phách

Thư viện `web-audio-beat-detector` nghe các đỉnh bass, rồi trả về tempo $B$ và thời điểm $o$ của phách đầu. App trải từ đó một lưới đều, và làm tròn từng mốc từ thời điểm gốc của nó để sai số không cộng dồn:

```math
b_i = \mathrm{round}\left(\left(o + \frac{60\,i}{B}\right) f_s\right)
```

- **Sửa tempo:** với bài có ô 3, 5 hoặc 7 phách, thư viện đôi khi đếm ô thay vì đếm phách. App thử các tempo $B \cdot M / 2^k$, và chỉ đổi khi lưới mới khớp tiếng bass hơn lưới cũ với $F \ge 0.80$ (định nghĩa ngay dưới đây).
- **Phạm vi:** lưới giả định tempo giữ nguyên cả bài. Nhạc thu trong phòng thu hợp với giả định này; bản diễn sống trôi tempo thì phách lệch dần.

**F-measure** chấm lưới so với mốc đúng. Một phách được tính là trúng khi cách mốc đúng không quá 70 ms:

```math
P = \frac{\text{trúng}}{\text{số phách App tìm}}, \qquad R = \frac{\text{trúng}}{\text{số phách thật}}, \qquad F = \frac{2PR}{P + R}
```

Bài có 10 phách, App tìm 9 và trúng 8 thì $P = 0.89$, $R = 0.80$, $F = 0.84$. Ngưỡng đạt của nhóm là $F \ge 0.80$.

## 4. Tính Meter

Thư viện cho biết phách rơi ở đâu, chưa cho biết phách nào mở đầu ô. App tìm nốt phần đó từ một thói quen của nhạc có trống: phách đầu ô thường nặng bass nhất. Nếu gập dãy độ nhấn đúng theo độ dài ô, các phách nặng sẽ chồng lên cùng một vị trí.

<p align="center">
  <img src="Docs/assets/spectrumz-meter.svg" alt="Hai mươi tư phách có độ nhấn lặp 3, 2, 2 được gập theo M = 2, 3, 4 và 6; M = 3 được chọn với điểm 1.00" width="838"/>
</p>

1. **Đo.** Lọc giữ lại phần dưới 200 Hz, rồi lấy trung bình bình phương $e_i$ từ 10 ms trước tới 60 ms sau mỗi Beat mark. Độ nhấn là $a_i = \sqrt{e_i}$; căn bậc hai giữ cho vài phách quá to không lấn át cả bài.
2. **Gập.** Với mỗi $M$ từ 2 tới 7, tính trung bình $\bar a_p$ của các phách đứng ở vị trí $p$ trong ô, tức $i \bmod M = p$.
3. **Chấm.** Điểm $S_M$ là phần dao động của độ nhấn mà ô $M$ phách giải thích được, với $N$ là số phách và $\bar a$ là trung bình cả bài:

```math
S_M = 1 - \frac{\sum_i (a_i - \bar a_{i \bmod M})^2}{\sum_i (a_i - \bar a)^2} \cdot \frac{N - 1}{N - M}
```

4. **Chọn.** Bắt đầu từ $M = 2$; ô dài hơn chỉ thắng khi điểm cao hơn rõ rệt. Downbeat là vị trí có trung bình lớn nhất.

Thống kê gọi $S_M$ là $R^2$ hiệu chỉnh. Thừa số $(N-1)/(N-M)$ trừ đi phần lợi mà ô dài được hưởng chỉ vì có nhiều vị trí hơn để khớp. Với ví dụ trong hình, sáu điểm là:

| $M$ | 2 | 3 | 4 | 5 | 6 | 7 |
|---|:---:|:---:|:---:|:---:|:---:|:---:|
| $S_M$ | −0.05 | **1.00** | −0.15 | −0.17 | 1.00 | −0.31 |

Ba ngưỡng giữ cho kết quả không chạy theo nhiễu:

| Ngưỡng | Giá trị | Chặn điều gì |
|---|:---:|---|
| Số phách tối thiểu | 16 | Đoạn quá ngắn, chưa đủ ô để thấy sự lặp lại |
| Hơn tối thiểu của ô dài | 0.03 | Ô 6 thắng ô 3, hay ô 4 thắng ô 2, chỉ nhờ nhiễu |
| Điểm tối thiểu | 0.10 | Bài không có ô nào nổi bật |

Dưới ngưỡng, App trả $M = 0$ và ghi "không rõ". Bài có bass đều tăm tắp ở mọi phách thuộc loại này: Dam Dam vẫn nhảy đúng phách, chỉ không nhấn đầu ô.

## 5. Phát và bám tiếng

Board không chờ nhận hết bài mới phát. Bài chảy qua **Link** là cáp ST-LINK, vào **Playout buffer** trong RAM, rồi ra DAC. Bên phát quyết định tốc độ, và bên gửi chạy theo.

<p align="center">
  <img src="Docs/assets/spectrumz-playout.svg" alt="Trục số mẫu của bài: phần đã rời đệm, phần đang nằm trong đệm từ r tới w, phần còn trống tới r + C, và Play position n ngay trước r" width="838"/>
</p>

| Thuật ngữ | Ký hiệu | Nghĩa |
|---|:---:|---|
| **Playout buffer** | $C$ | Vòng đệm 64 KB trên Board, giữ PCM đã tới mà chưa phát, sâu 1.49 giây |
| **Credit** | $K$ | Tổng số byte PCM, tính từ đầu bài, mà Board nhận được tới lúc này. Board báo cho App mỗi 20 ms |
| **Underrun** | | Đệm cạn giữa bài, nghe thành một khoảng lặng |
| **Play position** | $n$ | Chỉ số mẫu đang ra loa. Nó đứng sau $r$ không quá 512 mẫu, là phần nằm trong đệm DMA của DAC |
| **Beat phase** | $\varphi$ | Vị trí của $n$ trong phách hiện tại, từ 0 tới 1 |
| **Flip** | $k$, $j$ | Một lần Dam Dam đổi khung hình. Mỗi phách có $k$ Flip, đánh số $j$ từ 0 |

Board tra $n$ trong Beat map để tìm phách đang phát, rồi tính Flip bằng số nguyên:

```math
\varphi = \frac{n - b_i}{b_{i+1} - b_i}, \qquad k = \left\lceil \frac{6\,(b_{i+1} - b_i)}{f_s} \right\rceil, \qquad j = \lfloor \varphi k \rfloor
```

Số 6 là tốc độ sàn: ít nhất 6 Flip mỗi giây ở mọi tempo. Flip $j = 0$ luôn rơi đúng đầu phách, nên bước nhảy trùng tiếng trống. Hình đi theo $n$ chứ không theo đồng hồ, vì vậy khi nhạc ngừng do Underrun hay do nút USER, mèo cũng dừng cùng lúc.

## 6. Cảnh và tương tác

| Thuật ngữ | Nghĩa |
|---|---|
| **Scene** | Một trong năm cảnh App và Board cùng đi qua: Begin, Ready, Hole, Dance, Outro ([chi tiết](Docs/scenes.md)) |
| **Song tag** | Mã 3 tới 4 chữ cái App đặt từ tên bài, hiện trên màn hình lúc nạp |
| **Pause** | Nút USER dừng tiếng ngay; bấm lần nữa thì phát tiếp đúng mẫu đang dở |
| **Tilt** | Góc nghiêng của kit khi xoay như vô lăng, tối đa 30° mỗi bên. Dam Dam nghiêng theo, và giật mình khi quá 20° |
| **Board ảo** | Nửa Board của giao thức chạy ngay trong App, dùng khi chưa cắm kit |

## 7. Tra trong code

| Muốn xem | Hàm | Đọc sâu |
|---|---|---|
| Trải Beat mark | `beatGrid` trong `App/js/convert.js` | [ADR 0002](Docs/adr/0002-beat-analysis-in-the-app.md) |
| Sửa tempo ô lẻ | `correctTempo` trong `App/js/tempo.js` | |
| Đo độ nhấn | `bassAccents` trong `App/js/convert.js` | |
| Chọn Meter | `estimateMeter` trong `App/js/meter.js` | Đặc tả, mục 4.4 |
| Chấm F-measure | `fMeasure` trong `App/js/check.js` | Đặc tả, mục 2.3 |
| Đóng file `.spz` | `buildSpz` trong `App/js/spz.js` | [Giao thức Link](Docs/protocol.md) |
| Tính Credit | `link_credit` trong `Src/core/link.c` | Đặc tả, mục 1.4 |
| Tìm phách, tính Flip | `beat_locate` trong `Src/core/beat.c` | Đặc tả, mục 1.5 |
| Tư thế của Dance | `show_rig` trong `Src/core/show.c` | [Dance path](Docs/scenes.md#dance-path) |
| Chuyển Scene | `scene_next` trong `Src/core/scene.c` | [Scene và Theme](Docs/scenes.md) |
| Cộng góc nghiêng | `tilt_step` trong `Src/core/input.c` | [Button and Tilt](Docs/scenes.md#button-and-tilt) |

Tên gọi chuẩn bằng tiếng Anh cho người viết code, cùng các tên nên tránh, nằm ở [CONTEXT.md](CONTEXT.md).
