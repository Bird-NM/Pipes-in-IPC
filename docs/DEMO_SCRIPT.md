# Kịch bản bảo vệ đồ án

Chuẩn bị terminal ở gốc dự án. Chạy make test rồi make run trong phiên X11. Mở thêm một terminal cho phần đối chiếu hệ thống. Thời lượng gợi ý 10–12 phút.

1. **Overview** — Chỉ ra phiên bản hệ điều hành thực tế, Studio PID, phạm vi đếm theo phiên và sơ đồ Producer → Pipe → Consumer. Reset Statistics.
2. **One-way Pipe** — Nhập `Xin chao`, Create rồi Write. Dừng tại đây để đọc PID, PPID và FD. Read giải phóng Child. So sánh số byte và tìm read trả 0 bằng All levels.
3. **Two-way Pipe** — Chọn Add integers, gửi `15 25`. Giải thích hai mũi tên và kết quả 40. Thử sai cú pháp để quan sát lỗi.
4. **Multi-process** — Chọn 4, nhập `1 2 3 4 5 6 7 8`. Đối chiếu các tổng 3, 7, 11, 15 và kết quả 36. Nhắc lại FD chỉ có ý nghĩa trong từng PID.
5. **Named Pipe / FIFO** — Tạo tên lab01, mở Sender trước. Sau đó mở Receiver, gửi tin và so PID. Đóng cả hai và Delete.
6. **Blocking I/O** — Đặt 2 giây. Đối chiếu read chờ với lần non-blocking trả EAGAIN, poll và read thành công. Dùng 10 giây để minh họa Stop.
7. **Shell Pipeline** — Chạy printf | grep | wc với từ pipe. Hai dòng khớp. Xem dup2, exec và exit của ba chương trình.
8. **Error Laboratory** — Chạy Full để xem số byte thực tế. Broken minh họa SIGPIPE và EPIPE. Deadlock kết thúc nhờ watchdog. Giải thích thứ tự gửi trước.
9. **IPC Chat** — Mở hai cửa sổ, đổi tên, gửi tin UTF-8 hai chiều. Đóng B, chờ A báo Offline, mở lại B và so PID mới.
10. **Process Monitor** — Giữ One-way ở giai đoạn Create. Chọn PID của Child, Inspect Process. Trong terminal NetBSD dùng `ps -ax` và `fstat -p "$CHILD_PID"` sau khi đặt CHILD_PID bằng số đang hiển thị. Kiểm tra lại khi kết thúc. Xem Event Log theo PID, xuất TXT.
11. **ktrace và kdump trên NetBSD** — Thoát Studio, dùng tài khoản thường trong thư mục có quyền ghi. Lệnh bên dưới tạo một thư mục riêng cho trace và chạy lại Studio. Thực hiện One-way rồi thoát để đọc trace. Trace có thể chứa dữ liệu nhập, nên dùng chuỗi minh họa.

    ```sh
    trace_dir=$(mktemp -d /tmp/ipc-trace.XXXXXX)
    ktrace -i -f "$trace_dir/trace" ./bin/ipc_studio
    kdump -f "$trace_dir/trace" | grep -E 'pipe|fork|read|write|close|wait4' | less
    ```

    Đối chiếu theo PID và FD. libc có thể ánh xạ waitpid thành wait4. GTK và GLib cũng tạo syscall trong cùng trace.

12. **Tổng kết** — Pipe truyền luồng byte. EOF phụ thuộc số đầu ghi đang mở. Framing cho phép trao đổi tin nhắn. Kiểm tra không còn tiến trình của phiên vừa đóng và thư mục runtime tương ứng đã biến mất.
