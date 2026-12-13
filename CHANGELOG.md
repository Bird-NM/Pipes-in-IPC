# Nhật ký thay đổi

## 1.0 — Bản thử nghiệm

- Xây dựng ứng dụng GTK 3 với 12 màn hình, Cairo, Inspector và nhật ký lọc theo PID, mức và nội dung.
- Thêm worker C11 cho anonymous pipe, tính tổng song song, blocking, pipeline và sáu tình huống lỗi. Thêm peer độc lập cho FIFO và chat.
- Sửa trường hợp O_NONBLOCK gặp EAGAIN giữa lần nhận payload và EOF. Bổ sung kiểm tra danh tính FIFO và thử lại sau khi một peer đóng.
- Sửa kiểm thử timeout để phân biệt ETIMEDOUT của Parent với ECANCELED của Child. Bổ sung kiểm thử GTK, đọc khung phân mảnh và đóng phiên khi còn tiến trình.
- Chuẩn bị hướng dẫn tiếng Việt, kịch bản bảo vệ và quy trình xác minh trên NetBSD.
