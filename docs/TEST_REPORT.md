# Báo cáo kiểm thử

## Môi trường

Debian 13 amd64, Linux 6.18.64, GCC 14.2, bmake 20200710, GTK 3.24.49, GLib 2.84.4, Cairo 1.18.4, Xvfb 1440 × 960. Bộ phát triển được giải nén vào thư mục riêng từ gói Debian. Cửa sổ chính chạy ở 1280 × 800. Các lệnh chạy tại thư mục chứa Makefile.

| Lệnh | Kết quả quan sát |
| --- | --- |
| bmake check-env | Nhận diện compiler, GTK, Cairo, GLib, DISPLAY, ps và Xvfb. Thiếu fstat, ktrace, kdump của NetBSD. |
| bmake debug và bmake CFLAGS="-g -O0" test | Đạt sau khi sửa kiểm thử timeout. |
| bmake clean rồi bmake -j3 CFLAGS="-O2 -Werror" test | Biên dịch cả ba executable và hai test, không có cảnh báo. Hai vòng core và test GTK đạt. |
| bmake run | Khởi động, chạy Add integers, trả 40 và thoát mã 0. |

## Core

Mỗi vòng của tests/test_core.c chạy 29 phiên worker và một nhóm kiểm thử FIFO/chat. Tổng cộng 58 phiên worker qua hai vòng. Chương trình kiểm tra đúng kết quả và cả những ca dự kiến thất bại. Mỗi phiên có alarm giới hạn thời gian.

- One-way kiểm tra chuỗi thường, rỗng, 16.384 byte qua nhiều lần đọc, đếm byte và lệnh W/R.
- Two-way kiểm tra echo lớn, uppercase ASCII, đảo mã UTF-8, số byte, cộng, sai cú pháp, tràn và đường xử lý timeout. Test gửi SIGALRM sau fork để kích hoạt nhánh timeout sớm. Giá trị ETIMEDOUT phải do đúng PID điều phối báo. Child bị hủy có thể báo ECANCELED sau đó.
- Multi kiểm tra 2, 4 và 8 tiến trình, tổng 36 và tràn tổng khi gộp.
- Blocking kiểm tra đợi ít nhất 140 ms khi yêu cầu 150 ms. Non-blocking kiểm tra EAGAIN hoặc EWOULDBLOCK rồi nhận chuỗi. Có trường hợp gửi SIGTERM giữa lúc chờ.
- Pipeline kiểm tra đủ bốn mẫu, bao gồm đếm hai dòng khớp, sort và uniq.
- Error Laboratory kiểm tra sáu kết quả, bao gồm signal thật trong con, errno và watchdog. Không giả định dung lượng pipe.
- Peer kiểm tra hai thứ tự mở, mất đầu đọc, tên không hợp lệ, thư mục quyền quá rộng, đường dẫn biến mất, trùng tên và tệp thường thay thế FIFO. Kiểm tra 25 tin liên tiếp gồm UTF-8 và tin 8.192 byte, tách header, ghép ba khung và kết nối lại. Các ca parser dùng hai đối tượng Peer với FIFO thật trong test process.
- Kiểm tra số FD mở trong dải 0–1023 của test harness trước và sau mỗi vòng. So sánh số sự kiện fork bên cha với waitpid, xác nhận ECHILD ở harness. Kiểm tra xóa FIFO và rmdir. Đây là kiểm tra có phạm vi, chưa có báo cáo heap từ Valgrind.

## GTK và tài nguyên

tests/test_gui.c khởi động chung studio_main với G_DEBUG=fatal-warnings và X11. Kiểm tra 12 mục sidebar, nút Create/Write/Read, kết quả 40 và 36, pipeline, EAGAIN, bảng FD, Reset lúc chờ, mở hai peer FIFO, bắt tay hai chiều chat, đóng và khởi động lại B, lọc log, Stop Selected và thoát khi có cả peer lẫn worker đang chạy. Xác nhận thư mục phiên biến mất và waitpid trả ECHILD. Có watchdog 45 giây.

Đã thử tương tác riêng bằng X11 với hai cửa sổ có PID khác nhau. Tin 27 byte đến B, B khởi động lại với PID mới, tin 11 byte chiều ngược lại đến A. Phép cộng trên giao diện gửi 5 byte và nhận lại 2 byte. Chưa kiểm tra hộp thoại xuất TXT và clipboard theo cách thủ công.

Một script Python chẩn đoán tạm bên ngoài dự án đọc sai kích thước do padding của Event, thoát trước khi wait và để lại PID 4711 ở trạng thái Z dưới PID 1 của container. Chỉ tiến trình cha hiện tại mới thu hồi được mục này. Bộ test chính đọc sizeof(Event) bằng C. So sánh ps trước và sau lần kiểm thử cuối cho thấy vẫn chỉ có mục cũ đó, không phát sinh zombie mới. Không tìm thấy thư mục ipc-studio-* hoặc studio-test-* còn lại.

## Chưa nghiệm thu

Máy hiện tại không có máy khách NetBSD 10.1, VirtualBox hoặc công cụ trace BSD. Cần chạy lại toàn bộ build, test, kịch bản tương tác và phần đối chiếu fstat, ktrace, kdump trong máy khách. Ghi lại phiên bản gói, độ phân giải, trạng thái tiến trình và kết quả từng nhóm. Xem NETBSD_SETUP.md và DEMO_SCRIPT.md.
