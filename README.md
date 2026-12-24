# DBI.Gateway

Gateway ESP32 viết bằng C với ESP-IDF v5.5.2. [hardware.yaml](hardware.yaml) mặc định cho LilyGO T-RSC3 V1.2. Xem [hướng dẫn đổi bo, thêm LAN và I/O](docs/hardware.md) để build cho ESP32, ESP32-C3 hoặc ESP32-S3. Web server và giao diện tiếng Việt nằm trong flash. Không cần Internet, máy chủ ngoài hay ứng dụng điện thoại.

Trang tổng quan hiển thị thông số đang chạy. Tải CPU ước tính từ phần thời gian FreeRTOS không chạy tác vụ nhàn rỗi trong khoảng 3 giây gần nhất trên các lõi CPU. Dấu gạch ngang xuất hiện khi chưa đủ mẫu. Xung nhịp hiển thị bằng MHz và RAM heap trống bằng KiB. Dữ liệu được đọc mỗi 3 giây, biểu đồ tính tốc độ từ chênh lệch bộ đếm trong 60 giây gần nhất. Nhật ký giữ tối đa 30 sự kiện trên tab hiện tại.

## Đọc PLC và truyền dữ liệu

Mở **Thiết bị** để quét tối đa 16 thiết bị trong cùng một lượt. Có thể kết hợp Modbus TCP/RTU, Siemens S7, Mitsubishi MC 3E, Omron FINS và các cấu hình Modbus cho Delta DVP, Inovance H3U, Xinje XC, Samkoon. Mỗi thiết bị có bảng điểm riêng. Toàn bộ cấu hình dùng tối đa 128 điểm đọc với tổng 2.048 thanh ghi, hỗ trợ 18 kiểu dữ liệu và nhập/xuất CSV. Mở **Truyền dữ liệu** để đặt cấu trúc JSON và bật từng đầu ra. Bo hỗ trợ HTTP/HTTPS webhook (POST, PUT, PATCH), API đọc nội bộ (GET) và MQTT. Socket.IO và OPC UA cần dịch vụ Python trên PC. Đầu ra mặc định tắt. Xem [hướng dẫn, ví dụ và giới hạn](docs/plc.md).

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

Cổng đã bật mở ở IP LAN hoặc IP điểm phát khi chọn độc lập. Mỗi cổng phục vụ một client tại một thời điểm, đóng phiên sau 10–3600 giây không có dữ liệu (mặc định 120). Hai cổng phải khác nhau và khác 80. Hỗ trợ 1200–115200 baud theo danh sách giao diện, 7 hoặc 8 bit dữ liệu (Modbus bắt buộc 8), parity N/E/O và 1 hoặc 2 bit dừng. Lưu thay đổi cổng sẽ khởi động lại bo. Sau khi chỉnh thiết bị, thanh ghi, chu kỳ hoặc thời gian chờ TCP trong **Thiết bị**, bấm **Lưu** để áp dụng. Bo quét ngay và hiển thị kết quả trong cùng bảng, giữ nguyên phiên đăng nhập. Bộ đếm RX/TX tính byte phía serial, bao gồm CRC của RTU.

**Sao lưu** xuất bản nháp hai cổng thành JSON, không chứa SSID hay mật khẩu. Nhập tệp tối đa 8 KB sẽ kiểm tra rồi điền vào biểu mẫu. Sao chép từ cổng bên cạnh vẫn giữ số TCP riêng. Hoàn tác khôi phục toàn bộ bản nháp theo thiết bị. Lưu và khởi động lại áp dụng cả mạng lẫn hai cổng. Khi nâng cấp từ bản một nguồn, bo giữ cấu hình mạng và cổng nối tiếp. Cần tạo lại thiết bị, bảng điểm và cấu hình đầu ra PLC. Firmware cũ không đọc định dạng mới.

**Giới hạn bảo mật** — HTTP không mã hóa mật khẩu hay cookie phiên. TCP và Modbus không xác thực client, có thể chuyển lệnh ghi tới thiết bị. Chỉ bật trong mạng quản trị tin cậy, cô lập với mạng khách, giới hạn bằng firewall và không chuyển tiếp cổng ra Internet. Mật khẩu mạng nằm trong NVS chưa mã hóa. Bảo vệ bản sao flash, file build và thư mục private. HTTPS chỉ dùng cho webhook gửi đi. Giao diện quản trị, API đọc và MQTT chưa có TLS. OTA yêu cầu đăng nhập và chỉ nên dùng trong mạng quản trị tin cậy. Tệp sao lưu chỉ gồm hai cổng, không gồm bảng PLC, mạng hay đích truyền. Chỉ đọc và lọc Unit ID không áp dụng cho TCP trong suốt.

## Cập nhật firmware qua web

Mục **Firmware** hiển thị phiên bản đang chạy, vùng ứng dụng A/B và giới hạn kích thước. **T-RSC3 V1.2** là phiên bản phần cứng. **FW** là phiên bản ứng dụng.

