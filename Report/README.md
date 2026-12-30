---
title: Report, đọc gì trước
updated: 29-12-2026
tags: [spectrumz, report, onboarding]
derived_from: ledger/ledger.md
---

# Report: tài liệu của Spectrumz

Thư mục này chứa ba tài liệu viết cho người đọc, không phải cho máy dựng. Nếu bạn mới vào nhóm hoặc sắp vấn đáp cùng nhóm, trang này dẫn bạn đi từ "Spectrumz là gì" tới "mở file nào để trả lời câu hỏi nào".

## Spectrumz trong một phút

Bạn thả một bài hát vào một trang web, bấm Play, và một bo mạch nhỏ phát bài đó ra loa, trong khi chú mèo pixel Dam Dam trên màn hình của bo nhảy đúng nhịp.

```mermaid
flowchart LR
  A["App trên Chrome<br/>giải mã, tìm nhịp"] -->|"file Spectrumz<br/>qua một cáp USB"| B["Board STM32F429I-DISC1<br/>phát nhạc, vẽ mèo"]
  B -->|"STATUS: còn nhận bao nhiêu,<br/>đang phát tới đâu"| A
  B --> L["Loa"]
  B --> M["Màn hình: Dam Dam"]
```

Hai nửa chia việc theo một luật dễ nhớ: **việc nào phải xong đúng hạn tới từng mẫu âm thanh thì ở Board, việc còn lại ở App.** App làm việc nặng nhưng không gấp: đọc mp3, tìm nhịp cho cả bài. Board làm việc nhẹ nhưng không được trễ: đẩy mẫu ra loa 22,050 lần mỗi giây và đổi khung hình mèo đúng lúc.

## Ba tài liệu, đọc theo thứ tự nào

| Tài liệu | Dài | Khi nào đọc |
|---|---|---|
| [`ledger/ledger.md`](ledger/ledger.md) (bản PDF: `ledger/ledger.pdf`) | 2 trang | **Đọc đầu tiên** nếu sắp vấn đáp: đường dẫn, số liệu, câu hỏi khó kèm trả lời |
| [`work-package/work-package.pdf`](work-package/work-package.pdf) | 2 trang | Phân rã 4 Use Case thành 16 gói công việc, trần ngân sách tối giản và phân vai trả lời vấn đáp |
| [`report/report.pdf`](report/report.pdf) | 4 trang | Muốn hiểu cả hệ thống trong 10 phút; trang cuối chính là sổ tra cứu |
| [`spec/spec.pdf`](spec/spec.pdf) | 12 trang | Cần lý do và công thức đầy đủ, đi theo đúng thứ tự lý thuyết, phân tích, thiết kế, hiện thực, kiểm thử, triển khai |

## Năm ý cần nắm trước khi đọc mã

1. **File Spectrumz** = âm thanh chưa nén (PCM, 22,050 mẫu mỗi giây, một kênh) cộng **Beat map**, tức danh sách vị trí mẫu nơi mỗi nhịp bắt đầu. App tính Beat map cho cả bài trước khi phát, nên Board không phải tự nghe nhịp.
2. **Link** là cổng COM ảo của mạch nạp ST-LINK có sẵn trên bo, chạy 921,600 baud. Nó chở khoảng 92 KB mỗi giây, gấp đôi lượng nhạc cần, nên còn dư chỗ cho lúc trình duyệt khựng.
3. **Playout buffer và Credit.** Board giữ khoảng 1.5 giây nhạc trong RAM. Nó liên tục báo App "tính từ đầu bài, tôi nhận được tới byte thứ K", và App không bao giờ gửi quá K. Vì thế đệm không bao giờ tràn, dù cáp không có cơ chế chặn nào.
4. **Pha nhịp và Flip.** Board biết mẫu nào đang ra loa, so với Beat map để biết mình đang ở đâu trong nhịp (từ 0 tới 1), rồi đổi khung hình mèo ít nhất 6 lần mỗi giây, lần đầu đúng đầu nhịp. Mọi phép tính dùng số nguyên, nên Board, bản giả lập trên máy tính và App vẽ ra đúng cùng một khung.
5. **Một lõi, ba nơi chạy.** Logic nằm trong `Src/core/` bằng C thuần. Board, bản xem trước trên máy tính và bộ test cùng dùng lõi này. App có bản JavaScript sao chép lõi, và một bài test buộc hai bản ra cùng kết quả.

Mỗi thuật ngữ viết hoa ở trên (App, Board, Link, Beat map, Credit, Flip...) có định nghĩa chính thức trong [`CONTEXT.md`](../CONTEXT.md) ở gốc repo. Lý do của từng lựa chọn lớn nằm trong [`Docs/adr/`](../Docs/adr/).

## Muốn xem tận mắt

- Mở App: <https://moonshinetp.github.io/Spectrumz/App/> bằng Chrome, thả một bài nhạc, bấm "Dùng Board ảo". Board ảo là nửa Board của giao thức chạy ngay trong trình duyệt, nên bạn thấy mèo nhảy mà không cần bo.
- Chạy test của App từ gốc repo:

  ```powershell
  node --test "App/tests/*.test.mjs"
  ```

- Chạy test của lõi C và dựng bản xem trước trên máy tính (cần MSYS2, xem README gốc):

  ```powershell
  mingw32-make -C Src test all
  ```

## Sửa và dựng lại tài liệu

Mỗi tài liệu là LaTeX, dùng chung kiểu trình bày trong `common/`:

| File | Vai trò |
|---|---|
| `common/style.tex` | màu, bảng, hộp, nhãn `[chưa kiểm chứng]` |
| `common/team.tex` | tên nhóm, thành viên, giảng viên: **điền một lần, mọi tài liệu đổi theo** |
| `common/refs.tex` | danh mục nguồn chung; mỗi tài liệu chỉ in nguồn nó trích |
| `common/fig-arch.tex` | hình kiến trúc, dùng ở đặc tả và báo cáo |
| `ledger/ledger-body.tex` | trang 1 của sổ tra cứu, dùng ở `ledger.tex` và trang cuối báo cáo |
| `ledger/ledger-ide.tex` | trang 2: mở, dựng và nạp bằng CubeMX, CubeIDE, TouchGFX; chỉ có trong sổ |

Dựng cả năm PDF và kiểm giới hạn trang (tiền khả thi 6, đặc tả 12, báo cáo 4, sổ tra cứu 2, gói công việc 2) bằng một lệnh, từ gốc repo:

```powershell
bash Report/build.sh
```

Lệnh cần TeX Live có `latexmk` và `pdflatex`. File trung gian nằm trong `*/build/`, đã bị `.gitignore` chặn; chỉ PDF cuối được chép cạnh file `.tex`. Khi sửa `ledger.md`, sửa luôn `ledger-body.tex` (và ngược lại), vì hai bản phải nói cùng một điều.

Nhãn `[chưa kiểm chứng]` màu cam đánh dấu những gì chưa đo trên Board hoặc chưa được nhóm xác nhận. Khi đo xong, thay nhãn bằng con số và nguồn đo.
