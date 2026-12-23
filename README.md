# Lò sấy nông sản – ESP32-S3 + màn hình ESP32 CYD 3.5"

Bộ điều khiển lò sấy nông sản dùng năng lượng mặt trời: ESP32-S3 đọc DHT22 và điều khiển PID hai bộ sưởi 12 V; màn hình cảm ứng ESP32 CYD 3.5" (ESP32-035) làm giao diện, nối với nhau bằng UART.

![Giao diện](docs/giao_dien.png)

*Ảnh chụp từ trình mô phỏng, dữ liệu minh họa.*

> **Nguyên mẫu học tập, không phải bộ điều khiển an toàn được chứng nhận.** Bắt buộc có cầu chì và rơ-le nhiệt / cầu chì nhiệt độc lập mắc nối tiếp với bộ sưởi.

## Tính năng
- Đổi nhiệt độ và thời gian sấy ngay trên widget; 7 chế độ theo loại nông sản, độ ẩm kết thúc khóa theo chế độ
- PID Tuning có đồ thị nhiệt độ 10 phút
- Thiết lập Wi-Fi trên màn hình, trang web điều khiển, mã QR để kết nối
- Tự tắt sưởi khi mất cảm biến, quá nhiệt hoặc treo chương trình
- LED trạng thái: xanh lá – sẵn sàng, vàng – đang sấy, đỏ – lỗi

## Cấu trúc
| Đường dẫn | Nội dung |
|---|---|
| `LoSay_Controller_S3/` | Sketch cho ESP32-S3 (không cần thư viện ngoài) |
| `LoSay_HMI_CYD35/` | Sketch cho màn hình CYD (cần `lvgl` 9.x và `LovyanGFX`) |
| `lv_conf.h` | Cấu hình LVGL, chép vào `Arduino/libraries/` ngang hàng thư mục `lvgl` |
| `test/` | Kiểm thử trên PC |
| `HUONG_DAN.md` | Đấu dây, cài đặt, sử dụng, xử lý sự cố |

Xem **[HUONG_DAN.md](HUONG_DAN.md)** trước khi đấu dây.

## Kiểm thử trên PC
```bash
cd test
g++ -std=c++17 -O2 -o core_test core_test.cpp && ./core_test
g++ -std=c++17 -O2 -o dht22_test dht22_test.cpp && ./dht22_test
```

## Lưu ý bảo mật
Trang web điều khiển không có đăng nhập. Hãy đổi mật khẩu Wi-Fi mặc định của lò (`AP_PASSWORD`) trước khi dùng thật.

## Thành phần bên thứ ba
Các file font được tạo từ Lexend (SIL OFL 1.1) và Font Awesome 5 Free (SIL OFL 1.1). `lv_conf.h` dựa trên mẫu của LVGL (MIT).