1. Lưu hoặc hoàn tác các thay đổi đang chỉnh. Đăng nhập, mở **Firmware** và kéo thả một file `DBI-Gateway-vX.Y.Z.bin` vào vùng tải lên. Trên điện thoại, bấm vào vùng này để chọn file. Thao tác chọn file bắt đầu cập nhật ngay.
2. Giữ nguồn ổn định và không đóng trang. Thanh tiến trình hiển thị số KiB và phần trăm tải lên, chờ bo xác minh, rồi chờ bo khởi động lại. Trong khi ghi, giao diện quản trị có thể tạm ngừng phản hồi. Kết nối TCP sẽ ngắt khi bo khởi động lại.
3. Trang báo thành công sau khi nhận đúng phiên bản mới từ bo. Đăng nhập lại. Nếu mất kết nối, kiểm tra mạng và IP của bo, rồi xem phiên bản đang chạy trước khi thử lại.

Chỉ dùng **file ứng dụng** từ nguồn tin cậy, đúng ID dự án và chip của bo (T-RSC3 dùng `rsc3_gateway`, ESP32-C3), phiên bản lớn hơn bản đang chạy. Không dùng ảnh sao lưu flash, file ghép, bootloader, bảng phân vùng hay `ota_data_initial.bin`. Bo kiểm tra tính toàn vẹn bằng ESP-IDF. File chưa có chữ ký xác thực nhà phát hành. Không chia sẻ file build và bản sao flash công khai vì chúng có thể chứa thông tin đăng nhập.

Đã thử nâng từ 1.0.0 lên 1.0.1, từ 1.0.1 lên 1.0.2 và từ 1.0.2 lên 1.2.0 qua web trên ESP32-C3. Bo từ chối file bị cắt ngắn. Chưa thử cắt nguồn hoặc chủ động gây lỗi khởi động để kiểm tra tự quay lại bản cũ.

### Tạo bản cập nhật

Đổi [version.txt](version.txt) sang số lớn hơn theo dạng `X.Y.Z` (mỗi phần từ 0 đến 65535, không thêm chữ v). Chạy `idf.py build` trong môi trường ESP-IDF đã kích hoạt. Lấy file `build/DBI-Gateway-vX.Y.Z.bin` đúng phiên bản vừa build. Đổi tên file thủ công không làm thay đổi phiên bản bên trong. Dùng cùng bộ thông tin đăng nhập của bo khi build. Nếu dùng máy khác, kiểm tra `main/secrets.h` trước khi tạo bản mới.

### Chuyển từ firmware một vùng

Bo đang chạy bản cũ chưa có mục Firmware cần nạp USB một lần theo hướng dẫn bên dưới. Sao lưu flash trước khi thay bảng phân vùng. Với sdkconfig cũ, chọn bảng phân vùng tùy chỉnh `partitions.csv` và bật `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`. Không xóa toàn bộ flash. Sơ đồ này dành cho T-RSC3 flash 4 MiB, giữ nguyên NVS tại `0x9000` và PHY tại `0xf000`. Hai vùng ứng dụng mỗi vùng 1.984 KiB, bắt đầu tại `0x10000` và `0x200000`. Vùng chọn bản khởi động bắt đầu tại `0x3f0000`.

OTA chỉ ghi vùng dự phòng, không đổi bootloader, bảng phân vùng hay NVS. Nếu kiểm tra file thất bại, bo giữ bản hiện tại. Khi khởi động bản mới, bo kiểm tra trang đăng nhập và quyền truy cập API trạng thái trước khi xác nhận bản mới. Nếu kiểm tra lỗi, bo yêu cầu quay lại bản hợp lệ trước đó. Cơ chế này không kiểm tra kết nối tới từng PLC.

## Tìm mã nguồn theo việc cần làm

| Công việc | Tệp hoặc thư mục |
| --- | --- |
| Chọn chip, gán GPIO, thêm cổng | [Cấu hình gốc](hardware.yaml), [mẫu bo](boards/), [hướng dẫn YAML](docs/hardware.md) |
| Khởi động, Wi-Fi, vòng lặp và đăng ký API | [main/gateway.c](main/gateway.c) |
| Kiểm tra dữ liệu cấu hình và đọc NVS cũ | [main/config/](main/config/) |
| Ethernet W5500, DI/DO, nút và LED | [main/hardware/](main/hardware/) |
| Cầu nối UART, Modbus RTU và CRC | [main/serial/](main/serial/) |
| Giao thức PLC, nhóm điểm, giải mã và MQTT | [main/plc/](main/plc/) |
| Đăng nhập, trạng thái, OTA và webhook | [main/http/](main/http/) |
| Giao diện quản trị | [HTML](main/web/index.html), [CSS](main/web/css/), [JavaScript](main/web/js/) |
| Chuyển tiếp Socket.IO và OPC UA trên máy tính | [relay/](relay/) |
| Khai báo bo, ghép giao diện và build | [setup.py](setup.py) |

