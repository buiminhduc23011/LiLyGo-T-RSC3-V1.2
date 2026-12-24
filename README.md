# DBI.Gateway

Gateway Wi-Fi cho LilyGO T-RSC3 V1.2, viết bằng C với ESP-IDF v5.5.2. Web server và giao diện tiếng Việt nằm trong flash. Không cần Internet, máy chủ ngoài hay ứng dụng điện thoại.

[Tổng quan](docs/dashboard.png) · [Giao diện điện thoại](docs/mobile.png) · [Thiết lập IP tĩnh](docs/network.png) · [Đối chiếu sản phẩm](docs/research.md)

Ảnh dùng dữ liệu mô phỏng. Trang tổng quan hiển thị thông số đang chạy. Tải CPU ước tính từ phần thời gian FreeRTOS không chạy tác vụ nhàn rỗi trong khoảng 3 giây gần nhất trên ESP32-C3 một lõi. Dấu gạch ngang xuất hiện khi chưa đủ mẫu. Xung nhịp hiển thị bằng MHz và RAM heap trống bằng KiB. Dữ liệu được đọc mỗi 3 giây, biểu đồ tính tốc độ từ chênh lệch bộ đếm trong 60 giây gần nhất. Nhật ký giữ tối đa 30 sự kiện trên tab hiện tại.

## Đọc PLC và truyền dữ liệu

Mở **Thanh ghi PLC** để thêm tối đa 16 thiết bị Modbus TCP qua Wi-Fi và RTU qua RS485, RS232 trong cùng một lượt quét. Từng thiết bị có Unit ID và bảng thanh ghi riêng. Toàn bộ cấu hình dùng tối đa 128 điểm đọc với tổng 2.048 thanh ghi, hỗ trợ 18 kiểu dữ liệu và nhập/xuất CSV. Mở **Truyền dữ liệu** để đặt cấu trúc JSON, MQTT, Socket.IO và OPC UA. MQTT chạy trên bo. Socket.IO và OPC UA cần dịch vụ Python trên PC. Đầu ra mặc định tắt. Xem [hướng dẫn, ví dụ và giới hạn](docs/plc.md).

## Thiết lập ban đầu

