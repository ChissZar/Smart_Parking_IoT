# Hệ Thống Quản Lý Bãi Đỗ Xe Thông Minh (IoT Smart Parking)

![IoT](https://img.shields.io/badge/IoT-ESP32-blue)
![Firebase](https://img.shields.io/badge/Firebase-Realtime%20Database-orange)
![Frontend](https://img.shields.io/badge/Frontend-HTML%2FCSS%2FJS-green)
![Status](https://img.shields.io/badge/Status-Completed-success)

Đây là dự án **Đồ án môn học IoT (Vạn vật kết nối) - INOT231780**, được phát triển nhằm mô phỏng và xây dựng một hệ thống quản lý bãi đỗ xe tự động, tích hợp giám sát an ninh và cảnh báo cháy nổ thời gian thực (Real-time).

---

## Thông Tin Học Phần
* **Trường:** Đại Học Công Nghệ Kỹ Thuật TP.HCM (HCMUTE)
* **Giảng viên hướng dẫn:** ThS. Nguyễn Thanh Nhã
* **Lớp học phần:** 252INOT231780_07
* **Nhóm sinh viên thực hiện:**
  1. Nguyễn Phước Minh Triết - 24110357
  2. Thái Nhựt Huy - MSSV: 24110227
  3. Dương Thành Đạt - MSSV: 24110191
  4. Ngô Duy Khang - 24110243
  5. Trần Vũ Anh Khoa - 24110257

---

## Tính Năng Nổi Bật

### Giao Diện Quản Trị Web (Dashboard)
* **Giám sát Real-time:** Theo dõi trạng thái từng ô đỗ xe (Trống/Có xe) với độ trễ tính bằng mili-giây.
* **Quản lý Luồng xe:** Giám sát độc lập trạng thái hoạt động của **Cổng Vào** và **Cổng Ra**.
* **Nhật ký Hoạt động (Live Log):** Ghi nhận tự động mọi sự kiện xe ra/vào, thu phí, và các cảnh báo hệ thống.
* **Thống kê & Báo cáo:** Hiển thị tổng số lượt xe, doanh thu, và trực quan hóa bằng **Biểu đồ cột 12 tháng** (sử dụng Chart.js).
* **Trích xuất dữ liệu:** Hỗ trợ xuất báo cáo doanh thu ra file **Excel (.xlsx)** gồm 2 Sheet chi tiết, và chụp ảnh Biểu đồ (PNG).
* **Trải nghiệm người dùng (UX):** Hệ thống thông báo nổi (Toast Notifications) kèm âm thanh khi có sự kiện thanh toán hoặc xe ra/vào.

### Phần Cứng & Cảm Biến (ESP32)
* **Kiến trúc Đa luồng (FreeRTOS):** Xử lý độc lập việc đọc cảm biến (Core 1) và đẩy dữ liệu lên Firebase (Core 0), đảm bảo hệ thống không bị nghẽn mạng.
* **An ninh PCCC:** Tích hợp cảm biến khói/lửa. Khi phát hiện sự cố, hệ thống tự động:
  * Kích hoạt còi báo động (tự ngắt sau 30 giây).
  * Chớp tắt toàn bộ đèn LED tại bãi xe.
  * Mở khẩn cấp tất cả Barie để xe thoát hiểm.
  * Gửi cảnh báo đỏ khẩn cấp lên màn hình Web.
* **Tự động hóa:** Cảm biến khoảng cách kết hợp nút nhấn (giả lập quẹt thẻ) để đóng/mở Servo Barie và thu phí tự động.

---

## Công Nghệ Sử Dụng

* **Phần cứng / Vi điều khiển:** C++, ESP32, FreeRTOS, Các module cảm biến (Ultrasonic, Servo, Gas/Smoke, LED).
* **Lưu trữ & Backend:** Firebase Realtime Database.
* **Giao diện Web Frontend:**
  * HTML5, CSS3, Vanilla JavaScript.
  * Thư viện `Chart.js` (Vẽ biểu đồ).
  * Thư viện `SheetJS / xlsx` (Xuất file Excel).

---

## Hướng Dẫn Cài Đặt (Setup)

## Hướng Dẫn Sử Dụng & Cài Đặt

### 1. Trải nghiệm Bản Web (Live Dashboard)
* **Truy cập trực tiếp:** Hệ thống đã được triển khai online, bạn có thể xem ngay tại: 👉 **https://smart-parking-iot-group-13.netlify.app/**
* **Chạy nội bộ (Local):** Nếu muốn test code offline, hãy tải dự án về và mở file `index.html` bằng trình duyệt web.
* *Lưu ý quan trọng:* Các trình duyệt hiện đại thường chặn âm thanh tự động. Hãy tương tác (click chuột một lần) vào trang web lúc đăng nhập để hệ thống loa thông báo (Tiếng Ting & Còi báo cháy PCCC) được cấp quyền hoạt động.

### 2. Triển khai Phần Cứng (ESP32)
* **Mô phỏng trực tuyến (Wokwi):** Code hiện tại đã được cấu hình sẵn mạng ảo `Wokwi-GUEST`. Bạn có thể sao chép mã nguồn và chạy trực tiếp trên nền tảng giả lập Wokwi mà không cần cấu hình lại mạng.
* **Triển khai trên mạch thực tế:**
  1. Sử dụng Arduino IDE hoặc VS Code (PlatformIO) để nạp file `main.cpp` vào vi điều khiển ESP32.
  2. Đảm bảo thay đổi thông tin mạng Wi-Fi thực tế (cục phát 4G hoặc Wi-Fi nhà bạn) tại các dòng cấu hình đầu file:
     ```cpp
     const char* AP_SSID      = "TÊN_WIFI_THỰC_TẾ_CỦA_BẠN";
     const char* AP_PASSWORD  = "MẬT_KHẨU_WIFI_THỰC_TẾ";
     ```
  3. *(Tùy chọn)* Nếu bạn muốn sử dụng Database riêng, hãy thay đổi `FIREBASE_URL` trong `main.cpp` và `firebaseConfig` trong `index.html`.

---

*Dự án được xây dựng với sự phối hợp giữa các thành viên trong nhóm và sự chỉ bảo của thầy. Cảm ơn Thầy đã tận tình hướng dẫn tụi em trong suốt quá trình thực hiện đồ án!*