**Sửa giao diện.** Chỉnh bố cục ở `main/web/index.html`, chức năng ở `main/web/js/` và kiểu hiển thị ở `main/web/css/`. Ví dụ, phần I/O dùng `js/hardware.js` và `css/io.css`. Khi thêm tệp mới, thêm dòng `<!-- include js/ten-tep.js -->` hoặc `<!-- include css/ten-tep.css -->` vào đúng khối trong mẫu HTML. Các tệp JS dùng chung phạm vi biến và chạy theo thứ tự khai báo. ESP-IDF dùng [setup.py](setup.py) để ghép trang. Sau khi build, mở `index.html` trong thư mục kết quả để xem mã đã ghép. Trang cần API của bo để hiển thị dữ liệu.

Xem [CSV mẫu](docs/examples/registers.csv) để nhập hàng loạt điểm đọc. Thư mục `build/` là đầu ra có thể tạo lại. Giữ các bản phát hành cần lưu lâu dài bên ngoài thư mục này trước khi chạy `idf.py fullclean`.

## Đổi bo hoặc thay sơ đồ chân

Bắt đầu với [HDSD cấu hình phần cứng bằng YAML](docs/hardware.md). Giữ [hardware.yaml](hardware.yaml) cho T-RSC3. Khi thiết kế bo khác, sao chép một mẫu [ESP32](boards/esp32.yaml) hoặc [ESP32-S3 có LAN và 8 DI/8 DO](boards/s3-lan.yaml) vào `boards/`, đổi `id`, `name`, `target` và khai báo chân theo sơ đồ điện. Chạy thử với mẫu S3 trong terminal ESP-IDF như sau.

```powershell
python setup.py --check boards/s3-lan.yaml
python setup.py --build boards/s3-lan.yaml
```

Lệnh đầu chỉ kiểm tra YAML. Lệnh sau tạo firmware trong `build/dbi_s3_lan8/` và chưa nạp vào thiết bị. **Các bo có thể có file OTA trùng tên.** Kiểm tra thư mục theo ID và mã chip trước khi nạp. Trang web nhận phần cứng từ firmware sau khi khởi động.

## Build và nạp T-RSC3 bằng ESP-IDF

Trên máy này, mở PowerShell tại thư mục dự án và chạy

```powershell
. .\activate.ps1
python setup.py
idf.py build
idf.py -p COM7 flash monitor
```

Dùng Ctrl+] thoát monitor. Nếu dùng sdkconfig cũ, bật CONFIG_MBEDTLS_HAVE_TIME_DATE và CONFIG_MBEDTLS_CERTIFICATE_BUNDLE để gửi HTTPS có kiểm tra chứng chỉ. Nếu dùng lại sdkconfig từ bản cũ, bật FREERTOS_GENERATE_RUN_TIME_STATS, FREERTOS_RUN_TIME_STATS_USING_ESP_TIMER và FREERTOS_RUN_TIME_COUNTER_TYPE_U64 trong menuconfig như sdkconfig.defaults. Khi dùng máy khác, cài ESP-IDF v5.5.2 cho ESP32-C3 rồi vào terminal ESP-IDF và chạy `python setup.py`, `idf.py set-target esp32c3`, `idf.py build` và `idf.py -p COM7 flash monitor`. Đổi COM nếu cần. Script setup.py dùng lại private/access.txt nếu có. Mỗi bo mới nên có cặp mật khẩu riêng. Để đổi cặp mật khẩu, sửa các giá trị trong private/access.txt, chạy lại setup.py và nạp firmware mới. Flash thông thường giữ NVS.

Firmware tự thử HTTP qua loopback lúc khởi động. Kiểm tra log USB để xác nhận trang đăng nhập hiển thị và API trạng thái trả về 401 khi chưa đăng nhập. Kiểm thử này không kiểm tra sóng vô tuyến hoặc thiết bị serial bên ngoài.

## Tham khảo thiết kế

- [Moxa NPort W2150A/W2250A](https://www.moxa.com/en/products/industrial-edge-connectivity/serial-device-servers/wireless-device-servers/nport-w2150a-w2250a-series) về mô hình serial device server qua Wi-Fi và TCP Server.
- [Waveshare RS485 TO WIFI/ETH](https://www.waveshare.com/wiki/RS485_TO_WIFI/ETH) về AP, STA và AP+STA.
- [Waveshare RS485 TO ETH (B)](https://www.waveshare.com/wiki/RS485_TO_ETH_(B)) về cấu hình web, TCP trong suốt và chuyển Modbus TCP/RTU.
- [LilyGO T-RSC3](https://github.com/Xinyuan-LilyGO/T-RSC3/blob/main/example/Integration/utilities.h) về chân UART, KEY, LED và cực tính điều khiển RS485.
- [Espressif UART](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32c3/api-reference/peripherals/uart.html) về RTS trong chế độ RS485 half duplex.
