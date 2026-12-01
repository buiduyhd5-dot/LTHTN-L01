# ĐỒ ÁN: HỆ THỐNG ĐIỂM DANH SINH VIÊN BẰNG THẺ RFID
**Sử dụng vi điều khiển STM32F411 (Black Pill) và Microsoft Excel**

---

## 1. Giới thiệu đề tài

Đây là đồ án xây dựng thiết bị điểm danh sinh viên tự động bằng thẻ từ RFID. Thiết bị sử dụng vi điều khiển **STM32F411 Black Pill** kết hợp với hệ điều hành **FreeRTOS** để xử lý mượt mà nhiều công việc cùng lúc (quét thẻ, cập nhật đồng hồ thời gian thực, hiển thị màn hình OLED và gửi dữ liệu lên máy tính).

### Các tính năng chính của hệ thống:
* **Gửi dữ liệu thẳng vào Excel:** Mạch cắm trực tiếp vào máy tính qua cáp sạc điện thoại Type-C và truyền dữ liệu điểm danh vào Excel (bằng tính năng Data Streamer có sẵn của Excel), không cần cài thêm phần mềm ngoài hay chạy lệnh phức tạp.
* **Điểm danh khi có máy tính (Online):** Quẹt thẻ là giờ điểm danh, mã thẻ và trạng thái Vào/Ra sẽ nhảy ngay vào bảng tính Excel theo thời gian thực.
* **Điểm danh di động khi không có máy tính (Offline):** Khi mang mạch đi điểm danh ngoài hành lang hoặc lớp học không có máy tính (chỉ cần cắm sạc dự phòng), dữ liệu sẽ tự động lưu vào chip nhớ EEPROM trên mạch (lưu tối đa 200 lượt, rút nguồn cũng không bị mất). Khi mang về cắm lại vào máy tính và mở Excel, máy sẽ tự động gửi bù toàn bộ danh sách điểm danh trước đó lên Excel.
* **Đăng ký và quản lý thẻ:** Có thể bấm nút để đăng ký thêm thẻ mới trực tiếp, hoặc bấm nút để xóa sạch các thẻ đã lưu trong bộ nhớ khi bắt đầu môn học mới.
* **Màn hình hiển thị & Còi báo:** OLED hiển thị đồng hồ giờ/phút/giây, ngày tháng, chế độ làm việc và báo kết quả quẹt thẻ kèm tiếng còi bíp rõ ràng. Màn hình tự động chuyển sang chế độ chờ tiết kiệm điện sau 60 giây không có người dùng.

---

## 2. Danh sách linh kiện sử dụng trong mạch

1. **Mạch vi điều khiển STM32F411CEU6 (Black Pill):** Bộ xử lý trung tâm điều khiển toàn bộ hệ thống.
2. **Đầu đọc thẻ RFID RC522 (13.56MHz):** Dùng để quét thẻ sinh viên.
3. **Màn hình OLED 0.96 inch (giao tiếp I2C):** Hiển thị đồng hồ, ngày tháng, chế độ và thông tin quẹt thẻ.
4. **Module đồng hồ thời gian thực DS3231:** Chạy giờ giấc chuẩn xác ngay cả khi tắt nguồn (nhờ có viên pin tròn nuôi giờ). Trên module này có sẵn chip nhớ **AT24C32 (EEPROM)** dùng để lưu dữ liệu điểm danh khi mất kết nối máy tính.
5. **Còi chip Buzzer (3.3V):** Kêu bíp báo hiệu khi quẹt thẻ thành công, thẻ chưa đăng ký, bấm nút hoặc khi xóa thẻ.
6. **2 Nút bấm ngoài + 1 Nút KEY trên mạch:** Dùng để chuyển chế độ và thao tác nhanh.
7. **Tụ lọc nguồn (100uF hoặc 470uF / 16V):** Lắp ở chân nguồn 3.3V để lọc nguồn ổn định, giúp mạch không bị sụt áp khi còi kêu hoặc khi quẹt thẻ.

---

## 3. Bảng sơ đồ nối dây phần cứng

Các linh kiện được nối vào board STM32 Black Pill chi tiết như sau:

| Linh kiện | Chân linh kiện | Nối vào chân STM32 | Chức năng / Ghi chú |
| :--- | :--- | :--- | :--- |
| **Đầu đọc RFID RC522** | 3.3V | **3.3V** | Cấp nguồn 3.3V (Không cắm vào 5V) |
| | GND | **GND** | Nối đất (Mass chung) |
| | RST | **PB0** | Chân Reset đầu đọc thẻ |
| | MISO | **PA6** | Chân truyền tín hiệu SPI |
| | MOSI | **PA7** | Chân truyền tín hiệu SPI |
| | SCK | **PA5** | Chân xung nhịp SPI |
| | SDA (CS) | **PA4** | Chân chọn chip SPI |
| **Màn hình OLED 0.96"** | GND | **GND** | Chân âm nguồn (loại chân: GND - VCC - SCL - SDA) |
| | VCC | **3.3V** | Cấp nguồn 3.3V |
| | SCL | **PB6** | Chân xung I2C |
| | SDA | **PB7** | Chân dữ liệu I2C |
| **Module RTC DS3231** | GND | **GND** | Chân âm nguồn |
| (Kèm chip nhớ EEPROM)| VCC | **3.3V** | Cấp nguồn 3.3V |
| | SCL | **PB6** | Nối chung đường I2C với chân SCL của OLED |
| | SDA | **PB7** | Nối chung đường I2C với chân SDA của OLED |
| **Còi Buzzer (3.3V)** | Chân (+) | **PA1** | Kích còi kêu |
| | Chân (-) | **GND** | Nối đất |
| **Nút bấm 1 (SW1)** | 1 chân vào **PB1**, 1 chân vào **GND** | **PB1** | Chuyển đổi chế độ: **VÀO** hoặc **RA** |
| **Nút bấm 2 (SW2)** | 1 chân vào **PB10**, 1 chân vào **GND**| **PB10**| Chuyển đổi chế độ: **ĐIỂM DANH** hoặc **ĐĂNG KÝ THẺ** |
| **Nút KEY (Trên mạch)**| Nút KEY có sẵn góc mạch Black Pill | **PA0** | Nhấn để **XÓA SẠCH THẺ** trong máy |
| **Tụ lọc nguồn** | Chân dài (+) vào 3.3V, chân ngắn (-) vào GND | **3.3V & GND** | Lọc nguồn chống sụt áp |

---

## 4. Hướng dẫn sử dụng các nút bấm và chế độ

* **Nút PB1 (Vào / Ra):** Bấm để chuyển đổi qua lại giữa chế độ **VÀO** (điểm danh đầu giờ) và **RA** (điểm danh lúc tan học). Màn hình OLED sẽ đổi trạng thái tương ứng.
* **Nút PB10 (Chế độ hoạt động):**
  - Mặc định là chế độ **ĐIỂM DANH**: Quẹt thẻ hợp lệ còi sẽ kêu 1 tiếng bíp ngắn và OLED báo `DIEM DANH HOP LE`. Nếu quẹt thẻ chưa đăng ký, còi sẽ bíp 3 tiếng và OLED báo `THE CHUA DANG KY`.
  - Bấm chuyển sang chế độ **ĐĂNG KÝ**: Quẹt thẻ mới vào để máy lưu mã thẻ vào bộ nhớ (lưu được tối đa 15 thẻ sinh viên).
* **Nút KEY (PA0 trên board):** Nhấn nút này khi muốn xóa sạch toàn bộ danh sách thẻ trong bộ nhớ để làm lại từ đầu (còi sẽ kêu 2 tiếng bíp dài và OLED báo `DA XOA HET THE!`).

---

## 5. Hướng dẫn kết nối và xem điểm danh trên Excel

1. Dùng cáp Type-C cắm từ board STM32 vào cổng USB của máy tính.
2. Mở file Excel: **`Diem Danh Sinh Vien.xlsx`**.
3. Trên thanh công cụ trên cùng của Excel, bấm vào tab **Data Streamer**:
   - Bấm nút **Connect a Device** $\rightarrow$ Chọn cổng COM của mạch (ví dụ `COM6`).
   - Bấm nút **Start Data** để bắt đầu nhận dữ liệu.
4. **Cách kiểm tra chế độ gửi bù Offline:**
   - Rút cáp Type-C khỏi máy tính, cắm vào củ sạc hoặc pin dự phòng để đi điểm danh di động: Quẹt thẻ thì OLED báo `DA LUU (OFFLINE: 1)`, `(OFFLINE: 2)...`.
   - Cắm lại cáp vào máy tính, mở Excel bấm *Start Data* rồi quẹt 1 thẻ: Toàn bộ danh sách điểm danh lúc nãy sẽ tự động bắn dồn dập lên Excel rất nhanh và chuẩn xác từng giây!

---

## 6. Hướng dẫn mở dự án và nạp code (STM32CubeIDE)

1. Mở phần mềm **STM32CubeIDE** trên máy tính.
2. Chọn menu `File` $\rightarrow$ `Open Projects from File System...`.
3. Bấm nút `Directory...` và chọn thư mục code **`STM32F411_DiemDanh`**, sau đó bấm **Finish**.
4. Nhấn phím tắt **`Ctrl + B`** để biên dịch (Console báo `0 errors, 0 warnings` là thành công).
5. Cắm mạch nạp **ST-Link V2** vào máy tính (nối 4 chân `3.3V`, `GND`, `SWCLK`, `SWDIO` vào góc mạch Black Pill) rồi bấm nút **Run** (mũi tên màu xanh) để nạp code vào vi điều khiển.
