# Đọc PLC và gửi dữ liệu

[Thiết bị Modbus](modbus-registers.png) · [Truyền dữ liệu](http-output.png)

## Thiết lập trên bo

1. Vào **Thiết bị Modbus → Thêm thiết bị**. Đặt tên duy nhất, tối đa 16 ký tự gồm chữ không dấu, số, gạch dưới hoặc gạch ngang. Chọn kết nối và Unit ID từ 1 đến 247. Với TCP, nhập IPv4 và cổng, thường là 502. Với RTU, dùng nút chuyển cổng sang đọc RTU rồi kiểm tra baud, parity, bit dừng, khoảng Unit ID và thời gian chờ trong **Cổng nối tiếp**. Cổng ở chế độ này dành riêng cho việc đọc.
2. Chọn **Thêm điểm đọc** hoặc **Nhập CSV**. Tên trường duy nhất trong từng thiết bị, tối đa 24 ký tự ASCII gồm chữ, số, dấu chấm, gạch ngang hoặc gạch dưới. FC01 đọc coil, FC02 đọc discrete input, FC03 đọc holding register và FC04 đọc input register. Nhập **offset từ 0**, ví dụ 40001 thường là FC03 offset 0. Kiểm tra quy ước của từng PLC.
3. Thêm thiết bị tiếp theo hoặc chọn lại trong **Thiết bị đang chỉnh**. Mỗi thiết bị cần ít nhất một điểm. Hai thiết bị có thể dùng cùng Unit ID khi khác cổng serial hoặc khác địa chỉ IP và cổng TCP kết hợp. Trên RS485, dùng ID riêng cho mỗi slave. RS232 thường nối trực tiếp một thiết bị.
4. Chọn kiểu theo bảng dưới. Địa chỉ 32 bit dùng hai thanh ghi. Với 16 bit có AB và BA. Với 32 bit chọn ABCD, BADC, CDAB hoặc DCBA. FC01 và FC02 đọc một bit. Sau khi giải mã, bo nhân hệ số rồi cộng độ lệch. Ví dụ giá trị 253, hệ số 0.1 và độ lệch 0 cho kết quả xấp xỉ 25.3.
5. Bấm **Lưu** trong **Thiết bị Modbus** để áp dụng thiết bị, điểm đọc, chu kỳ và thời gian chờ TCP. Bo bắt đầu lượt đọc mới và giữ phiên đăng nhập. Mục **Đang chạy** hiển thị thông số bo trả về. Nếu chuyển một cổng sang chế độ đọc RTU lần đầu, cần lưu thay đổi cổng riêng.
6. Nếu cần gửi dữ liệu, mở **Truyền dữ liệu**. Chọn mã gateway, nhóm và cấu trúc JSON. Chọn **Lưu**. Nếu thay đổi mạng, cổng hoặc đầu ra, gateway có thể khởi động lại và yêu cầu đăng nhập lại.
7. Trong **Thiết bị Modbus**, chọn thiết bị để xem **Giá trị** và **Trạng thái** ngay trong bảng thanh ghi. Khi chỉ sửa điểm đọc, địa chỉ thiết bị hoặc chu kỳ, gateway áp dụng sau khi lưu và bắt đầu lượt quét mới. Dòng đã sửa hiện **Chưa lưu**, sau đó **Chờ đọc** đến khi có kết quả. **Lỗi đọc** nghĩa là lượt quét đã hoàn tất nhưng không có giá trị hợp lệ. Bản xem trước hiển thị mẫu mới nhất theo tên trường. Thay đổi mạng, cổng và đầu ra vẫn cần bấm **Lưu**. **Dừng đọc** dừng quét và gửi. Cổng dành riêng cho RTU vẫn giữ chế độ đã chọn.

## Ví dụ một lượt quét

| Thiết bị | Kết nối | Unit ID | Điểm đọc |
| --- | --- | --- | --- |
| bom1 | TCP 192.168.1.20 cổng 502 | 1 | temp FC03 offset 0, run FC01 offset 0 |
| dongho1 | RTU RS485 | 1 | temp FC04 offset 10 |
| dongho2 | RTU RS485 | 2 | temp FC04 offset 10 |
| can | RTU RS232 | 1 | weight FC03 offset 0 |

