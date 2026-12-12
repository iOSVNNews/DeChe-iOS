# Dữ liệu gameplay

Bản port sử dụng 382 tệp tài nguyên của AOE1 và 247 tệp của AOEFULL do người dùng cung cấp.
Gói v3 có SHA-256 `f572d94bad80e8c57c2da0d39258244ebd7d4e9145ac4b3d17d928446e81a5b9`.
Hàm đọc địa hình giải nén từng màn từ CPN/CPX. [Danh mục bản đồ](../engine/game/src/world/pc_maps.hpp) liệt kê 64 địa hình khác nhau theo tên tệp, vị trí màn, kích thước và tỉ lệ nước, rừng.

Các thông số dưới đây đã đối chiếu với `UNIT_RECORDS` sinh từ `empires.dat` trong
[ericsnguyen9941/decheonline](https://github.com/ericsnguyen9941/decheonline), commit
`78e6deab8acb78de935cee8d8cc103c114fc58f0`.

| Đối tượng | HP | Giá | Thời gian tạo/xây |
|---|---:|---|---:|
| Town Center | 600 | 200 gỗ | 60 giây |
| Barracks | 350 | 125 gỗ | 30 giây |
| House | 75 | 30 gỗ | 20 giây |
| Granary / Storage Pit | 350 | 120 gỗ | 30 giây |
| Villager | 25 | 50 thực | 20 giây |
| Clubman | 40 | 50 thực | 26 giây |

Tốc độ cơ bản: dân 1,1 ô/giây, Clubman 1,2 ô/giây. Sức đánh cơ bản của Clubman là 3.
Đây là đối chiếu thông số, chưa đưa toàn bộ bộ mô phỏng TypeScript hay các hiệu ứng
văn minh/công nghệ của decheonline vào engine C++. Thời gian xây thực tế và nhịp
chiến đấu trong engine hiện vẫn được đơn giản hóa theo hoạt ảnh.

## Quy tắc hiện có

- Tên 12 nền văn minh lấy từ bảng ngôn ngữ chính. Bốn tên bổ sung lấy từ các mục 10246–10249 trong languagex.dll.
- Các hiệu ứng được áp dụng một phần theo dữ liệu EFFECT_RECORDS. Dân Shang giá 35 thực, Palmyran giá 75 thực. Nhà lính Roman giá 106 gỗ. Các dân tộc còn lại dùng giá cơ bản trong bảng.
- Engine mô phỏng thêm 20% sản lượng khi Egyptian lấy vàng, Babylonian lấy đá, Phoenician lấy gỗ và Palmyran khai thác cả bốn loại. Phần lẻ được cộng dồn.
- Chi phí lên đời, trang bị, phân công dân và nhịp tiến công là quy tắc của bản port. Mức Dễ, Vừa, Khó có mục tiêu lần lượt 8, 10, 12 dân. AI cần lên đời và đủ quân trước khi chủ động tiến công. Tỉ lệ nước trên bản đồ làm tăng thời gian chuẩn bị. Quân vẫn tự vệ khi có địch ở gần.
