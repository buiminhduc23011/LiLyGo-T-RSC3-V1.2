# Đối chiếu gateway serial cho T-RSC3 V1.2

Mục tiêu là giảm thao tác khi đặt bo vào mạng PLC, theo dõi từng bus và dùng lại cấu hình giữa các thiết bị. Đối chiếu dưới đây dựa trên hướng dẫn hãng, chưa đo hiệu năng các sản phẩm thương mại.

| Sản phẩm và tài liệu đã đọc | Điểm đáng dùng | Áp dụng trên DBI.Gateway |
| --- | --- | --- |
| [Digi Connect và ConnectPort TS](https://docs.digi.com/resources/documentation/digidocs/pdfs/90000565.pdf), trang 34–35, 78–83, 91–92 | Cấu hình IP, mạng không dây và DNS riêng | Tách thông số đang chạy khỏi biểu mẫu. Cho chọn DHCP hoặc IP tĩnh, DNS chính và phụ. Hiển thị MAC cho việc đặt DHCP reservation. |
| [Digi Connect và ConnectPort TS](https://docs.digi.com/resources/documentation/digidocs/pdfs/90000565.pdf), trang 61, 69, 95–102 | Theo dõi kết nối, sao lưu, cấu hình theo mục đích cổng | Hiện IP máy khách và lưu lượng theo cổng. Tệp JSON chỉ chứa hai cổng để tránh nhân bản IP, SSID hay mật khẩu sang bo khác. |
| [Lantronix UDS1100](https://www.lantronix.com/wp-content/uploads/pdf/UDS1100_UG.pdf), trang 31–36, 58 | Thông số khung UART và ngắt phiên khi không có dữ liệu | Mỗi cổng có thông số riêng. Giới hạn ngắt 10–3600 giây để một client bỏ quên không giữ cổng vô thời hạn. |
| [Lantronix XPort](https://www.lantronix.com/wp-content/uploads/pdf/XPort_UG.pdf), trang 28–32, 62 | Tách cấu hình đường truyền, kết nối và đóng gói | Chế độ TCP giữ luồng byte. Chỉ hiện tùy chọn RTU khi dùng Modbus, ép 8 bit và kiểm soát thời gian đợi theo tốc độ bus. |

## Lựa chọn cho phần cứng hiện tại

- Giữ ánh xạ chân từ [ví dụ của LilyGO](https://github.com/Xinyuan-LilyGO/T-RSC3/blob/main/example/Integration/utilities.h). Hai UART chạy độc lập. Mỗi cổng chỉ có một client để tránh trộn yêu cầu trên cùng bus.
- Dùng Wi-Fi ở ba tình huống. Có router thì nhận DHCP hoặc IP tĩnh. Không có router thì bật điểm phát độc lập. Khi cần đường quản trị song song thì chọn AP + STA. Firmware chưa hỗ trợ Ethernet có dây.
- Giữ nguyên cách chuyển dữ liệu TCP trong suốt, chưa thêm đóng gói theo ký tự, TCP client hay tự thử lại lệnh ghi. Lệnh Modbus có thể tác động đến thiết bị nên cần chọn rõ quyền và khoảng Unit ID.
- Không tải phông, thư viện hoặc biểu đồ qua Internet. SVG và biểu mẫu nằm trong flash, biểu đồ 60 giây và nhật ký phiên nằm trên trình duyệt.

## Kiểm tra khi lắp đặt

1. Kiểm tra IP được cấp, MAC và tín hiệu. Nếu chọn IP tĩnh, xác nhận địa chỉ còn trống trên mạng thực. Thử truy cập từ cùng subnet sau khi khởi động lại.
2. Trên mạng thử riêng, kiểm tra chế độ độc lập với một máy khách ở 192.168.4.1, sau đó chuyển lại DHCP. Kiểm tra AP tự động và AP luôn bật riêng biệt.
3. Với thiết bị thử hoặc mô phỏng RTU, xác nhận FC03 trong khoảng ID có phản hồi. Ở chế độ chỉ đọc, kiểm tra FC06 bị từ chối trước UART. Thử ID ngoài khoảng và trường hợp mất phản hồi.
4. So sánh bộ đếm byte, lỗi, IP máy khách, thời gian ngắt trên từng cổng. Kiểm tra xuất và nhập lại thông số sau khi đổi mạng.
