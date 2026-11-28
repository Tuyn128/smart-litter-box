# 🐱 Smart Pet Litter Box (Hộp Cát Thông Minh IoT)

Hệ thống mô phỏng hộp cát tự động cho mèo dựa trên kiến trúc IoT, tích hợp cơ chế kiểm tra an toàn kép, giám sát trạng thái thời gian thực và điều khiển từ xa hai chiều qua **Home Assistant** và **Telegram Bot**.

## 🏗️ Kiến trúc hệ thống
Hệ thống hoạt động theo mô hình khép kín gồm 4 thành phần chính:
1. **Thiết bị mô phỏng (ESP32 trên Wokwi):** Đọc cảm biến, vận hành máy trạng thái (State Machine) và điều khiển động cơ Servo quay lồng dọn cát.
2. **Truyền thông (MQTT - HiveMQ Cloud):** Kết nối bảo mật (TLS cổng `8883`) truyền tải dữ liệu `telemetry`, `status`, `event` và nhận lệnh điều khiển.
3. **Xử lý & Lưu trữ (Node-RED & Home Assistant trên Docker):**
   - **Node-RED:** Kiểm tra điều kiện an toàn và ghi nhận lịch sử sự kiện (Event History).
   - **Home Assistant:** Hiển thị bảng điều khiển (Dashboard), quản lý thực thể (Entities) và chạy các quy trình tự động hóa (Automations).
4. **Tương tác người dùng (Telegram Bot - SmartLitterBot):** Gửi cảnh báo tức thời và nhận lệnh điều khiển từ xa (`Dọn cát`, `quay`, `dừng`).

## ✨ Tính năng nổi bật
- **Phát hiện mèo chính xác:** Kết hợp cảm biến chuyển động (PIR) và cảm biến cân nặng (HX711, ngưỡng `>= 1.0 kg`).
- **Cơ chế an toàn kép (Dual Safety Check):**
  - Tự động khóa lệnh dọn cát nếu phát hiện mèo đang ở trong hộp.
  - Lập tức dừng khẩn cấp (`EMERGENCY_STOP`) nếu mèo nhảy vào khi lồng đang quay; tự động trả lồng về góc `0°` sau 5 giây kể từ khi mèo rời đi.
- **Điều khiển & cảnh báo 2 chiều:** Nhận thông báo khi mèo vào hộp, khi dọn xong, hoặc khi có sự cố an toàn qua Telegram.

## 🧩 Thành phần mô phỏng (Wokwi)
| Linh kiện | Chân kết nối ESP32 | Chức năng |
| :--- | :--- | :--- |
| **PIR Motion Sensor** | `GPIO 27` | Phát hiện chuyển động của mèo |
| **Load Cell + HX711 (50kg)** | `DT: GPIO 32`, `SCK: GPIO 33` | Đo cân nặng xác nhận mèo trong hộp |
| **Servo Motor** | `GPIO 18` | Mô phỏng động cơ quay lồng đổ cát (`0° -> 180° -> 0°`) |
| **LCD 16x2 (I2C - 0x27)** | `SDA: GPIO 21`, `SCL: GPIO 22` | Hiển thị trạng thái máy và cân nặng tại chỗ |

## 📡 Thiết kế MQTT Topics
| Topic | Hướng | Payload mẫu | Mô tả |
| :--- | :--- | :--- | :--- |
| `petlitter/device01/telemetry` | ESP32 → Broker | `{"pir":0,"weight":1.67,"cat_detected":true,"motor":0,"servo_angle":0,"state":"CAT_DETECTED"}` | Dữ liệu cảm biến định kỳ (mỗi 2 giây) |
| `petlitter/device01/status` | ESP32 → Broker | `IDLE`, `WAITING`, `MOVING_TO_DUMP`, `EMERGENCY_STOP`... | Trạng thái hiện tại của máy |
| `petlitter/device01/event` | ESP32 → Broker | `CAT_ENTER`, `CLEAN_COMPLETE`, `EMERGENCY_STOP`... | Sự kiện tức thời |
| `petlitter/device01/cmd/clean` | Broker → ESP32 | `CLEAN` | Lệnh kích hoạt chu trình dọn cát |
| `petlitter/device01/cmd/stop` | Broker → ESP32 | `STOP` | Lệnh dừng khẩn cấp |

## 📁 Cấu trúc thư mục
```text
smart-litter-box/
├── esp32/                 # Mã nguồn ESP32 (.ino) và sơ đồ nối dây Wokwi (diagram.json)
├── config/                # Cấu hình Home Assistant (configuration.yaml, automations.yaml...)
├── docker-compose.yml     # File triển khai Home Assistant bằng Docker
└── .gitignore             # Loại trừ database, cache và file chứa thông tin nhạy cảm
