# Khai báo phần cứng DBI.Gateway

YAML được đọc khi build. Mỗi bo dùng chung mã nguồn C và HTML. Sau khi đăng nhập, web đọc thông tin phần cứng từ `/status`. Đổi dây, đổi chip hoặc thay số kênh cần build lại. Đặt tên kênh, bật hoặc khóa kênh, đảo tín hiệu DI và điều khiển DO thực hiện trực tiếp trong web.

| Cấu hình | Chip | Cổng nối tiếp | Ethernet | I/O |
| --- | --- | --- | --- | --- |
| [hardware.yaml](../hardware.yaml) | ESP32-C3 | RS232, RS485 | Không | Không |
| [boards/s3-lan.yaml](../boards/s3-lan.yaml) | ESP32-S3 | RS232, RS485 | W5500 SPI | 8 DI, 8 DO |
| [boards/esp32.yaml](../boards/esp32.yaml) | ESP32 | RS485 | Không | 2 DI, 2 DO |

Hai bo trong `boards/` là ví dụ cho thiết kế mới. Cần kiểm tra lại sơ đồ module, GPIO dùng cho flash, PSRAM, USB, chân chọn chế độ khởi động và mức điện với PCB thực tế. Phần mềm chỉ điều khiển GPIO logic. Dùng mạch phù hợp cho tín hiệu công nghiệp và tải, thiết kế mức tắt phần cứng trong thời gian reset. Không dùng phần mềm này làm liên động an toàn.

## 1. Chọn đúng quy trình

| Tình huống | Việc cần làm |
| --- | --- |
| Thay bằng bo cùng chip, cùng sơ đồ chân | Dùng lại YAML và ID. Nạp USB cho bo trắng. Kiểm tra lại thông tin đăng nhập, mạng, cổng, PLC và I/O trên bo thay thế. |
| Đổi chip, đổi chân, thêm LAN hoặc đổi số kênh | Tạo YAML riêng với ID mới, kiểm tra và build. Nạp lần đầu bằng USB. |
| Chỉ thay baud, parity, địa chỉ PLC, tên kênh hoặc đảo logic DI | Chỉnh trên web rồi lưu. Không cần build. |
| Cập nhật phần mềm cho bo đã triển khai | Giữ YAML và ID, tăng phiên bản trong `version.txt`, build và dùng OTA nếu bảng phân vùng tương thích. |

**Trước khi tháo bo cũ**, ghi lại model module, phiên bản PCB, ID, phiên bản firmware, mạng, cấu hình cổng và đích truyền. Trong **Sao lưu**, xuất JSON cổng nối tiếp. Trong **Thiết bị**, chọn lần lượt từng PLC, ghi thông số kết nối rồi xuất CSV điểm đọc. Ghi lại tên, trạng thái cho phép và đảo logic của các kênh I/O. JSON cổng không chứa PLC, I/O, Wi-Fi hoặc mật khẩu. CSV điểm đọc không chứa thông số kết nối.

## 2. Tạo YAML riêng

Chạy PowerShell ở thư mục gốc. Ví dụ sau tạo cấu hình cho bo mới `dbi_may01`. Nếu file đã tồn tại, mở để sửa tiếp.

```powershell
. .\activate.ps1
if (!(Test-Path -LiteralPath boards/may01.yaml)) {
    Copy-Item -LiteralPath boards/s3-lan.yaml -Destination boards/may01.yaml
}
```

Lấy số GPIO từ sơ đồ điện phía ESP32. Lưu YAML dạng UTF-8, dùng khoảng trắng để thụt dòng. Ví dụ dưới đây giữ RS485, bỏ RS232 và LAN, dùng hai DI và một DO. Có thể thay toàn bộ nội dung file vừa sao chép bằng mẫu này rồi sửa theo PCB.

```yaml
id: dbi_may01
name: "DBI Máy 01"
target: esp32s3
key: null
rgb: null
rs232: null
rs485:
  uart: 1
  tx: 40
  rx: 41
  de: 42
ethernet: null
inputs:
  - 1                              # DI1, mức cao là ON
  - {pin: 2, active_low: true}     # DI2, mức thấp là ON
outputs:
  - {pin: 15, active_low: true}    # DO1, mức cao là OFF
```

