# Lò sấy nông sản – ESP32-S3 (điều khiển) + ESP32 CYD 3.5" (màn hình)

Hai board, hai chương trình, nối với nhau bằng UART:

| Thư mục | Board | Nhiệm vụ |
|---|---|---|
| `LoSay_Controller_S3/` | ESP32-S3 | Đọc DHT22, PID 2 bộ sưởi, an toàn, Wi-Fi, Web Server |
| `LoSay_HMI_CYD35/` | ESP32 CYD 3.5" (in chữ **ESP32-035**, tương đương ESP32-3248S035R) | Giao diện cảm ứng LVGL 480×320 |
| `lv_conf.h` | – | Cấu hình LVGL, chép vào thư mục `libraries` của Arduino |

> **Đây là nguyên mẫu học tập, không phải bộ điều khiển an toàn được chứng nhận.**
> Bắt buộc có cầu chì và rơ-le nhiệt / cầu chì nhiệt độc lập mắc nối tiếp với bộ sưởi.

---

## 1. Đấu dây

### ESP32-S3 (theo sơ đồ đã cho)

| Chân ESP32-S3 | Nối tới | Ghi chú |
|---|---|---|
| GPIO21 | DHT22 – DATA | DHT22 cấp nguồn 3V3 và GND |
| GPIO18 | Module MOSFET **Sưởi 1** – TRIG/PWM | GND module nối GND ESP32-S3 |
| GPIO17 | Module MOSFET **Sưởi 2** – TRIG/PWM | GND module nối GND ESP32-S3 |
| GPIO15 (RX) | CYD GPIO22 (TX) | UART tới màn hình |
| GPIO16 (TX) | CYD GPIO35 (RX) | UART tới màn hình |
| GND | CYD GND | **Phải nối chung GND** |

- Hai chân UART GPIO15/16 do chương trình chọn (sơ đồ gốc chưa có). Đổi được ở `PIN_HMI_RX`, `PIN_HMI_TX`.
- Sơ đồ chưa có chân điều khiển quạt nên chương trình coi như **2 quạt nối thẳng 12 V**.
  Nếu thêm 1 module MOSFET cho quạt: đặt `PIN_FAN` = số GPIO; quạt sẽ chạy khi sấy và chạy thêm 2 phút sau khi tắt sưởi.
- Nên gắn điện trở 10 kΩ từ mỗi chân TRIG xuống GND để bộ sưởi chắc chắn tắt trong lúc ESP32-S3 đang khởi động.
- Mỗi bộ sưởi 100 W / 12 V kéo khoảng 8,3 A: dùng dây ≥ 1,5 mm², cầu chì 10–15 A cho từng nhánh.

### ESP32 CYD 3.5" – cổng **P3** (không phải P1)

| Chân P3 (chữ in trên mạch) | Màu dây nếu dùng cáp đang cắm ở P1 | Nối tới ESP32-S3 |
|---|---|---|
| GND | đen | GND |
| IO35 | xanh dương | GPIO16 (TX) |
| IO22 | vàng | GPIO15 (RX) |
| IO21 | **đỏ** | **để hở, không nối đi đâu** |

- **Cổng P1 (cạnh USB-C) là UART0, dùng chung với cổng USB** – chương trình không dùng cổng này.
- **Cẩn thận dây đỏ:** ở P1 nó là 5 V, nhưng khi cắm cáp sang P3 nó là chân IO21. Nối dây này vào 5 V sẽ làm hỏng ESP32.
- Màu dây có thể khác tùy cáp: luôn đối chiếu với chữ in cạnh cổng trước khi cấp điện.
- Hai board cùng mức 3,3 V nên nối thẳng, không cần chuyển mức. CYD cấp nguồn bằng USB-C.

---

## 2. Cài đặt Arduino IDE

Đã biên dịch: màn hình với **core esp32 3.3.12 và 4.0.0**, bộ điều khiển với **3.3.13 và 4.0.0**; LVGL 9.6.1, LovyanGFX 1.3.1.
(Core 2.x có nhánh mã riêng cho PWM nhưng chưa biên dịch thử.)

### Bộ điều khiển ESP32-S3
1. **Không cần cài thư viện nào.** (Từ bản 1.1, DHT22 đọc bằng `dht22.h` kèm theo.)
2. Mở `LoSay_Controller_S3/LoSay_Controller_S3.ino`, chọn board **ESP32S3 Dev Module**, nạp.

