# Checklist triển khai

- [x] Giai đoạn 1 — C11/POSIX, kiến trúc module, build core và test tự động.
- [x] Giai đoạn 2 — GTK, điều hướng, quản lý phiên và telemetry.
- [x] Giai đoạn 3 — Các phòng thí nghiệm IPC, Cairo, inspector và monitor.
- [x] Giai đoạn 4 — FIFO, giao thức chat và cửa sổ peer.
- [x] Giai đoạn 5 — Kiểm thử tích hợp Linux/X11, Stop, Reset, vòng đời tài nguyên.
- [x] Giai đoạn 6 — Mã nguồn và tài liệu chạy, kiểm thử, bảo vệ.
- [ ] Xác minh đầy đủ NetBSD 10.1 amd64 trong VirtualBox theo docs/NETBSD_SETUP.md. Chạy make clean, make check-env, make, make test và make run. Kiểm tra clipboard, xuất TXT và từng màn hình với font và icon của máy khách.
- [ ] Đối chiếu PID/FD và syscall bằng ps, fstat, ktrace và kdump. Bổ sung kết quả vào docs/TEST_REPORT.md trước khi nghiệm thu.
