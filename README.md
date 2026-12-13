# Pipes-in-IPC

## IPC Pipes Studio — IPC Visual Laboratory

Ứng dụng desktop minh họa giao tiếp liên tiến trình qua pipe cho NetBSD 10.1 amd64. Bạn có thể giữ tiến trình con trước khi đọc, quan sát descriptor của từng PID và so sánh sự kiện trước và sau khi đóng đầu ghi.

Giao diện tiếng Anh dùng GTK 3, GLib, Cairo và GTK CSS. Core C11/POSIX chạy độc lập với X11. Trạng thái nghiệm thu hiện tại có trong [BUILD_STATUS.md](BUILD_STATUS.md).

### Chạy trên NetBSD

Cài các bộ hệ thống comp và X11. Trong máy khách có kho pkgin phù hợp, dùng tài khoản quản trị để cài các gói sau. Dùng `pkgin search gtk3` để xác nhận tên gói ở nhánh pkgsrc đang dùng.

```sh
pkgin install gtk3+ cairo pkgconf adwaita-icon-theme
```

Trong terminal của phiên X11, bằng tài khoản thường, chuyển vào thư mục chứa Makefile và chạy

```sh
export PATH="/usr/pkg/bin:/usr/X11R7/bin:$PATH"
export PKG_CONFIG_PATH="/usr/pkg/lib/pkgconfig:/usr/pkg/share/pkgconfig:/usr/X11R7/lib/pkgconfig"
make check-env
make
make test
make run
```

Trên Debian có thể dùng các gói build-essential, bmake, pkg-config, libgtk-3-dev, libcairo2-dev, adwaita-icon-theme và Xvfb. Thay make bằng bmake để kiểm tra BSD Make. Trên máy không có GTK, `make core` biên dịch worker và `make test-core` chạy các thử nghiệm POSIX. `make debug` dựng lại với ký hiệu gỡ lỗi và `make clean` xóa các binary của dự án.

### Thử ngay

1. Mở **One-way Pipe**, nhập lời nhắn, nhấn **Create** rồi **Write**. Xem PID trong **Process Monitor** trước khi quay lại nhấn **Read**.
2. Chọn **Two-way Pipe → Add integers**, nhập `15 25`, chạy và kiểm tra kết quả 40.
3. Mở **IPC Chat → Open both chats**, chờ hai bên Online, gửi một tin và đối chiếu PID nhận.

Các màn hình còn lại hỗ trợ chia tổng cho 2–8 worker, Named Pipe, Blocking I/O, bốn shell pipeline, sáu tình huống lỗi, lọc và xuất sự kiện. Thống kê chỉ bao gồm hoạt động mà ứng dụng ghi nhận.

### Mã nguồn

| Vị trí | Vai trò |
| --- | --- |
| include | Hợp đồng Event, Peer, Run và trạng thái giao diện |
| src/core, src/system | Pipe, FIFO, phân khung chat, pipeline, lỗi, quản lý tiến trình và FD |
| src/workers, src/controllers | Chương trình điều phối và vòng đời phiên trong Studio |
| src/gui, src/visualization, resources/css | GTK, biểu đồ Cairo và theme |
| scripts, tests | Kiểm tra môi trường, chạy demo và hai bộ kiểm thử |

### Xử lý sự cố

- Thiếu gtk+-3.0.pc hoặc cairo.pc — kiểm tra `pkg-config --modversion gtk+-3.0 cairo` và PKG_CONFIG_PATH.
- Lỗi mở display — chạy từ terminal trong X11 cùng người dùng, xác nhận `xdpyinfo`. Khi DISPLAY trống, make test báo SKIP GTK.
- Không thấy worker hoặc CSS — khởi chạy từ gốc dự án bằng make run.
- FIFO chờ — kiểm tra cả hai đầu, tên FIFO, quyền truy cập và trạng thái trong Event Log. Dùng Close FIFO trước Delete.
- Không thấy read hoặc close — chuyển Activity sang All levels. Lệnh bên ngoài có thể ghi chẩn đoán vào terminal.

### Tài liệu

- [Cài đặt VirtualBox và NetBSD](docs/NETBSD_SETUP.md)
- [Hướng dẫn sử dụng](docs/USER_GUIDE.md)
- [Kiến trúc](ARCHITECTURE.md) và [cơ chế IPC](docs/TECHNICAL_GUIDE.md)
- [Giao thức](API_CONTRACT.md), [kiểm thử](docs/TEST_REPORT.md) và [kịch bản bảo vệ](docs/DEMO_SCRIPT.md)
