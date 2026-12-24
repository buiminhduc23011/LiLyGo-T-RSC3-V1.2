# Đèn RGB trên LilyGO T-RSC3 V1.2

Khi cấp nguồn, đèn tự đổi hiệu ứng mỗi 8 giây. Một vòng kéo dài 48 giây.

- Nhấn rồi thả KEY để chuyển lần lượt qua cầu vồng, sóng biển, nhịp tim, ánh nến, cực quang, trắng ấm, tắt và tự động.
- Giữ KEY ít nhất 0,8 giây rồi thả để đổi độ sáng. Bốn mức là 12, 48, 110 và 200 trên thang 255.
- Khởi động lại để về chế độ tự động ở mức 48. Không cần kết nối mạng.

Chương trình dùng LED NeoPixel GPIO4 và nút KEY GPIO2 theo [sơ đồ chân của LilyGO](https://github.com/Xinyuan-LilyGO/T-RSC3/blob/main/example/Integration/utilities.h).

## Cập nhật chương trình

Bo đã được nạp [MicroPython ESP32_GENERIC_C3 v1.29.0](https://micropython.org/download/ESP32_GENERIC_C3/). Sau khi sửa main.py, chạy trong PowerShell ở thư mục dự án. Thay COM7 nếu Windows đổi cổng.

```powershell
python -m pip install mpremote esptool
python -m mpremote connect COM7 fs cp main.py :main.py + reset
```

## Khôi phục firmware cũ

Bản sao riêng của bo nằm tại `backups/original.bin` trên máy này và được loại khỏi Git. Giữ kín vì có thể chứa cấu hình cá nhân. SHA256 của bản sao là `991D394A174ABED5E563E4788202B432E7CDCEBF469908F9484913CAED370BE0`.

Chỉ chạy lệnh sau khi muốn ghi đè toàn bộ 4 MB flash bằng bản sao cũ trên đúng bo.

```powershell
python -m esptool --chip esp32c3 -p COM7 write-flash 0 backups/original.bin
```
