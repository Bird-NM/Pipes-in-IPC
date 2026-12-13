# Cơ chế IPC và đường đi của dữ liệu

IPC (Inter-Process Communication) cho phép tiến trình có không gian địa chỉ riêng trao đổi dữ liệu. Pipe là luồng byte có thứ tự do kernel quản lý. Một lần read có thể nhận một phần bản ghi hoặc nhiều bản ghi. Chương trình luôn dùng độ dài thực tế mà syscall trả về.

## Mô hình thực thi

Studio chạy vòng lặp GTK trên một luồng. Controller dùng g_spawn_async_with_pipes để khởi động chương trình mới với kênh điều khiển stdin và telemetry stdout. G_SPAWN_DO_NOT_REAP_CHILD giao quyền waitpid cho controller. Bộ định thời GLib đọc các sự kiện không chặn, ghép đủ một Event và chỉ xử lý một lượng hữu hạn mỗi lượt. Worker xử lý các thao tác có khả năng chờ lâu. Điều này cho phép kéo cửa sổ hoặc nhấn Stop trong lúc một bên đang chờ dữ liệu.

Trong worker, pipe trả về hai descriptor cục bộ, chỉ số 0 đọc, chỉ số 1 ghi. Sau fork, bản sao bảng descriptor trong con cùng trỏ đến các đầu pipe. Con nhận giá trị 0 từ fork, cha nhận PID con. Mỗi bên đóng các đầu dư ngay khi biết vai trò, tránh giữ một bản sao đầu ghi làm bên đọc chờ EOF. FD_CLOEXEC ngăn descriptor nội bộ đi qua exec. Hai giá trị FD bằng nhau ở hai PID phải được diễn giải theo từng bảng descriptor.

## Từng nhóm thí nghiệm

- **One-way** — Parent tạo kênh, fork và gửi byte. Trong chế độ thủ công, Parent chờ W từ GUI. Child chờ tín hiệu riêng trước khi đọc, sau lệnh R. Kênh Control dành cho đồng bộ. Giới hạn thủ công 512 byte cho phép ghi trước khi giải phóng bên đọc. Chế độ tự động đọc từng phần 256 byte đến EOF.
- **Two-way** — Child đọc hết yêu cầu, biến đổi, ghi vào pipe trả lời. Parent đóng đầu ghi rồi mới nhận phản hồi, do đó hai phía biết khi nào mỗi luồng kết thúc. Khoảng Response đo từ trước khi gửi đến khi nhận hết câu trả lời. Cộng số dùng strtoimax và kiểm tra biên trước phép cộng. Reverse đảo thứ tự mã UTF-8, các dấu tổ hợp có thể tách khỏi ký tự gốc.
- **Multi-process** — Tạo hai pipe cho từng worker. Chia theo số lượng phần tử, gửi đoạn văn bản riêng, đóng từng đầu ghi. Kết quả con là số nguyên thập phân. Parent kiểm tra exit, giải mã rồi cộng có kiểm soát tràn. Một tổng trung gian vượt int64_t sẽ làm phiên thất bại.
- **FIFO** — mkdtemp tạo thư mục riêng. mkfifo tạo đối tượng 0600. Kiểm tra chủ sở hữu, loại, số liên kết, dev và inode bằng lstat/fstat. Khi O_WRONLY | O_NONBLOCK trả ENXIO, peer thử lại trong các lượt GLib sau. Đầu đọc chờ khung bắt tay trước khi coi EOF là mất kết nối. Studio kiểm tra lại danh tính FIFO trước unlink.
- **Blocking** — Child báo sẵn sàng qua Control ngay trước read. Parent trì hoãn theo lựa chọn. Ở độ trễ 0, lịch chạy có thể cho phép dữ liệu đến trước read. Các mốc dùng CLOCK_MONOTONIC, bao gồm chi phí điều phối và telemetry. Ở chế độ O_NONBLOCK, Child thực hiện read trước khi cho Parent ghi, kiểm tra EAGAIN hoặc EWOULDBLOCK và chờ poll. Nếu dữ liệu đã đọc hết và writer vẫn chưa đóng, lần đọc tiếp theo cũng có thể trả EAGAIN.
- **Pipeline** — Mỗi lệnh có PID riêng, dup2 đưa đầu đọc về stdin, đầu ghi về stdout. Các lệnh đầu không cần dữ liệu vào dùng /dev/null. Một bản sao telemetry có CLOEXEC ghi thông tin thiết lập trước execvp. Parent thu stdout cuối, chờ mọi lệnh, chấp nhận grep trả 1 khi không có dòng khớp. Đối số được truyền riêng qua argv. Bộ lệnh được xác định trong src/core/pipeline.c.
- **Chat** — Hai hướng dùng hai FIFO, mỗi hướng có một writer. Mỗi peer đọc khung H để biết PID bên kia. Trạng thái Online đòi hỏi gửi xong H cục bộ và nhận H từ phía đối diện. Tin nhắn sau khi ghi hết được đưa vào lịch sử bên gửi. Thời gian hiển thị là thời gian chờ ghi cục bộ. Không có lưu trữ bền vững hay xác nhận đã đọc. Xem API_CONTRACT.md.

