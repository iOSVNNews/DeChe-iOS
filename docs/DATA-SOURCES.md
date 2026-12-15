# Dữ liệu gameplay

Bản port sử dụng 382 tệp tài nguyên của AOE1 và 247 tệp của AOEFULL do người dùng cung cấp.
Gói v3 có SHA-256 `f572d94bad80e8c57c2da0d39258244ebd7d4e9145ac4b3d17d928446e81a5b9`.
Hàm đọc địa hình giải nén từng màn từ CPN/CPX. [Danh mục bản đồ](../engine/game/src/world/pc_maps.hpp) liệt kê 64 địa hình khác nhau theo tên tệp, vị trí màn, kích thước và tỉ lệ nước, rừng.

## So sánh hai bản cài

| Nhóm | AOE1 | AOEFULL |
|---|---:|---:|
| Tệp Empires.dat riêng | 2 | 0 |
| Tệp AI / PER | 183 / 16 | 127 / 10 |
| Tệp chiến dịch CPN và CPX | 8 | 11 |
| Địa hình đưa vào trận sau khi loại trùng theo thứ tự AOE1 trước | 55 | 9 bổ sung |

So từng mã tài nguyên và SHA-256 nội dung của mục DRS cho thấy AOE1 đã có đủ 764 mục
trong graphic.drs và 208 mục trong sound.drs của AOEFULL. Bản AOE1 tách địa hình, viền
và âm thanh giao diện sang các kho riêng. Khi trùng mã trong cùng một loại tài nguyên,
data2 được ưu tiên hơn data. Giao diện hai bản khác nhau nên gói giữ riêng thư mục AOEFULL.

## Chuyển dữ liệu PC sang C++

[Trình chuyển đổi](../tools/convert-pc.mjs) dùng bộ đọc TypeScript của
[ericsnguyen9941/decheonline](https://github.com/ericsnguyen9941/decheonline/tree/78e6deab8acb78de935cee8d8cc103c114fc58f0/packages/data)
ở commit `78e6deab8acb78de935cee8d8cc103c114fc58f0`. Để tạo lại bảng, dùng Node với tsx đã cài trong bản checkout decheonline bên cạnh kho này.

```powershell
../decheonline/node_modules/.bin/tsx.cmd tools/convert-pc.mjs "C:/Games/AOE1" ../decheonline
```

Thêm đường dẫn thư mục đầu ra làm đối số cuối để xuất hai tệp JSON nén gzip. Công cụ
đọc đến cuối cả hai tệp DAT và kiểm tra các trường sau khi ghi rồi đọc lại. Dữ liệu nhị phân
ghi lại khác bản gốc. IPA giữ nguyên DAT trong gói ZIP và dùng [bảng C++](../engine/game/src/world/pc_rules.hpp)
đã tạo sẵn, không cần cài Node trên thiết bị.

| Nguồn | Nền văn minh chơi được | Mục công nghệ | Hiệu ứng | Cấu hình sinh bản đồ |
|---|---:|---:|---:|---:|
| data/Empires.dat | 12 | 118 | 140 | 5 |
| data2/empires.dat | 16 | 127 | 218 | 10 |

Bản port dùng bảng Rise of Rome cho máu, giá cơ bản, thời gian, biểu tượng và các lớp hình
của 17 loại công trình và 10 loại dân, quân, thuyền. Hình công trình trên bản đồ thay đổi theo năm
nhóm kiến trúc và bốn đời. Mười cấu hình sinh bản đồ chỉ được giải mã trong bước chuyển đổi.
Chúng chưa chạy trong game và không được cộng vào 64 địa hình chiến dịch.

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
văn minh/công nghệ của decheonline vào engine C++. Thời gian xây của một dân tính theo nhịp mô phỏng. Nhiều dân cùng xây đóng góp song song. Cách xử lý giáp, đạn, chuyển đổi quân và hiệu ứng văn minh còn đơn giản.

Bảng công nghệ bổ sung lấy giá, thời gian, đời và biểu tượng từ 12 mục của DAT. Kho lương mở tường và chòi canh. Chợ có ba cấp ruộng, các nâng cấp gỗ, vàng, đá và bánh xe. Nhà chính phủ có Quý tộc, Kỹ thuật và Kiến trúc. Các hiệu ứng tương ứng được áp dụng bằng mã C++ cho những quân và nhà đã hỗ trợ.

## Quy tắc hiện có

- Tên 12 nền văn minh lấy từ bảng ngôn ngữ chính. Bốn tên bổ sung lấy từ các mục 10246–10249 trong languagex.dll.
- Các hiệu ứng được áp dụng một phần theo dữ liệu EFFECT_RECORDS. Dân Shang giá 35 thực, Palmyran giá 75 thực. Nhà lính Roman giá 106 gỗ. Các dân tộc còn lại dùng giá cơ bản trong bảng.
- Engine mô phỏng thêm 20% sản lượng khi Egyptian lấy vàng, Babylonian lấy đá, Phoenician lấy gỗ và Palmyran khai thác cả bốn loại. Phần lẻ được cộng dồn.
- Chi phí và thời gian lên đời lấy từ các mục 101, 102, 103 của data2/empires.dat. Bản port chưa áp dụng đầy đủ điều kiện công trình và công nghệ.
- Dân thường đi 1,1 ô mỗi giây trong game. Thời gian mỗi khung đi bộ là 70 ms hoặc 80 ms theo nghề. Sau khi đốn cây, dân lấy 0,55 gỗ mỗi giây. Tốc độ hái quả, đào vàng và đá là 0,45 mỗi giây. Dân giao hàng tại nhà chính, kho lương (quả, lúa) hoặc kho chứa (gỗ, thịt hươu, vàng, đá). Tốc độ trận mặc định 1×, tùy chọn 0,75× hoặc 1,5×.
- Trang bị, phân công dân và nhịp tiến công là quy tắc của bản port. Mức Dễ, Vừa, Khó có mục tiêu lần lượt 8, 10, 12 dân. AI cần lên đời và đủ quân trước khi chủ động tiến công. Tỉ lệ nước trên bản đồ làm tăng thời gian chuẩn bị. Quân vẫn tự vệ khi có địch ở gần.

## Đối chiếu công nghệ bổ sung

Tiếp tục dùng `data2/empires.dat` của Rise of Rome đi cùng gói v3 ở trên. Đã so sánh
71 mục hiện có trong `pc_rules.hpp`: giá, thời gian nghiên cứu và biểu tượng khớp DAT.
Các mục đó không bảo đảm mọi hiệu ứng đã được mô phỏng.

- Hậu cần (121, hiệu ứng 200): dòng lính bộ binh nhà Barracks và Slinger thuộc
  nhóm được giảm 0,5 suất; quân ở Archery Range vẫn tính một suất. Hàng chờ
  và HUD sử dụng nửa suất, không làm tròn trước khi xét sinh quân.
- Ba cấp nâng gỗ (107, 32, 110) cộng dồn tốc độ làm việc và số gỗ mang mỗi
  chuyến. Công Thành (111) cộng dồn với Đào Đá (109) đối với dân đào đá.
- DAT khóa Hậu cần cho Palmyran, Kỹ thuật cho Assyrian và Công Thành cho
  Macedonian. Đây là ba khóa được đối chiếu, không phải toàn bộ bảng khóa.