Bo quét tuần tự tối đa 16 thiết bị, tổng 128 điểm và 2.048 thanh ghi. Mỗi điểm bit tính một đơn vị. Các dòng liền nhau trong một thiết bị có cùng mã hàm và địa chỉ liên tục hoặc chồng nhau được gom thành khối tối đa 125 thanh ghi cho FC03/04. FC01/02 gom các bit liền nhau. Khi PLC báo lỗi 02 hoặc 03 cho một khối, bo thử lại từng điểm trong khối.

Chu kỳ chung từ 250 ms đến 1 giờ. Nếu lượt quét kéo dài hơn chu kỳ, lượt sau sẽ chậm. Chờ TCP từ 100 đến 5.000 ms. Khi mất Wi-Fi, bo vẫn quét RTU. Nếu không kết nối được một IP và cổng TCP, bo bỏ qua đích đó trong lượt hiện tại. Nếu một Unit ID bị ngắt giữa lượt, các điểm TCP còn lại của thiết bị đó trả null, bo tiếp tục với thiết bị khác.

## Kiểu dữ liệu và nhập hàng loạt

| Kiểu | Độ dài và cách đọc |
| --- | --- |
| UInt8, Int8 | Byte thấp của một thanh ghi sau khi áp dụng AB hoặc BA |
| UInt16, Int16, BCD16 | Một thanh ghi |
| UInt32, Int32, Float32, BCD32 | Hai thanh ghi |
| Float64 | Bốn thanh ghi, số thực IEEE 754 |
| UInt64, Int64 | Bốn thanh ghi, xuất chuỗi thập phân để giữ đủ chữ số |
| Bit | Cột Byte / bit là vị trí 0–15 từ bit thấp nhất của FC03/04 |
| String ASCII, String UTF-8 | 1–250 byte, dừng ở NUL |
| String UTF-16 | 2–250 byte chẵn, AB là big endian và BA là little endian, hỗ trợ cặp surrogate |
| S7 STRING | 1–248 byte nội dung cộng hai byte đầu là dung lượng và độ dài thực. Nội dung phải là UTF-8 hoặc ASCII. Đây là bố cục chuỗi trong vùng Modbus, không phải kết nối S7 trực tiếp. |
| HEX | 1–250 byte, xuất chuỗi hex in hoa, giữ cả byte 00 |

Chuỗi có độ dài lẻ vẫn đọc tròn lên theo thanh ghi. BCD sai chữ số, dữ liệu Unicode lỗi, NaN, vô cực và lỗi Modbus trả null. Chuỗi, HEX và số nguyên 64 bit giữ nguyên giá trị, không nhân hệ số hay cộng độ lệch.

**Thêm hàng loạt theo dòng cuối** dùng lại kiểu, mã hàm, thứ tự, độ dài và hệ số của dòng mẫu. Bỏ trống offset và bước để nối tiếp đúng kích thước kiểu. Chọn **Sắp theo địa chỉ** để gom khối hiệu quả. Theo dõi số yêu cầu thực tế của toàn bộ thiết bị cạnh tiêu đề **Bảng thanh ghi**.

**Xuất CSV** xuất bảng điểm của thiết bị đang chọn. **Nhập CSV** thay bảng điểm của riêng thiết bị đó sau khi kiểm tra. Dùng [mẫu CSV](registers.csv), dấu phẩy, dấu chấm thập phân, tối đa 32 KB. Cột order dùng 0 cho thứ tự gốc, 1 đảo byte, 2 đảo thứ tự thanh ghi, 3 đảo cả hai. Cột size dùng số byte cho chuỗi và HEX, vị trí bit cho Bit, 0 cho các kiểu còn lại. Sau khi nhập, bấm **Lưu** để áp dụng.

## Bản tin

Tên trường đầu ra ghép theo dạng `thiết_bị.tên_điểm`. Trường `device` là mã gateway. Ba dạng JSON cho cùng một mẫu, trong đó uptime_ms là thời gian tính từ lúc khởi động bo và cycle là số lượt quét. Giá trị lỗi là null.