### Trường bắt buộc và giới hạn chân

| Trường | Quy tắc |
| --- | --- |
| `id` | 1–30 ký tự, bắt đầu bằng chữ thường, chỉ dùng `a-z`, `0-9` và `_`. Cũng là tên dự án trong ảnh OTA. Nếu hai bo cùng chip và ID, kiểm tra OTA không thể phân biệt hai sơ đồ chân. |
| `name` | Tên hiện trên web, 1–48 ký tự in được. Đặt trong dấu nháy nếu có ký tự đặc biệt. |
| `target` | Chọn đúng một giá trị từ bảng sau. Bảng phân vùng hiện dùng 4 MiB. |

| `target` | UART | GPIO mà `setup.py` chấp nhận |
| --- | --- | --- |
| `esp32c3` | 0, 1 | 0–10, 20, 21 |
| `esp32s3` | 0, 1, 2 | 0–18, 21, 38–48 |
| `esp32` | 0, 1, 2 | 0–5, 12–19, 21–23, 25–27, 32–33. GPIO 34, 35, 36, 39 chỉ dùng làm đầu vào. |

Đây là giới hạn của trình tạo trong dự án. Đối chiếu thêm datasheet module và PCB. Mỗi GPIO chỉ được khai báo một lần trên toàn bo. Hai cổng không dùng chung UART.

### Chọn phần cứng tùy chọn

| Khối | Cách khai báo | Kiểm tra trên bo |
| --- | --- | --- |
| `key` | Số GPIO của nút nhấn kéo xuống thấp. Bỏ trường hoặc dùng `null` nếu không có. | Giữ 6 giây sẽ đặt lại cấu hình mạng. |
| `rgb` | Số GPIO dữ liệu LED địa chỉ GRB hoặc `null`. | Kiểm tra đúng loại LED và thứ tự màu. |
| `rs232` | Ví dụ `{uart: 0, tx: 0, rx: 1}`. | TX và RX tính từ phía ESP32 tới bộ chuyển mức. |
| `rs485` | Cần `uart`, `tx`, `rx`. Khai báo `de` nếu dùng RTS để điều khiển hướng. Bỏ `de` khi bộ chuyển đổi tự đổi hướng. | So khớp DE với sơ đồ mạch, thử đọc một thanh ghi qua RTU. |
| `inputs`, `outputs` | Hai danh sách độc lập, mỗi danh sách 0–8 GPIO. Bỏ trường hoặc dùng `[]` nếu không có kênh. | Thứ tự phần tử quyết định số kênh. Đổi thứ tự hoặc cực tính thì kiểm tra lại cấu hình đã lưu. |
| `active_low` | Mặc định `false`. Dùng `true` nếu phần cứng kích mức thấp. Không đặt giá trị boolean trong dấu nháy. | DI có thể đảo thêm trên web. Cực tính DO cố định theo YAML. |

Mỗi loại serial hỗ trợ tối đa một cổng. Bỏ trường hoặc đặt `null` để web ẩn cổng và lựa chọn RTU tương ứng. Nếu cấu hình cũ dùng cổng đã bỏ, quét tự dừng. Đổi giao tiếp hoặc xóa thiết bị liên quan rồi lưu lại.

### Thêm LAN và nâng lên 8 DI/8 DO

Với mẫu Máy 01 bên trên, thay **ba khối** `ethernet`, `inputs`, `outputs` bằng đoạn dưới. Không dán thêm khóa trùng. Nếu đây là biến thể PCB mới, đặt ID riêng, ví dụ `dbi_may01_lan8`. Mẫu [s3-lan.yaml](../boards/s3-lan.yaml) có thêm RS232, KEY và LED.

