# Chuẩn bị NetBSD 10.1 amd64

## Máy ảo

1. Tạo máy BSD 64-bit trên Oracle VirtualBox. Cấu hình gợi ý gồm 2 CPU, 4 GiB RAM, đĩa 20 GiB, VMSVGA và NAT. Chọn độ phân giải từ 1280 × 800. Nếu gặp lỗi hiển thị, thử tắt 3D.
2. Dùng ISO amd64 từ [NetBSD](https://www.netbsd.org/releases/formal-10/NetBSD-10.1.html), đối chiếu checksum của bản phát hành trước khi cài. Trong sysinst chọn cài đầy đủ gồm comp, các bộ xbase, xcomp, xfont, xserver và tạo tài khoản thường. Đảm bảo mạng, DNS và đồng hồ đúng.
3. Khởi động từ ổ đĩa máy ảo. Kiểm tra `uname -srm`, `cc --version` và `command -v make`. Nếu thiếu cc hoặc header hệ thống, bổ sung bộ comp tương ứng từ bộ cài.

## Gói nhị phân

Nếu sysinst đã thiết lập pkgin, kiểm tra `/usr/pkg/etc/pkgin/repositories.conf`. Đối chiếu kiến trúc amd64 và nhánh 10.x với [kho NetBSD](https://cdn.NetBSD.org/pub/pkgsrc/packages/NetBSD/amd64/). Xác nhận thư mục có pkg_summary và gói phù hợp. Kho lưu trữ có thể dùng chung một nhánh cho nhiều bản 10.x. Dùng cùng một nguồn cho pkg_add và pkgin.

Nếu cần bootstrap, đặt PKG_PATH thành URL thư mục All đã xác minh có dấu / cuối, rồi chạy `pkg_add pkgin` bằng quyền quản trị. Có thể dùng trình cấu hình gói trong sysinst. Kiểm tra thông báo cấu hình của từng gói. Các lệnh quản trị sau dành cho máy khách.

```sh
export PATH="/usr/pkg/sbin:/usr/pkg/bin:$PATH"
pkgin update
pkgin search gtk3
pkgin search pkgconf
pkgin install gtk3+ cairo pkgconf adwaita-icon-theme
```

Nếu nhánh dùng tên khác, chọn gói GTK phiên bản 3 và trình cung cấp lệnh pkg-config như kết quả tra cứu. Có thể cài thêm `pkgin install xfce4` và làm theo hướng dẫn của gói về dbus, phiên đăng nhập và dịch vụ. Một window manager X11 có terminal cũng đủ chạy Studio.

## X11 và build

Đăng nhập tài khoản thường, thêm /usr/pkg/bin và /usr/X11R7/bin vào PATH. Dùng phiên X11 đã cấu hình hoặc `startx`. Để dùng Xfce, kiểm tra `command -v startxfce4`, cấu hình phiên X của người dùng chạy `exec startxfce4` theo hướng dẫn của gói. Giữ lại tùy chỉnh .xinitrc hiện có. Xác minh từ terminal đồ họa bằng `echo "$DISPLAY"` và `xdpyinfo`.

Chép mã nguồn vào thư mục có quyền ghi và thực thi trong máy khách. Giải nén bằng tar nếu dùng gói nguồn. Chạy từ gốc dự án

```sh
sh scripts/setup_netbsd.sh
sh scripts/run_demo.sh
```

Script setup kiểm tra môi trường, biên dịch và chạy test trong phiên hiện có. Script không cài package. Có thể chạy từng lệnh theo README. Khi đổi hệ điều hành, dùng make clean trước khi build. Đối chiếu kết quả ở TEST_REPORT.md và thực hiện các bước fstat, ktrace trong DEMO_SCRIPT.md.
