# Kiến trúc
- GTK 3 và Cairo hiển thị mô hình phiên do controller cập nhật trên main loop. Mỗi lần chạy có kênh điều khiển và telemetry tách khỏi dữ liệu thí nghiệm.
- ipc_worker chạy nhóm thí nghiệm hữu hạn và sở hữu các tiến trình con trực tiếp. Parent trên sơ đồ là worker điều phối. Các lệnh pipeline được exec bằng argv cố định.
- ipc_fifo_peer chạy trong tiến trình GTK riêng cho từng đầu FIFO hoặc chat. Studio sở hữu thư mục phiên và FIFO.
- src/system quản lý sự kiện, thời gian, vòng đời tiến trình và descriptor. src/core quản lý giao thức và thí nghiệm. Các màn hình cùng kiểu dùng chung trình dựng và canvas để thống nhất trạng thái. Test gọi cùng mã thực thi dù không có X11.