```yaml
ethernet:
  driver: w5500
  sclk: 12
  mosi: 11
  miso: 13
  cs: 10
  reset: 14
inputs: [1, 2, 4, 5, 6, 7, 8, 9]
outputs: [{pin: 15, active_low: true}, 16, 17, 18, 21, 38, 39, 47]
```

Firmware hỗ trợ W5500 trên SPI2, 10 MHz, thăm dò mỗi 10 ms. Có thể bỏ `reset` nếu mạch tự reset. LAN nhận DHCP. IP tĩnh trên web chỉ áp dụng cho Wi-Fi. Tab **Mạng LAN / Wi-Fi** hiện hai IP riêng. Cầu nối TCP ưu tiên Ethernet, sau đó Wi-Fi và cuối cùng là IP điểm phát khi ở chế độ độc lập. Khi IP thay đổi, máy khách TCP cần kết nối lại.

## 3. Kiểm tra và build

Dùng terminal ESP-IDF 5.5.2 có Python và PyYAML. Nếu mở PowerShell mới, chạy lại `. .\activate.ps1`. Ví dụ này dùng file Máy 01 trước khi thêm LAN.

```powershell
python setup.py --check boards/may01.yaml
```

Khi thấy `OK: dbi_may01 (esp32s3)`, đối chiếu `BOARD_RS485_UART`, TX, RX, DE, `BOARD_INPUTS` và `BOARD_OUTPUTS` với PCB. Trong `BOARD_CHANNELS`, mỗi cặp là `{GPIO, active_low}`, DI đứng trước DO. Giá trị `-1` ở chân tùy chọn nghĩa là không dùng. Lệnh này chỉ kiểm tra cấu hình, không ghi file và không truy cập thiết bị.

Kiểm tra bộ thông tin đăng nhập dùng cho bo đích trước khi build. `python setup.py` tạo `main/secrets.h` từ `private/access.txt`, hoặc tạo thông tin mới nếu chưa có file. Không đưa mật khẩu vào YAML. Lưu riêng bộ thông tin của từng bo.

```powershell
python setup.py
python setup.py --build boards/may01.yaml
```

| Lệnh | Thư mục kết quả |
| --- | --- |
| `idf.py build` cho T-RSC3 mặc định | `build/` |
| `python setup.py --build boards/may01.yaml` | `build/dbi_may01/` |
| `python setup.py --build boards/s3-lan.yaml` | `build/dbi_s3_lan8/` |
| `python setup.py --build boards/esp32.yaml` | `build/dbi_esp32/` |

Script chọn chip theo YAML. Thư mục kết quả lấy từ `id`, không lấy từ tên file YAML. Không sửa trực tiếp `board_config.h` vì trình build sinh lại file này. Chỉ dùng ảnh sau khi build thành công.

## 4. Nạp firmware và nghiệm thu

**Bo trắng hoặc đổi chip/ID.** Kết nối USB, chạy `python -m serial.tools.list_ports`, đối chiếu COM của bo. Từ thư mục gốc, dùng đúng lệnh `python -m esptool` có đủ đường dẫn được in ở cuối lần build của bo đó. Thay `PORT` bằng cổng thực tế. Lệnh này gồm bootloader, bảng phân vùng, ứng dụng và dữ liệu OTA. Không sao chép địa chỉ nạp từ chip khác. Với bo đã có dữ liệu, sao lưu trước khi thay phân vùng.

**Nâng cấp OTA.** Giữ chip và ID, tăng `version.txt` rồi build lại. Vào **Firmware**, chọn `DBI-Gateway-vX.Y.Z.bin` trong đúng thư mục theo bảng trên. Tên file OTA có thể giống nhau giữa các bo. Chọn file sẽ bắt đầu cập nhật ngay. Xem [hướng dẫn OTA](../README.md) để kiểm tra sau nâng cấp.

- [ ] Đăng nhập, kiểm tra tên bo, chip, phiên bản firmware và các cổng hiện trên web.
- [ ] Khôi phục cấu hình cần thiết, kiểm tra UART, baud, parity và một điểm đọc PLC có giá trị đã biết.
- [ ] Với W5500, kiểm tra DHCP, rút/cắm cáp, kiểm tra IP và kết nối lại TCP.
- [ ] Trước khi nối tải, kiểm tra cực tính từng DI/DO, mức tắt khi cấp nguồn và sau khi reset.
- [ ] Ghi lại YAML, ID, phiên bản PCB, phiên bản firmware và kết quả thử của bo đã bàn giao.