1. Cấp nguồn. Khi LED xanh dương sáng tối, kết nối Wi-Fi `DBI.Gateway` của bo này. Nếu điện thoại hiện thông báo không có Internet, chọn tiếp tục kết nối.
2. Mở [http://192.168.4.1/](http://192.168.4.1/) bằng trình duyệt. Đăng nhập bằng tài khoản `admin` và mật khẩu ở dòng admin trong [private/access.txt](private/access.txt). Phiên có hiệu lực tối đa một giờ và kết thúc khi bấm Đăng xuất hoặc khi bo khởi động lại. Sau 5 lần nhập sai liên tiếp, gateway tạm dừng đăng nhập 30 giây. Dòng WiFi trong cùng tệp là mật khẩu điểm phát. Script setup.py tạo hai mật khẩu khi chạy lần đầu và giữ chúng trên máy build.
3. Mở **Mạng Wi-Fi** và chọn **Quét mạng** hoặc điền SSID và mật khẩu của mạng 2,4 GHz dùng WPA2/WPA3 Personal. Chọn chế độ và thông số cho từng cổng rồi lưu. Bo khởi động lại. Nếu mất kết nối, vào lại điểm phát DBI.Gateway và tải lại trang.
4. Khi nhận IP qua DHCP, trang hiển thị địa chỉ mới. Trong 90 giây tiếp theo, ghi lại IP rồi chuyển điện thoại hoặc máy tính sang cùng mạng LAN và truy cập `http://<IP>/`. Điểm phát sẽ tắt. Có thể xem IP trong log USB hoặc danh sách DHCP của router theo tên RSC3-XXXXXX (6 ký tự cuối của địa chỉ MAC). Nếu PLC cần IP cố định, đặt DHCP reservation trên router hoặc chọn IP tĩnh trên gateway.
5. Nếu chưa có cấu hình, điểm phát hoạt động ngay. Khi đã lưu cấu hình, bo ưu tiên kết nối mạng và mở lại điểm phát sau 20 giây mất mạng. Bo tiếp tục thử kết nối. Giữ KEY 6 giây để quên Wi-Fi và trở về DHCP, vẫn giữ thông số cổng. Trên trang quản trị, chọn DHCP, xóa SSID và mật khẩu rồi lưu để quên mạng.

Đèn xanh dương nhịp chậm khi mở điểm phát, vàng khi tìm mạng, xanh lá khi đã có IP và tím khi có dữ liệu. Đèn đỏ báo đang giữ KEY. Khi đã có IP, màu xanh lá được ưu tiên trong thời gian chuyển mạng.

## Chọn chế độ mạng

| Chế độ | Địa chỉ dùng cho TCP và Modbus | Điểm phát DBI.Gateway |
| --- | --- | --- |
| Wi-Fi · DHCP | IP router cấp | Quản trị |
| Wi-Fi · IP tĩnh | IP đã nhập | Quản trị |
| Điểm phát độc lập | 192.168.4.1 | Quản trị và cả hai cổng đã bật, không cần router |

- **IP tĩnh** cần SSID, IP và mặt nạ mạng liên tục /1 đến /30. Chọn địa chỉ chưa sử dụng ngoài vùng cấp DHCP. Firmware kiểm tra cú pháp và subnet, không phát hiện trùng IP với máy khác. Dải mạng không được giao với 192.168.4.0/24 dành cho cứu hộ. Gateway nếu nhập phải cùng subnet và khác IP của bo. Có thể bỏ trống gateway và DNS khi chỉ giao tiếp trong subnet. Điền DNS chính trước DNS phụ.
- **AP + STA** giữ điểm phát quản trị luôn bật khi đã có IP LAN. Chế độ tự động dùng cơ chế 20/90 giây ở trên. Nếu IP tĩnh đúng cú pháp nhưng không truy cập được, dùng điểm phát ngay sau khi đổi cấu hình hoặc giữ KEY 6 giây.
- **Độc lập** dùng chính Wi-Fi của bo, không cấp Internet. Bo giữ SSID và mật khẩu mạng cũ nhưng không kết nối router. Khi quay lại IP tĩnh cần nhập lại thông số IP. Mọi máy truy cập được điểm phát có thể sử dụng cổng đã mở.
- Quét mạng trả tối đa 16 kết quả và có thể làm gián đoạn ngắn truy cập vô tuyến. Nếu Wi-Fi đang kết nối lại, thử quét sau hoặc nhập thủ công.

## Kết nối serial

| Kênh | Chân ESP32-C3 | TCP mặc định | Thiết lập ban đầu |
| --- | --- | --- | --- |
| RS232 | TX 0, RX 1 | 4001 | Tắt, 9600 8N1 |
| RS485 hai dây | TX 10, RX 3, RTS 5 | 4002 | Tắt, 9600 8N1 |

Đấu theo ký hiệu đầu nối trên bo. RS232 nối chéo TX và RX cùng GND. RS485 dùng A/B theo tài liệu thiết bị. Tránh để hai master đồng thời điều khiển một bus. Các số GPIO trong bảng là chân nội bộ nối đến bộ chuyển mức.

**TCP ↔ Serial** chuyển tiếp byte hai chiều không thêm ký tự xuống dòng. Phần mềm máy tính làm TCP client. Ranh giới gói TCP không bảo toàn ranh giới bản tin serial. Dữ liệu đến trước khi có client sẽ bị bỏ qua.

**Modbus TCP ↔ RTU** nhận yêu cầu TCP, giữ transaction ID, chuyển Unit ID thành địa chỉ RTU và kiểm tra CRC khi nhận phản hồi. Hỗ trợ ID 1–247 và các mã hàm 01, 02, 03, 04, 05, 06, 15, 16 (thập phân). Không hỗ trợ broadcast. Lỗi 0x0B báo không nhận được trả lời hợp lệ trong thời gian chờ 100–5000 ms (mặc định 1000 ms) cộng thời gian truyền khung dự kiến. Lọc Unit ID theo khoảng 1–247, trả 0x0A ngoài khoảng. Chỉ đọc cho qua FC01–04 và trả 0x01 với hàm khác. Các yêu cầu bị chặn không được gửi ra UART. Bộ đếm lỗi bao gồm yêu cầu bị chặn và phản hồi hết giờ. Với RS485, chọn đúng baud, parity, bit dừng của slave. Ví dụ nếu slave 1 cho phép đọc holding register đầu tiên, đặt cổng 502, dùng Modbus TCP client kết nối IP của bo, chọn Unit ID 1, FC03, offset 0, số lượng 1.

Cổng đã bật mở ở IP LAN hoặc IP điểm phát khi chọn độc lập. Mỗi cổng phục vụ một client tại một thời điểm, đóng phiên sau 10–3600 giây không có dữ liệu (mặc định 120). Hai cổng phải khác nhau và khác 80. Hỗ trợ 1200–115200 baud theo danh sách giao diện, 7 hoặc 8 bit dữ liệu (Modbus bắt buộc 8), parity N/E/O và 1 hoặc 2 bit dừng. Nút lưu khởi động lại cả hai cổng. Bộ đếm RX/TX tính byte phía serial, bao gồm CRC của RTU.

**Sao lưu** xuất bản nháp hai cổng thành JSON, không chứa SSID hay mật khẩu. Nhập tệp tối đa 8 KB sẽ kiểm tra rồi điền vào biểu mẫu. Sao chép từ cổng bên cạnh vẫn giữ số TCP riêng. Hoàn tác khôi phục toàn bộ bản nháp theo thiết bị. Lưu và khởi động lại áp dụng cả mạng lẫn hai cổng. Khi nâng cấp từ bản một nguồn, bo giữ cấu hình mạng và cổng nối tiếp. Cần tạo lại thiết bị, bảng điểm và cấu hình đầu ra PLC. Firmware cũ không đọc định dạng mới.

**Giới hạn bảo mật** — HTTP không mã hóa mật khẩu hay cookie phiên. TCP và Modbus không xác thực client, có thể chuyển lệnh ghi tới thiết bị. Chỉ bật trong mạng quản trị tin cậy, cô lập với mạng khách, giới hạn bằng firewall và không chuyển tiếp cổng ra Internet. Mật khẩu mạng nằm trong NVS chưa mã hóa. Bảo vệ bản sao flash, file build và thư mục private. Chưa triển khai TLS trên bo hoặc OTA. Tệp sao lưu chỉ gồm hai cổng, không gồm bảng PLC, mạng hay đích truyền. Chỉ đọc và lọc Unit ID không áp dụng cho TCP trong suốt.

## Build và nạp bằng ESP-IDF

Trên máy này, mở PowerShell tại thư mục dự án và chạy

```powershell
. .\activate.ps1
python setup.py
idf.py build
idf.py -p COM7 flash monitor
```

Dùng Ctrl+] thoát monitor. Nếu dùng lại sdkconfig từ bản cũ, bật FREERTOS_GENERATE_RUN_TIME_STATS, FREERTOS_RUN_TIME_STATS_USING_ESP_TIMER và FREERTOS_RUN_TIME_COUNTER_TYPE_U64 trong menuconfig như sdkconfig.defaults. Khi dùng máy khác, cài ESP-IDF v5.5.2 cho ESP32-C3 rồi vào terminal ESP-IDF và chạy `python setup.py`, `idf.py set-target esp32c3`, `idf.py build` và `idf.py -p COM7 flash monitor`. Đổi COM nếu cần. Script setup.py dùng lại private/access.txt nếu có. Mỗi bo mới nên có cặp mật khẩu riêng. Để đổi cặp mật khẩu, sửa các giá trị trong private/access.txt, chạy lại setup.py và nạp firmware mới. Flash thông thường giữ NVS.