### Màn hình CYD 3.5"
1. Thư viện: **lvgl** (bản 9.x) và **LovyanGFX**.
2. Chép `lv_conf.h` vào `Documents/Arduino/libraries/` – nằm **ngang hàng** với thư mục `lvgl`, không nằm bên trong.
3. Mở `LoSay_HMI_CYD35/LoSay_HMI_CYD35.ino`, chọn board **ESP32 Dev Module**, nạp. Lần biên dịch đầu mất vài phút.
4. Để **Tools → Erase All Flash Before Sketch Upload** ở **Disabled**; nếu bật, mỗi lần nạp sẽ mất số liệu cân cảm ứng.
5. Mở `display_cfg.h` nếu cần chỉnh:
   - `TOUCH_CAPACITIVE` – `0` cho cảm ứng điện trở (board ESP32-035, mặc định), `1` cho cảm ứng điện dung GT911.
   - `SCREEN_ROTATION` – đổi `1` ↔ `3` nếu hình bị ngược.
   - `PANEL_INVERT`, `PANEL_RGB_ORDER` – đổi nếu màu bị đảo.
6. Lần bật đầu tiên, màn hình yêu cầu chạm vào dấu trắng ở 4 góc để cân cảm ứng. Cân lại bằng một trong hai cách:
   - **Menu → Hệ thống → Chỉnh cảm ứng**;
   - **giữ nút BOOT 2 giây khi đang chạy** (dùng khi cân sai đến mức không bấm được menu).

File `losay_proto.h` có ở cả hai thư mục và **phải giống hệt nhau**.

---

## 3. Sử dụng

### Màn hình chính
- Bấm vào thẻ **NHIỆT ĐỘ**, **THỜI GIAN** để mở bàn phím số và đổi thông số. Chỉ khi bấm **LƯU** giá trị mới được gửi sang ESP32-S3.
- **ĐỘ ẨM bị khóa chỉnh** (có hình ổ khóa): mức kết thúc tự lấy theo loại nông sản; khi đổi nhiệt độ hoặc thời gian thành "Tùy chỉnh", mức độ ẩm đang có được giữ nguyên. Mở khóa: đặt `LS_LOCK_HUMIDITY` = 0 trong `losay_proto.h` ở cả hai thư mục rồi nạp lại hai board.
- Vạch trắng trên vòng cung là giá trị đặt; vòng màu là giá trị đo.
- **LOẠI NÔNG SẢN** mở danh sách chế độ sấy lấy từ báo cáo dự án.
- **BẮT ĐẦU SẤY / DỪNG SẤY / XÓA LỖI** – một nút, đổi theo trạng thái.

| Thông số | Giới hạn |
|---|---|
| Nhiệt độ sấy | 25 – 75 °C |
| Độ ẩm kết thúc | khóa, theo loại nông sản |
| Thời gian sấy | 10 – 720 phút, bội số của 10 |
| Kp / Ki / Kd | 0 – 8 / 0 – 0,2 / 0 – 60 |

Khi đang sấy, thông số sấy bị khóa (phải DỪNG trước). Đổi hành vi này bằng `LOCK_PARAMS_WHILE_RUNNING` trong sketch ESP32-S3. Thông số PID luôn chỉnh được khi đang sấy để tuning.

### Đèn LED trên màn hình

| Màu | Ý nghĩa |
|---|---|
| Xanh lá | Hệ thống sẵn sàng (kể cả khi vừa sấy xong) |
| Vàng | Đang sấy |
| Đỏ | Lỗi cảm biến, quá nhiệt, hoặc mất kết nối với ESP32-S3 |

Trong 5 giây đầu sau khi bật, LED tắt trong lúc chờ ESP32-S3.

### Menu
- **Loại nông sản** – 7 chế độ theo bảng nhiệt độ trong báo cáo.
- **Wi-Fi** – quét mạng, chọn mạng, nhập mật khẩu bằng bàn phím ảo; "Quên" để chỉ dùng Wi-Fi riêng của lò.
- **PID Tuning** – chỉnh Kp, Ki, Kd bằng nút −/+ hoặc bấm vào số; giá trị chưa lưu hiện màu vàng; đồ thị PV/SV 10 phút gần nhất.
- **Mã QR Web** – mã 1 để điện thoại vào Wi-Fi của lò, mã 2 mở trang điều khiển. Khi lò đã vào Wi-Fi nhà, có nút chuyển sang địa chỉ trong mạng nhà.
- **Hệ thống** – trạng thái kết nối, xóa lỗi, chỉnh cảm ứng, khôi phục mặc định.