```json
{"device":"PLC01","cycle":7,"uptime_ms":14000,"data":{"bom1.temp":25.3,"bom1.run":1}}
```

```json
{"data":{"bom1.temp":25.3,"bom1.run":1}}
```

```json
{"bom1.temp":25.3,"bom1.run":1}
```

## HTTP / Webhook và API đọc

Hai đầu ra này hoạt động độc lập trên bo và dùng cấu trúc JSON đã chọn. Mặc định cả hai tắt. Bấm **Lưu** để áp dụng riêng cấu hình HTTP/API và giữ phiên đăng nhập. Không cần chạy dịch vụ relay.

### Bo gửi dữ liệu đến máy chủ

1. Bật **Gửi HTTP**, chọn **POST**, **PUT** hoặc **PATCH** theo API đích. Nhập URL tối đa 256 ký tự. Không đặt mật khẩu hay khóa trong URL vì URL được hiển thị trên trang quản trị.
2. Chọn không xác thực, **Authorization · Bearer** hoặc **X-API-Key**. Chỉ nhập giá trị khóa, tối đa 256 ký tự ASCII không có khoảng trắng. Để trống để giữ khóa đã lưu cho cùng URL và cùng kiểu xác thực. Đổi URL hoặc kiểu xác thực cần nhập khóa mới. Chọn không xác thực rồi lưu để xóa khóa.
3. Đặt khoảng gửi tối thiểu từ 0 đến 3.600.000 ms. Đặt 0 để gửi sau mỗi lượt đọc. Nếu đặt 5.000 ms khi bo đọc mỗi 2.000 ms, bo gửi ở lượt đầu tiên đã cách lần gửi trước ít nhất 5 giây, thường là sau 6 giây. Thời gian chờ mạng từ 250 đến 30.000 ms.
4. Bấm **Lưu**. Bo gửi với `Content-Type: application/json`. Chỉ mã 2xx được tính là thành công. Bo không đi theo chuyển hướng và không gửi bù. Nếu máy chủ đang bận khi đến hạn gửi, mẫu đó bị bỏ qua. Các bộ đếm được đặt lại khi lưu cấu hình HTTP/API hoặc khởi động lại. Yêu cầu đã gửi có thể hoàn tất sau khi tắt.

Ưu tiên HTTPS cho máy chủ bên ngoài. Bo dùng kho chứng chỉ ESP-IDF và cần phân giải DNS, đồng bộ giờ từ `pool.ntp.org`. Nếu chưa đồng bộ, bo báo **Chờ NTP**. Không tắt kiểm tra chứng chỉ. Chỉ dùng HTTP trong mạng nội bộ tin cậy.

### Phần mềm khác đọc mẫu mới nhất

Chọn **Tạo khóa và bật API** hoặc tự nhập khóa riêng 16–64 ký tự ASCII không chứa khoảng trắng. Chép khóa trước khi bấm **Lưu**. Không dùng mật khẩu quản trị. Khóa đọc và khóa gửi là hai giá trị độc lập. Thay IP và khóa mẫu bên dưới bằng thông tin của bo.

```powershell
curl.exe -H "X-API-Key: YOUR_READ_KEY" http://192.168.11.54/api/data
```

- **200** trả mẫu JSON mới nhất, không kích hoạt lượt quét mới.
- **403** khi API tắt hoặc khóa sai hay bị thiếu.
- **503** khi dừng quét hoặc chưa có mẫu hoàn tất.

Tắt API rồi lưu để xóa khóa đọc. API chỉ dùng HTTP trong LAN. Giao diện quản trị cũng qua HTTP và khóa nằm trong NVS chưa mã hóa. Giới hạn truy cập vào mạng quản trị tin cậy. Không mở cổng 80 ra Internet.

## MQTT trực tiếp

