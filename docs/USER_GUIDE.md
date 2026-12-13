# Hướng dẫn sử dụng

Mở Studio bằng `make run`. Thanh trên hiện OS thực tế qua uname. Bên trái là điều hướng, dưới cùng là số liệu phiên. Kéo đường phân cách trên Event Log để dành chỗ cho sơ đồ. Chuyển trang vẫn giữ phiên đang chạy.

| Màn hình | Cách thực hiện và kết quả cần quan sát |
| --- | --- |
| Overview | Xem các tiến trình do Studio quản lý, kênh dữ liệu, tổng số byte ghi, lượt hoàn tất, số lần đọc/ghi thành công và số sự kiện ERROR. Reset Statistics đặt lại bộ đếm tích lũy. Uptime tính từ khi mở ứng dụng. |
| One-way Pipe | Nhập trước khi Create. Write ghi thật và đóng đầu ghi. Read cho phép Child đọc đến EOF. Step by Step tiến thêm một giai đoạn mỗi lần. Chế độ này giới hạn 512 byte, chờ mỗi thao tác tối đa 120 giây. Run Automatically hỗ trợ đến 16.384 byte. |
| Two-way Pipe | Chọn Echo, Uppercase (ASCII), Reverse theo mã Unicode, Count bytes hoặc Add integers. Phép cộng cần đúng hai số nguyên có dấu 64 bit, cách nhau bởi khoảng trắng. Xem thời gian Response trong Inspector. |
| Multi-process | Chọn 2–8 worker và nhập dãy số cách nhau bởi khoảng trắng. Các đoạn được chia đều nhất có thể, phần rỗng có tổng 0. Kéo Inspector để xem đầu vào, tổng con và FD từng worker. |
| Named Pipe / FIFO | Nhập tên gồm chữ ASCII, số, dấu gạch ngang hoặc gạch dưới. Hai tên chat_A và chat_B dành cho chat. Create FIFO, mở Sender và Receiver theo thứ tự bất kỳ. Nhập tên, tin nhắn, bấm Send. Đóng hai đầu bằng Close FIFO rồi Delete. |
| Blocking I/O | Chọn Blocking hoặc Non-blocking và độ trễ 0–10 giây. Chọn 2 giây để quan sát tiến trình chờ. Xem các mốc tính từ lúc khởi chạy, kết quả đọc/ghi và lỗi ở phần kết quả. |
| Shell Pipeline | Hai mẫu ls nhận đường dẫn. Mẫu printf lọc chuỗi cố định trong ba dòng pipe, fork, pipe lab. Mẫu cat nhận các dòng phân cách bằng ký hiệu \n. Kết quả đến từ stdout cuối. |
| Error Laboratory | Chọn lỗi và Run Experiment. Quan sát kết quả, errno và hướng xử lý. Với deadlock, đợi watchdog khoảng 1,1 giây. |
| IPC Chat | Open both chats tạo hai tiến trình. Đổi tên ở đầu cửa sổ. Chờ Online, gửi bằng Enter hoặc Send. Giới hạn tên 63 byte, tin 8.192 byte UTF-8. Mở lại bên đã đóng bằng Open Chat A/B. |
| Process Monitor | Chọn dòng rồi Inspect Process hoặc Stop Selected. Stop All dừng các phiên được quản lý. Clear Finished loại lịch sử đã kết thúc của các phiên đã dừng. |
| Settings và About | Đặt tốc độ chuyển động từ 0,25 đến 3 lần. Thời gian thực thi do đồng hồ đơn điệu đo. About mô tả phạm vi dữ liệu. |

Stop hủy hoạt động hiện tại. Reset yêu cầu dừng và xóa kết quả của trang. FIFO thuộc phiên được giữ để có thể kết nối lại cho đến khi Delete hoặc thoát Studio.

## Đọc nhật ký

Activity ẩn DEBUG. All levels hiện cả descriptor, từng lần đọc và đóng. Lọc theo mức, PID hoặc chuỗi con có phân biệt hoa thường. Copy và Export TXT dùng danh sách đã lọc. Tối đa 2.000 sự kiện gần nhất được giữ trong bộ nhớ. Tin trong cửa sổ chat được giữ trong thời gian cửa sổ mở. Log chỉ chứa đoạn đầu tin dài.

## Chạy hai peer riêng

Sau khi Create FIFO, sao chép đường dẫn thực từ Inspector hoặc dòng trên sơ đồ vào biến FIFO_PATH của hai terminal mở tại gốc dự án. Giữ cửa sổ Studio đang chạy. Mỗi hướng chỉ có một đầu đọc và một đầu ghi.

```sh
./bin/ipc_fifo_peer Receiver "$FIFO_PATH" ""
./bin/ipc_fifo_peer Sender "" "$FIFO_PATH"
```

Chạy từng dòng ở một terminal. Những peer khởi chạy thủ công thuộc terminal tương ứng. Đóng chúng trước khi xóa FIFO trong Studio.