### Wi-Fi và Web
- Lò sấy luôn phát Wi-Fi riêng `LoSay-XXXX`, mật khẩu `12345678` (đổi ở `AP_PASSWORD`), địa chỉ `http://192.168.4.1`.
- Nếu đã cài Wi-Fi nhà: mở bằng địa chỉ IP hiện trên màn hình, hoặc `http://losay.local`.
- Trang web không có đăng nhập: ai vào được mạng Wi-Fi đó đều điều khiển được lò.

---

## 4. Thuật toán điều khiển

- DHT22 đọc mỗi 2 giây (giới hạn của cảm biến). PID tính ra công suất 0–100 %, xuất PWM 200 Hz cho **cả hai** bộ sưởi.
- Khâu I chỉ tích phân khi sai số ≤ 3 °C hoặc khi nhiệt độ gần như đứng yên, để giảm vọt lố lúc gia nhiệt.
- **Kết thúc sấy** khi một trong hai điều kiện xảy ra trước:
  1. hết thời gian cài đặt;
  2. nhiệt độ đã lên tới mức đặt (trong khoảng 2 °C), đã sấy ít nhất 10 phút, và độ ẩm buồng ≤ mức cài đặt liên tục 2 phút.
- **An toàn**
  - Sau khi cấp nguồn, bộ sưởi luôn tắt cho tới khi bấm BẮT ĐẦU.
  - DHT22 đọc lỗi 5 lần liên tiếp (~10 s) → tắt sưởi, báo LỖI CẢM BIẾN. Lần đọc có xung nhiễu bị loại bỏ.
  - Nhiệt độ ≥ 80 °C, hoặc vượt mức đặt 12 °C sau khi đã ổn định → tắt sưởi, báo QUÁ NHIỆT.
  - Bộ canh chạy bằng timer riêng: vòng điều khiển ngừng quá 10 s → tắt sưởi; quá 30 s → khởi động lại.
  - Nếu ESP32-S3 tự khởi động lại giữa mẻ, sưởi tắt và màn hình báo "Lò vừa tự khởi động lại!"; phải bấm BẮT ĐẦU lại.
  - Mất kết nối màn hình **không** làm dừng sấy (vẫn điều khiển được qua web).

### Cần hiệu chỉnh theo thực tế
- **Độ ẩm kết thúc là độ ẩm không khí trong buồng (DHT22), không phải độ ẩm của nông sản.** Con số 8–20 % trong báo cáo là độ ẩm sản phẩm; hai đại lượng này khác nhau, cần sấy thử và cân mẫu để tìm mức %RH tương ứng.
- Ở nhiệt độ sấy thấp (35–45 °C) và trời nồm, độ ẩm buồng có thể không bao giờ xuống tới 10 %; khi đó chu trình kết thúc theo thời gian.
- Giá trị độ ẩm và thời gian trong 7 chế độ là điểm khởi đầu, sửa trong bảng `LS_PRESETS` ở `losay_proto.h` (sửa ở cả hai thư mục).
- PID mặc định (Kp 6, Ki 0,03, Kd 20) được chọn bằng mô phỏng một tủ 105 lít giả định, chưa đo trên tủ thật.

---

## 5. Giao thức UART

115200 8N1, ASCII, mỗi khung một dòng: `$<nội dung>*<HH>\n`, `HH` = XOR các byte nội dung (hex).

| Chiều | Khung | Ý nghĩa |
|---|---|---|
| S3 → CYD | `S,state,fault,done,ok,t10,h10,sv10,hs,tmin,elapsed,pwm,preset,wifi,seq,lock` | Trạng thái, gửi mỗi 0,5 s |
| S3 → CYD | `P,kp,ki,kd` | PID hiện tại |
| S3 → CYD | `W,sta,ssidHex,ip,rssi,apSsidHex,apPassHex,apIp` | Thông tin Wi-Fi |
| S3 → CYD | `N,idx,count,rssi,enc,ssidHex` | Một mạng quét được |
| S3 → CYD | `A,lệnh,mã` | Phản hồi: 0 OK, 1 đang sấy, 2 ngoài giới hạn, 3 sai định dạng, 4 cảm biến, 5 lỗi |
| CYD → S3 | `G` | Xin lại `P` và `W` |
| CYD → S3 | `C,sv10,hs,tmin,preset` | Đặt thông số sấy |
| CYD → S3 | `K,kp,ki,kd` | Đặt PID |
| CYD → S3 | `R,1` / `R,0` / `R,2` | Chạy / dừng / xóa lỗi |
| CYD → S3 | `WS`, `WC,ssidHex,passHex`, `WX` | Quét / kết nối / quên Wi-Fi |
| CYD → S3 | `FR` | Khôi phục mặc định |

