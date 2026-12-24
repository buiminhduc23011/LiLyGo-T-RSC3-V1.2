# DBI.Gateway

Gateway Wi-Fi cho LilyGO T-RSC3 V1.2, viết bằng C với ESP-IDF v5.5.2. Web server và giao diện tiếng Việt nằm trong flash. Không cần Internet, máy chủ ngoài hay ứng dụng điện thoại.

## Thiết lập ban đầu

1. Cấp nguồn. Khi LED xanh dương sáng tối, kết nối Wi-Fi `DBI.Gateway` của bo này. Nếu điện thoại hiện thông báo không có Internet, chọn tiếp tục kết nối.
2. Mở [http://192.168.4.1/](http://192.168.4.1/) bằng trình duyệt. Đăng nhập bằng tài khoản `admin` và mật khẩu ở dòng admin trong [private/access.txt](private/access.txt). Phiên có hiệu lực tối đa một giờ và kết thúc khi bấm Đăng xuất hoặc khi bo khởi động lại. Sau 5 lần nhập sai liên tiếp, gateway tạm dừng đăng nhập 30 giây. Dòng WiFi trong cùng tệp là mật khẩu điểm phát. Script setup.py tạo hai mật khẩu khi chạy lần đầu và giữ chúng trên máy build.
3. Điền SSID và mật khẩu của mạng 2,4 GHz dùng WPA2/WPA3 Personal. Chọn chế độ và thông số cho từng cổng rồi lưu. Bo khởi động lại. Nếu mất kết nối, vào lại điểm phát DBI.Gateway và tải lại trang.
4. Khi nhận IP qua DHCP, trang hiển thị địa chỉ mới. Trong 90 giây tiếp theo, ghi lại IP rồi chuyển điện thoại hoặc máy tính sang cùng mạng LAN và truy cập `http://<IP>/`. Điểm phát sẽ tắt. Có thể xem IP trong log USB hoặc danh sách DHCP của router theo tên RSC3-XXXXXX (6 ký tự cuối của địa chỉ MAC). Nên đặt DHCP reservation nếu phần mềm PLC cần IP cố định.
5. Nếu chưa có cấu hình, điểm phát hoạt động ngay. Khi đã lưu cấu hình, bo ưu tiên kết nối mạng và mở lại điểm phát sau 20 giây mất mạng. Bo tiếp tục thử kết nối. Giữ KEY 6 giây để quên Wi-Fi, vẫn giữ thông số cổng. Nếu đang ở trang quản trị, xóa SSID và mật khẩu rồi lưu cũng quên mạng.

Đèn xanh dương nhịp chậm khi mở điểm phát, vàng khi tìm mạng, xanh lá khi đã có IP và tím khi có dữ liệu. Đèn đỏ báo đang giữ KEY. Khi đã có IP, màu xanh lá được ưu tiên trong thời gian chuyển mạng.

## Kết nối serial

| Kênh | Chân ESP32-C3 | TCP mặc định | Thiết lập ban đầu |
| --- | --- | --- | --- |
| RS232 | TX 0, RX 1 | 4001 | Tắt, 9600 8N1 |
| RS485 hai dây | TX 10, RX 3, RTS 5 | 4002 | Tắt, 9600 8N1 |

Đấu theo ký hiệu đầu nối trên bo. RS232 nối chéo TX và RX cùng GND. RS485 dùng A/B theo tài liệu thiết bị. Tránh để hai master đồng thời điều khiển một bus. Các số GPIO trong bảng là chân nội bộ nối đến bộ chuyển mức.

**TCP ↔ Serial** chuyển tiếp byte hai chiều không thêm ký tự xuống dòng. Phần mềm máy tính làm TCP client. Ranh giới gói TCP không bảo toàn ranh giới bản tin serial. Dữ liệu đến trước khi có client sẽ bị bỏ qua.

**Modbus TCP ↔ RTU** nhận yêu cầu TCP, giữ transaction ID, chuyển Unit ID thành địa chỉ RTU và kiểm tra CRC khi nhận phản hồi. Hỗ trợ ID 1–247 và các mã hàm 01, 02, 03, 04, 05, 06, 15, 16 (thập phân). Không hỗ trợ broadcast. Lỗi 0x0B báo không nhận được trả lời hợp lệ trong khoảng 1 giây cộng thời gian truyền khung dự kiến. Với RS485, chọn đúng baud, parity, bit dừng của slave. Ví dụ nếu slave 1 cho phép đọc holding register đầu tiên, đặt cổng 502, dùng Modbus TCP client kết nối IP của bo, chọn Unit ID 1, FC03, offset 0, số lượng 1.

Cổng chỉ mở khi có IP LAN và đã bật chế độ. Mỗi cổng phục vụ một client tại một thời điểm, đóng phiên sau 120 giây không có dữ liệu. Hai cổng phải khác nhau và khác 80. Hỗ trợ 1200–115200 baud theo danh sách giao diện, 8 bit dữ liệu, parity N/E/O và 1 hoặc 2 bit dừng. Nút lưu khởi động lại cả hai cổng. Bộ đếm RX/TX tính byte phía serial, bao gồm CRC của RTU.

**Giới hạn bảo mật** — HTTP không mã hóa mật khẩu hay cookie phiên. TCP và Modbus không xác thực client, có thể chuyển lệnh ghi tới thiết bị. Chỉ bật trong mạng quản trị tin cậy, cô lập với mạng khách, giới hạn bằng firewall và không chuyển tiếp cổng ra Internet. Mật khẩu mạng nằm trong NVS chưa mã hóa. Bảo vệ bản sao flash, file build và thư mục private. Chưa triển khai TLS, OTA, MQTT hoặc cấu hình IP tĩnh.

## Build và nạp bằng ESP-IDF

Trên máy này, mở PowerShell tại thư mục dự án và chạy

```powershell
. .\activate.ps1
python setup.py
idf.py build
idf.py -p COM7 flash monitor
```

Dùng Ctrl+] thoát monitor. Khi dùng máy khác, cài ESP-IDF v5.5.2 cho ESP32-C3 rồi vào terminal ESP-IDF và chạy `python setup.py`, `idf.py set-target esp32c3`, `idf.py build` và `idf.py -p COM7 flash monitor`. Đổi COM nếu cần. Script setup.py dùng lại private/access.txt nếu có. Mỗi bo mới nên có cặp mật khẩu riêng. Để đổi cặp mật khẩu, sửa các giá trị trong private/access.txt, chạy lại setup.py và nạp firmware mới. Flash thông thường giữ NVS.

