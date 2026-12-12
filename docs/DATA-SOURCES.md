# Dữ liệu gameplay

Bản rebuild iOSVN dùng tài nguyên từ bộ AOE1 do người dùng cung cấp; ZIP có SHA-256
`46d2db24e732560f54ba4287a7e051822917c49f42bb5d0b7123e1164ad11576` (gói v2, 382 file).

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