Bật MQTT 3.1.1, nhập IP hoặc hostname broker, port, topic, tài khoản và mật khẩu nếu cần. Không dùng wildcard + hoặc #. Đổi broker, port hoặc user sẽ xóa mật khẩu cũ nếu không nhập lại. QoS 0 đếm lượt xếp hàng, QoS 1 đếm lần broker xác nhận. Retain cho phép broker lưu mẫu cuối. Dữ liệu thu lúc mất kết nối không lưu bù. Không có TLS trên đường MQTT.

## Socket.IO và OPC UA trên PC

1. Bật một hoặc cả hai đầu ra. Nhập URL gốc máy chủ Socket.IO và tên sự kiện nếu dùng Socket.IO. Với OPC UA, nhập cổng lắng nghe trên PC. Đặt khóa đọc riêng 16–64 ký tự chữ, số, gạch dưới, dấu chấm hoặc gạch ngang. Dùng khóa ngẫu nhiên, không dùng chung mật khẩu quản trị.
2. Cài Python trên PC cùng mạng. Trong PowerShell tại thư mục dự án, chạy các lệnh dưới đây. Thay IP bằng IP của bo rồi nhập khóa đọc khi được hỏi.

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r relay/requirements.txt
.\.venv\Scripts\python.exe relay/gateway_relay.py 192.168.11.54
```

3. Giữ tiến trình chạy. Dịch vụ lấy mẫu mới nhất tại /feed với header X-DBI-Feed. Khóa này không cấp quyền quản trị. Mặc định OPC UA chỉ lắng nghe tại 127.0.0.1. Để cho phép thiết bị khác trong LAN thử nghiệm kết nối, thêm tham số `--bind 192.168.11.47` với IP thật của PC. Giới hạn firewall cho các máy được phép đọc.
4. Kết nối OPC UA tới `opc.tcp://127.0.0.1:4840/dbi/` hoặc thay IP và cổng tương ứng. Duyệt Objects → PLC01. Namespace URI là `urn:dbi:gateway`, định danh chuỗi như `PLC01.bom1.temp`, kiểu Double với giá trị số và String với văn bản, HEX, Int64, UInt64, chỉ đọc. Dữ liệu lỗi có trạng thái BadNoCommunication. Socket.IO dùng namespace mặc định và phát sự kiện theo cấu hình. Không cần PC nếu chỉ dùng MQTT.

HTTP, MQTT và OPC UA ở đây dành cho LAN cô lập. OPC UA cho đọc ẩn danh. Khóa /feed, mật khẩu MQTT và Wi-Fi nằm trong NVS chưa mã hóa. Không đưa URL chứa tài khoản hoặc khóa bí mật vào trường Socket.IO. Relay đọc mẫu mới nhất nên có thể bỏ qua chu kỳ khi chậm, không phải hệ lưu trữ. Tắt cả hai đầu ra trung gian sẽ xóa khóa. Khi đổi khóa cần khởi động lại relay với khóa mới.

## Kiểm thử

Bản nhiều thiết bị được kiểm thử bằng mô phỏng TCP và RTU trong `tests/scan_test.c` và giao diện Chrome với API mô phỏng trong `tests/ui.cjs`. Đã thử trên ESP32-C3 với một PLC TCP và hai điểm đọc. POST, PUT và PATCH nhận HTTP 202 từ máy nhận trong LAN. GET trả 200 với khóa hợp lệ và 403 khi thiếu hoặc sai khóa. Chưa thử máy chủ HTTPS thực tế.

Ở bản một nguồn, đã thử bo ESP32-C3 đọc Modbus TCP mô phỏng với các giá trị 125, 12.5, 1, -2 và một exception. Broker MQTT QoS 1 và máy nhận Socket.IO đã nhận đúng mẫu. Máy khách OPC UA đọc được bốn số và trạng thái lỗi ở điểm còn lại. Đã thử thêm 128 chuỗi UTF-16 tiếng Việt, 32 byte mỗi điểm, đủ 2.048 thanh ghi trong 19 yêu cầu, và 18 kiểu trong một khối. Cả ba đầu ra khớp dữ liệu thử. Chưa thử đường RTU với PLC vật lý.

Chạy `.\.venv\Scripts\python.exe tests/relay_test.py` để thử Socket.IO và OPC UA trên loopback. Hai cổng thử là 15120 và 14840.