`t10`, `h10`, `sv10` là giá trị nhân 10. Ví dụ: `$S,1,0,0,1,584,326,600,18,480,5123,62,0,2,7,1*77`

---

## 6. Sửa giao diện

- Toàn bộ giao diện nằm trong `ui.cpp`; chữ, màu, vị trí đều ở đó.
- Font `font_vn_14/18/24.c` là Lexend có đủ dấu tiếng Việt và biểu tượng; `font_num_30/46.c` chỉ có chữ số; `font_icon_40.c` là biểu tượng menu.

---

## 7. Khi gặp sự cố

Mở Serial Monitor **115200** của từng board; chương trình tự in tình trạng.

| Hiện tượng | Nguyên nhân và cách xử lý |
|---|---|
| Màn hình hiện **CHƯA KẾT NỐI** | Chưa nhận được dữ liệu từ ESP32-S3: S3 chưa nạp/chưa có điện, cáp cắm nhầm P1, đảo dây TX/RX, hoặc thiếu GND chung |
| Serial màn hình: `byte la: 0` | Không có tín hiệu nào: kiểm tra dây S3 GPIO16 → CYD IO35 và GND |
| Serial màn hình: `byte la` khác 0, `khung loi` tăng | Có tín hiệu nhưng hỏng: GND lỏng, dây quá dài, hoặc đi sát dây sưởi |
| Có nhiệt độ nhưng bấm nút báo **S3 không phản hồi** | Dây chỉ thông một chiều: kiểm tra CYD IO22 → S3 GPIO15 |
| **LỖI CẢM BIẾN** | Serial của S3 ghi rõ lý do: không trả lời / mất tín hiệu giữa chừng / nhiễu |
| **Lò vừa tự khởi động lại!** | Serial của S3 ghi lý do. Nếu là `SUT AP NGUON`: nguồn 5 V của S3 sụt khi bộ sưởi đóng, cần nguồn riêng hoặc tụ lớn hơn |
| Màn hình đỏ **LVGL KHONG VE DUOC** | Chép lại `lv_conf.h`, kiểm tra thư viện `lvgl` là bản 9.x |
| Chạm lệch vị trí | Giữ nút BOOT 2 giây để cân lại |
| Dòng `gpio_pullup_en(85) ... input-only pad` lúc khởi động | Vô hại (do GPIO35 không có điện trở kéo lên trong chip) |

---

## 8. Thay đổi ở bản 1.2

- Khóa chỉnh độ ẩm kết thúc trên màn hình, trang web và ESP32-S3.
- LED RGB trên màn hình báo trạng thái hệ thống.

## 9. Thay đổi ở bản 1.1

**Màn hình**
- Sửa lỗi **màn hình đen sau khi cân cảm ứng**: bộ đệm vẽ của LVGL không được căn lề 4 byte nên bị LVGL từ chối mà không báo.
- Chạm sát mép trái/trên không còn bị mất.
- Chỉ vẽ lại phần thay đổi (trước đây màn hình Loại nông sản và Mã QR vẽ lại liên tục, làm thao tác bị ì).
- Thêm: tự kiểm tra khi khởi động, chẩn đoán UART, cân cảm ứng bằng nút BOOT, báo khi S3 không phản hồi, báo khi lò tự khởi động lại; tắt LED RGB trên mạch; sửa chữ bị cắt dấu nặng.

**Bộ điều khiển**
- Thay thư viện DHT của Adafruit bằng `dht22.h`: thư viện cũ có thể làm ESP32 khởi động lại giữa mẻ khi dây cảm biến chập chờn.
- In lý do khởi động lại; báo lỗi nếu không khởi tạo được PWM.

**Đã thử thế nào:** cả hai firmware chạy trên trình giả lập ESP32 / ESP32-S3 của Espressif, nối UART với nhau, đi qua mọi màn hình và các tình huống lỗi. **Chưa thử trên phần cứng thật:** DHT22 thật, bộ sưởi thật, sóng Wi-Fi thật và thông số PID trên tủ của bạn.
