# Đọc PLC và gửi dữ liệu

[Thanh ghi PLC](plc.png) · [Truyền dữ liệu](outputs.png)

## Thiết lập trên bo

1. Vào **Thanh ghi PLC**. Chọn một nguồn Modbus TCP hoặc RTU. Với TCP, điền IPv4 và cổng PLC, thường là 502. Với RTU, chọn đúng cổng trong **Cổng nối tiếp**, đặt chế độ **PLC · Đọc RTU**, baud, parity, bit dừng, khoảng Unit ID và thời gian chờ. Chế độ này chiếm riêng UART. Cổng còn lại vẫn dùng độc lập.
2. Chọn chu kỳ quét từ 250 ms đến 1 giờ. Bo đọc tối đa 128 điểm với tổng độ dài 2.048 thanh ghi. Các dòng liền nhau có cùng Unit ID, cùng mã hàm và dải địa chỉ liên tục hoặc chồng nhau được gom thành khối tối đa 125 thanh ghi cho FC03/04. FC01/02 gom các bit liền nhau. Mỗi điểm bit tính một đơn vị trong tổng độ dài. Khi PLC báo lỗi 02 hoặc 03 cho một khối, bo thử lại từng điểm trong khối. Nếu tổng thời gian phản hồi lớn hơn chu kỳ, lượt kế tiếp sẽ chậm. Khi TCP đứt giữa lượt, các điểm chưa đọc trong lượt đó cũng trả null. Thời gian chờ TCP 100–5000 ms cho mỗi phản hồi.
3. Thêm trường. Tên duy nhất tối đa 24 ký tự ASCII, gồm chữ, số, dấu chấm, gạch ngang hoặc gạch dưới. Unit ID từ 1 đến 247. FC01 đọc coil, FC02 đọc discrete input, FC03 đọc holding register và FC04 đọc input register. Nhập **offset từ 0**, ví dụ 40001 thường là FC03 offset 0. Kiểm tra quy ước của từng PLC.
4. Chọn kiểu theo bảng dưới. Địa chỉ 32 bit dùng hai thanh ghi. Với 16 bit có AB và BA. Với 32 bit chọn ABCD, BADC, CDAB hoặc DCBA. FC01 và FC02 đọc một bit. Sau khi giải mã, bo nhân hệ số rồi cộng độ lệch. Ví dụ giá trị 253, hệ số 0.1 và độ lệch 0 cho kết quả xấp xỉ 25.3.
5. Mở **Truyền dữ liệu**. Chọn mã thiết bị, nhóm và cấu trúc JSON. Lưu và khởi động lại. Xem dữ liệu ở cuối **Thanh ghi PLC** sau khi đăng nhập lại. Bản xem trước hiển thị mẫu mới nhất theo tên trường. Bản nháp chỉ có hiệu lực sau khi lưu. **Dừng đọc** ngừng gửi, cần đổi cổng dành riêng cho RTU về Tắt nếu có.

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

**Thêm hàng loạt theo dòng cuối** dùng lại kiểu, Unit ID, mã hàm, thứ tự, độ dài và hệ số của dòng mẫu. Bỏ trống offset và bước để nối tiếp đúng kích thước kiểu. Chọn **Sắp theo địa chỉ** để gom khối hiệu quả. Theo dõi số yêu cầu thực tế ở mục Dữ liệu đang chạy.

**Xuất CSV** xuất riêng bảng điểm. **Nhập CSV** thay bản nháp sau khi kiểm tra. Dùng [mẫu CSV](registers.csv), dấu phẩy, dấu chấm thập phân, tối đa 32 KB. Cột order dùng 0 cho thứ tự gốc, 1 đảo byte, 2 đảo thứ tự thanh ghi, 3 đảo cả hai. Cột size dùng số byte cho chuỗi và HEX, vị trí bit cho Bit, 0 cho các kiểu còn lại. Các thay đổi chỉ có hiệu lực sau khi lưu.

## Bản tin

Ba dạng JSON cho cùng một mẫu, trong đó uptime_ms là thời gian tính từ lúc khởi động bo và cycle là số lượt quét. Giá trị lỗi là null.

```json
{"device":"PLC01","cycle":7,"uptime_ms":14000,"data":{"temp":25.3,"run":1}}
```

```json
{"data":{"temp":25.3,"run":1}}
```

```json
{"temp":25.3,"run":1}
```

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
4. Kết nối OPC UA tới `opc.tcp://127.0.0.1:4840/dbi/` hoặc thay IP và cổng tương ứng. Duyệt Objects → PLC01. Namespace URI là `urn:dbi:gateway`, định danh chuỗi như `PLC01.temp`, kiểu Double với giá trị số và String với văn bản, HEX, Int64, UInt64, chỉ đọc. Dữ liệu lỗi có trạng thái BadNoCommunication. Socket.IO dùng namespace mặc định và phát sự kiện theo cấu hình. Không cần PC nếu chỉ dùng MQTT.

HTTP, MQTT và OPC UA ở đây dành cho LAN cô lập. OPC UA cho đọc ẩn danh. Khóa /feed, mật khẩu MQTT và Wi-Fi nằm trong NVS chưa mã hóa. Không đưa URL chứa tài khoản hoặc khóa bí mật vào trường Socket.IO. Relay đọc mẫu mới nhất nên có thể bỏ qua chu kỳ khi chậm, không phải hệ lưu trữ. Tắt cả hai đầu ra trung gian sẽ xóa khóa. Khi đổi khóa cần khởi động lại relay với khóa mới.

## Kiểm thử

Đã thử bo ESP32-C3 đọc Modbus TCP mô phỏng với các giá trị 125, 12.5, 1, -2 và một exception. Broker MQTT QoS 1 và máy nhận Socket.IO đã nhận đúng mẫu. Máy khách OPC UA đọc được bốn số và trạng thái lỗi ở điểm còn lại. Đã thử thêm 128 chuỗi UTF-16 tiếng Việt, 32 byte mỗi điểm, đủ 2.048 thanh ghi trong 19 yêu cầu, và 18 kiểu trong một khối. Cả ba đầu ra khớp dữ liệu thử. Chưa thử đường RTU với PLC vật lý.

Chạy `.\.venv\Scripts\python.exe tests/relay_test.py` để thử Socket.IO và OPC UA trên loopback. Hai cổng thử là 15120 và 14840.
