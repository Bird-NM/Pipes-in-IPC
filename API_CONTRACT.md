# Hợp đồng giữa các chương trình

## Worker

Studio chạy từ gốc dự án. `bin/ipc_worker MODE OPTION INPUT` nhận đúng ba đối số, INPUT tối đa 16.384 byte, không chứa NUL. Kết quả nhị phân trên stdout dành cho controller và test harness.

| MODE | OPTION | INPUT |
| --- | --- | --- |
| one | 0 tự động, 1 thủ công | Chuỗi. Thủ công tối đa 512 byte |
| two | 0 echo, 1 upper, 2 reverse, 3 bytes, 4 add | Chuỗi hoặc hai số |
| multi | 2–8 | Dãy số nguyên thập phân |
| block | 0 đến 10000 ms, hoặc -delay-1 cho non-blocking | Chuỗi |
| shell | 0 ls -l, 1 ls, 2 printf, 3 cat | Đường dẫn, mẫu grep hoặc nội dung thật |
| error | 0 empty, 1 full, 2 EOF, 3 broken, 4 deadlock, 5 invalid | Dùng chuỗi rỗng |

Trong one 1, đợi stage 1 rồi ghi đúng một byte W vào stdin. Sau stage 2 gửi R. Đóng stdin ở giai đoạn chờ sẽ hủy. SIGTERM yêu cầu dọn phiên. Khi dừng một con cụ thể, controller ghi PID dạng pid_t cục bộ rồi gửi SIGUSR1 cho worker. Worker kiểm tra PID trong bảng con chưa thu hồi.

Mỗi Event trong [include/ipc.h](include/ipc.h) dùng ABI của cùng bản build. Kích thước tối đa 512 byte đảm bảo một lần ghi nguyên tử trên pipe POSIX. Phía đọc tích lũy đủ sizeof(Event). Đầu ra result dài được chia nhiều Event, ghép text theo thứ tự xuất hiện. Các sự kiện có us đơn điệu ở nguồn, PID, PPID, role, level, call, FD, value, err, bytes và text. FD -1 khi không áp dụng. Với syscall, value là kết quả. Với waitpid, text chứa mã thoát đã giải mã. endpoint mang 0 cho đọc, 1 cho ghi. response và received dùng micro giây. Controller gắn trang và phiên tương ứng với kênh sự kiện. Peer ghi telemetry không chặn nên khi kênh báo đầy, sự kiện đó có thể bị bỏ qua.

Mã thoát 0 cho thí nghiệm đạt điều kiện mong đợi, kể cả tái hiện đúng một lỗi IPC. Mã khác 0 cho thất bại, input sai hoặc bị dừng. Các thử nghiệm không dùng stdout như một thiết bị đầu cuối.

## Peer

`bin/ipc_fifo_peer NAME RX_PATH TX_PATH [--events]` nhận đường dẫn FIFO có sẵn. Để trống một hướng bằng chuỗi rỗng cho Sender hoặc Receiver. --events bật telemetry nhị phân cho Studio.

Mỗi FIFO có một writer. Header dài 8 byte, số nhiều byte theo thứ tự big-endian.

| Offset | Nội dung |
| --- | --- |
| 0–1 | Độ dài phần tin theo byte, tối đa 8.192 |
| 2 | Độ dài tên theo byte, tối đa 63 |
| 3 | H bắt tay hoặc M tin nhắn |
| 4–7 | PID nguồn do cuối gửi lấy qua getpid |
| 8 trở đi | Tên nối với tin, mã hóa UTF-8, không kèm byte NUL |

H có độ dài tên và tin bằng 0. M yêu cầu cả hai khác rỗng và PID khớp bắt tay. PID là định danh do giao thức báo. Peer có một khung chờ gửi, cập nhật offset sau mỗi write. Parser giữ phần đuôi chưa đủ và xử lý nhiều khung trong một lần read. EOF sau bắt tay, EPIPE, giao thức sai hoặc đường dẫn thay đổi làm peer ngắt kết nối. Khi mở lại phía bên kia, peer trao đổi H mới. Tin nhắn chưa ghi hết cần người dùng gửi lại.