## Các lỗi và điều kiện kết thúc

| Hiện tượng | Nguyên nhân và cách xử lý |
| --- | --- |
| Empty | Còn writer, chưa có byte, đọc non-blocking trả EAGAIN. Đợi readiness. |
| Full | Ghi từng khối 512 byte đến khi EAGAIN. Số byte thành công phụ thuộc máy, kích thước khối và lần chạy. Chờ POLLOUT trước khi thử lại. |
| EOF | Sau khi mọi writer đóng, reader vẫn nhận phần còn lại rồi mới đọc được 0. |
| Broken | Khi không còn reader, write phát SIGPIPE. Handler trong con ghi nhận signal bằng sig_atomic_t để quan sát cả EPIPE. |
| Deadlock | Hai con đều giữ một đầu ghi và chờ đọc phía kia. Sau hai tín hiệu sẵn sàng, watchdog dùng poll timeout 1.100 ms, gửi SIGTERM và thu hồi cả hai. Chọn thứ tự gửi trước hoặc multiplex I/O để phá vòng chờ. |
| EBADF | Descriptor đã đóng. Cập nhật trạng thái sở hữu ngay khi đóng. |

Studio gửi SIGTERM đến PID trực tiếp chưa thu hồi. Với tiến trình cháu, Studio chuyển PID đích xuống worker sở hữu, đánh thức bằng SIGUSR1. Worker đối chiếu danh sách con còn sống trước khi gửi tín hiệu. Handler chỉ sửa cờ. Worker chờ dọn tối đa khoảng 400 ms trước SIGKILL, Studio cho chương trình trực tiếp 2 giây. Worker tự động đặt alarm 20 giây, trừ chế độ từng bước. Các SIGKILL từ bên ngoài hoặc sự cố máy ảo có thể làm gián đoạn dọn dẹp.

## Diễn giải dữ liệu

Monitor phản ánh các endpoint được khai báo và trạng thái gần nhất ứng dụng ghi nhận. Thời điểm bắt đầu hiển thị theo đồng hồ tại Studio. Trạng thái chờ là mốc logic khi bắt đầu thao tác. Cột exit dùng 128 cộng số signal khi bị kết thúc bằng tín hiệu. Runtime, phiên và trạng thái scheduler có phạm vi khác nhau.

Dashboard đếm số byte write thành công được instrument, kể cả header và bắt tay FIFO. Không cộng thêm read vào lưu lượng. Các lệnh sau exec chỉ được quan sát qua PID, cấu hình descriptor, exit và luồng cuối. Không suy diễn byte bên trong từng lệnh. Kênh điều khiển, telemetry và byte riêng của GTK được loại khỏi thống kê. Các vạch trên pipe biểu diễn kênh, không có phép đo dung lượng hay mức đầy của kernel. Cairo phát lại sự kiện với tốc độ riêng. Số pipe được quản lý gồm pipe dữ liệu của phiên đang chạy và FIFO đang được Studio giữ.
