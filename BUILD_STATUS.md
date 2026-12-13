# Trạng thái bản dựng

**Đã kiểm thử trên Debian 13 amd64. Chờ nghiệm thu NetBSD 10.1 amd64 trong VirtualBox.**

| Giai đoạn | Bằng chứng |
| --- | --- |
| 1 · Core | bmake core và test-core đạt. 58 phiên worker qua hai vòng, kèm FIFO và chat. |
| 2 · Desktop | GTK 3.24 trên Xvfb, sidebar đủ 12 trang, dashboard, log, monitor và inspector hoạt động trong kiểm thử. |
| 3 · Thí nghiệm | Kiểm tra trực quan sơ đồ hai chiều và kết quả 15 + 25 = 40. Chạy cả sáu tình huống lỗi trong core. |
| 4 · Chat | Hai PID độc lập, gửi hai chiều, khởi động lại peer. |
| 5 · Tích hợp | Bản debug và bản tối ưu -O2 -Werror qua core và GTK. Đã kiểm tra dừng khi đang chạy, xử lý khung tách/ghép và dọn FIFO. |
| 6 · Phát hành | Có mã nguồn, Makefile, script, tài liệu và kịch bản. Chưa xác minh NetBSD, fstat, ktrace, kdump, hộp thoại xuất file và clipboard. |

Xem [báo cáo](docs/TEST_REPORT.md) về phạm vi kiểm thử, lần chạy chẩn đoán ngoài dự án để lại một mục zombie trên máy cloud và cách kiểm tra lại. Dự án dùng thư mục gốc của kho. Binary nằm trong bin và có thể dựng lại từ nguồn.