Kiểm thử xử lý Modbus trên máy có GCC

```powershell
gcc -std=c99 -Wall -Wextra -Imain tests/modbus_test.c main/modbus.c -o "$env:TEMP\rscmb.exe"
& "$env:TEMP\rscmb.exe"
```

Khi chưa có SSID, firmware tự thử HTTP qua loopback lúc khởi động. Kiểm tra log USB để xác nhận trang đăng nhập hiển thị và API trạng thái trả về 401 khi chưa đăng nhập. Kiểm thử này không kiểm tra sóng vô tuyến hoặc thiết bị serial bên ngoài.

## Khôi phục trên chính bo này

Bản gốc nằm ở `backups/original.bin`, còn ứng dụng đèn MicroPython ở `backups/led-micropython.bin`. Thư mục legacy giữ mã Python cũ. Các bản sao 4 MB không đưa vào Git. Muốn khôi phục, chạy lệnh dưới đây trong terminal ESP-IDF, thay tên tệp nếu cần. Lệnh ghi đè toàn bộ flash, bao gồm cấu hình gateway.

```powershell
python -m esptool --chip esp32c3 -p COM7 write_flash 0 backups/original.bin
```

## Tham khảo thiết kế

- [Moxa NPort W2150A/W2250A](https://www.moxa.com/en/products/industrial-edge-connectivity/serial-device-servers/wireless-device-servers/nport-w2150a-w2250a-series) về mô hình serial device server qua Wi-Fi và TCP Server.
- [Waveshare RS485 TO WIFI/ETH](https://www.waveshare.com/wiki/RS485_TO_WIFI/ETH) về AP, STA và AP+STA.
- [Waveshare RS485 TO ETH (B)](https://www.waveshare.com/wiki/RS485_TO_ETH_(B)) về cấu hình web, TCP trong suốt và chuyển Modbus TCP/RTU.
- [LilyGO T-RSC3](https://github.com/Xinyuan-LilyGO/T-RSC3/blob/main/example/Integration/utilities.h) về chân UART, KEY, LED và cực tính điều khiển RS485.
- [Espressif UART](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32c3/api-reference/peripherals/uart.html) về RTS trong chế độ RS485 half duplex.