Kiểm thử Modbus, PLC và cấu hình trên máy có GCC

```powershell
gcc -std=c99 -Wall -Wextra -Imain tests/scan_test.c -o "$env:TEMP\rscscan.exe"
& "$env:TEMP\rscscan.exe"
gcc -std=c99 -Wall -Wextra -Imain tests/points_test.c -o "$env:TEMP\rscpoints.exe"
& "$env:TEMP\rscpoints.exe"
gcc -std=c99 -Wall -Wextra -Imain tests/modbus_test.c main/modbus.c -o "$env:TEMP\rscmb.exe"
& "$env:TEMP\rscmb.exe"
gcc -std=c99 -Wall -Wextra -Imain tests/settings_test.c -o "$env:TEMP\rscsettings.exe"
& "$env:TEMP\rscsettings.exe"
```

Kiểm thử giao diện bằng Chrome với API mô phỏng, không chạm thiết bị

```powershell
npm install --prefix "$env:TEMP/rsc-ui" playwright-core
$env:NODE_PATH = "$env:TEMP/rsc-ui/node_modules"
node tests/ui.cjs
```

Firmware tự thử HTTP qua loopback lúc khởi động. Kiểm tra log USB để xác nhận trang đăng nhập hiển thị và API trạng thái trả về 401 khi chưa đăng nhập. Kiểm thử này không kiểm tra sóng vô tuyến hoặc thiết bị serial bên ngoài.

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