## 5. Vận hành I/O

1. Vào **Ngõ vào / ra**. Tab chỉ xuất hiện khi YAML có ít nhất một kênh. Giao diện cập nhật khoảng mỗi giây khi mở tab, không dùng để đếm xung nhanh.
2. Đặt tên duy nhất tối đa 24 ký tự ASCII gồm chữ, số, dấu chấm, gạch dưới hoặc gạch ngang. DI mặc định bật, có thể đảo logic sau khi áp dụng cực tính trong YAML. DO mặc định khóa. Chọn **Lưu I/O** để ghi cấu hình riêng vào NVS. Bản sao lưu hai cổng serial không chứa I/O.
3. Sau khi mở khóa DO, dùng **Bật** hoặc **Tắt** cho từng kênh. Bật cần xác nhận. Khóa DO và lưu sẽ tắt ngõ đó. Khi khởi động firmware, DO luôn được đặt về tắt. Mất mạng hoặc đóng web không tự tắt DO. Trạng thái DO thể hiện lệnh điều khiển, không có phản hồi cơ khí từ tải.
4. API quản trị `/status` trả `hardware.channels`, `hardware.serial`, `wifiIp`, `ethernetIp`. Lệnh `POST /io` yêu cầu phiên đăng nhập, header `X-RSC3: 1` và phiên bản `hardware.revision` hiện tại. I/O cục bộ chưa ghép vào bản tin PLC gửi MQTT hoặc HTTP.

## 6. Khi cần bổ sung phần cứng ngoài khả năng của YAML

Đổi GPIO hoặc bỏ một cổng đã hỗ trợ chỉ cần sửa YAML. Nếu cần thêm một loại chip Ethernet hay IC mở rộng I/O, hãy cập nhật các phần sau cùng nhau.

1. [setup.py](../setup.py) kiểm tra trường YAML và sinh hằng số phần cứng.
2. [main/hardware/](../main/hardware/) khởi tạo phần cứng và trả thông tin cho web qua `hardware_status()`. [main/http/status.c](../main/http/status.c) tạo phản hồi `/status`.
3. [main/web/js/hardware.js](../main/web/js/hardware.js) quyết định hiển thị cổng và kênh.
4. Nếu thêm tệp C, khai báo trong [main/CMakeLists.txt](../main/CMakeLists.txt). Bổ sung YAML mẫu và ghi rõ trạng thái đã build hay đã thử trên bo thật.

## 7. Xử lý lỗi thường gặp

| Dấu hiệu | Cách xử lý |
| --- | --- |
| `Duplicate YAML key`, `Expected mapping` | Xóa khối lặp, sửa tên trường và kiểm tra khoảng trắng thụt dòng. |
| `GPIO … used by …` | Đối chiếu cả hai chức năng được liệt kê. Chọn chân khác đúng với dây thực tế. |
| `unavailable GPIO`, `Invalid or duplicate UART` | Kiểm tra `target`, danh sách chân và số UART ở mục 2. |
| Thiếu `yaml` | Dùng Python trong môi trường ESP-IDF. Nếu vẫn thiếu, chạy `python -m pip install PyYAML`. |
| Thiếu trình biên dịch Xtensa | Trong PowerShell đã kích hoạt IDF, chạy `python "$env:IDF_PATH/tools/idf_tools.py" install xtensa-esp-elf`. |
| OTA từ chối file | So sánh ID, chip, phiên bản và thư mục chứa ảnh. Đổi tên file không đổi thông tin bên trong. |
| Không thấy I/O hoặc LAN | Kiểm tra danh sách kênh, `ethernet`, tên bo và phiên bản đang chạy. Sửa YAML trên máy tính chưa thay đổi firmware trên bo. |
