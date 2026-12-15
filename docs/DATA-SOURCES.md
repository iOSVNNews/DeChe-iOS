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

## Anh hùng trong chiến dịch

Đối chiếu 64 màn CPN/CPX tìm thấy 21 lượt xuất hiện của 13 anh hùng. Bản chơi chiến
dịch ngoại tuyến giữ tên, phe, vị trí, chỉ số cơ bản và các hình SLP gốc theo
[bảng anh hùng](../engine/game/src/world/pc_campaign_heroes.hpp). Invisible Demon
không có hình khi sống trong DAT gốc. Thuyền Cleopatra dùng ba lớp gốc: thân, viền và buồm.
Các màn đã lưu từ bản cũ không tự đổi quân thay thế thành anh hùng; để thấy đầy đủ cần bắt
đầu lại màn. Mã kích hoạt nhiệm vụ và mô phỏng chiến đấu gốc không nằm trong bảng này.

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
nhóm kiến trúc và bốn đời. Mười kiểu sinh bản đồ Random tách riêng, không được cộng vào 64 địa hình chiến dịch.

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

## Ngoại giao trong chiến dịch offline

Trong 64 màn CPN/CPX đã kiểm tra (1.10 và 1.11), sau các khối vật thể là
tám bản ghi người chơi. Phải bỏ qua cả tên có độ dài thay đổi và danh sách
mục tiêu (44 byte/mục) mới tới được phe tiếp theo. Bảng rút gọn dùng 0 cho
đồng minh, 1 cho trung lập, 3 cho kẻ thù. Bảng 32-bit đi kèm dùng 1 cho
chính mình và 2/3/4 lần lượt cho ba thái độ trên. Không suy ra quan hệ từ
ô đường chéo hay từ cách phe đối phương nhìn mình.

Đã đối chiếu đủ 3.584 ô ngoài đường chéo với bảng 16×16 ở phần thiết lập
kịch bản. Giữa các phe thực sự có quân hoặc công trình có 608 quan hệ có
hướng: 269 đồng minh, 96 trung lập, 243 đối địch. Có 17 cặp khác thái độ.
Ví dụ ở *Oppression*, phe 2 là đồng minh của phe 3 theo góc nhìn của phe 2,
nhưng phe 3 xem phe 2 là kẻ thù.

Theo [hướng dẫn PC, mục Diplomacy](https://ftpmirror.your.org/pub/misc/ftp.atari.com/patches/ageofempires/AOE_Manual_EN.pdf#page=42),
quân không tự nhắm dân trung lập nhưng vẫn nhắm quân và nhà trung lập
trong tầm nhìn. Bản port giữ riêng số đội và mục tiêu thắng của màn.
Chỉ liên minh hai chiều mới chia sẻ tầm nhìn qua Chữ viết. File lưu mới
ghi 64 byte thái độ trong phần DCD1; file cũ không có phần này giữ đội
như lúc lưu. Không dùng bảng chiến dịch cho bản đồ thường hay online.

## Dân sửa nhà và thuyền

[Hướng dẫn PC, trang 33](https://www.bestoldgames.net/download/games/age-of-empires/age-of-empires-win-manual.pdf#page=33)
mô tả sửa bằng dân, tốn vật liệu, nhiều dân cùng làm và thao tác riêng cho thuyền chở quân.
Bản này chỉ cho sửa tài sản **của mình**, không dùng tài nguyên của đồng minh.

Trong `data2/empires.dat` (VER 3.7), dân sửa số 156 có tốc độ 0,4. Tác vụ
106 có hệ số 0,75 cho công trình và 5 cho các lớp thuyền 2, 20, 21, 22.
Hình làm việc 466 dùng SLP 628, cùng hình với thợ xây. Bản port tính phần máu
phục hồi mỗi giây của mỗi dân bằng 0,3 chia thời gian xây, hoặc 2 chia
thời gian đóng thuyền. Chẳng hạn, sửa 30/75 máu nhà ở cần khoảng 26,7 giây
với một dân, 13,3 giây với hai dân đã đứng sát nhà.

**Xấp xỉ chi phí:** mỗi thanh máu sửa hết khoảng nửa giá xây hoặc đóng theo
nền văn minh. Bản port làm tròn lên từng loại vật liệu trên tổng máu đã sửa
cho cùng mục tiêu, không làm tròn lại cho từng dân hay lần ra lệnh. Ví dụ
trên hết 6 gỗ nếu nhà có giá 30 gỗ. Với thuyền Cleopatra, DAT số 377 xác nhận
giá tham chiếu 135 gỗ, 75 vàng và thời gian 90 giây, không phải giá sửa trực
tiếp. Thuyền này vẫn chỉ có trong chiến dịch. Đây không phải mô phỏng chính xác mọi
lần trừ tài nguyên của PC, đặc biệt với tường và kỳ quan.

## Quy tắc hiện có

- Tên 12 nền văn minh lấy từ bảng ngôn ngữ chính. Bốn tên bổ sung lấy từ các mục 10246–10249 trong languagex.dll.
- Các hiệu ứng được áp dụng một phần theo dữ liệu EFFECT_RECORDS. Dân Shang giá 35 thực, Palmyran giá 75 thực. Nhà lính Roman giá 106 gỗ. Các dân tộc còn lại dùng giá cơ bản trong bảng.
- Engine mô phỏng thêm 20% sản lượng khi Egyptian lấy vàng, Babylonian lấy đá, Phoenician lấy gỗ và Palmyran khai thác cả bốn loại. Phần lẻ được cộng dồn.
- Chi phí và thời gian lên đời lấy từ các mục 101, 102, 103 của `data2/empires.dat`. Theo [sách hướng dẫn PC](https://www.dosdays.co.uk/media/games/aoe/AOE_Manual.pdf#page=42), cần nhà chính và hai loại nhà khác nhau, đã xây xong, thuộc đời hiện tại. Bến thuyền chỉ tính ở đời I.
- Dân thường đi 1,1 ô mỗi giây trong game. Thời gian mỗi khung đi bộ là 70 ms hoặc 80 ms theo nghề. Sau khi đốn cây, dân lấy 0,55 gỗ mỗi giây. Tốc độ hái quả, đào vàng và đá là 0,45 mỗi giây. Dân giao hàng tại nhà chính, kho lương (quả, lúa) hoặc kho chứa (gỗ, thịt hươu, vàng, đá). Tốc độ trận mặc định 1×, tùy chọn 0,75× hoặc 1,5×.
- Trang bị, phân công dân và nhịp tiến công là quy tắc của bản port. Mức Dễ, Vừa, Khó có mục tiêu lần lượt 8, 10, 12 dân. AI cần lên đời và đủ quân trước khi chủ động tiến công. Tỉ lệ nước trên bản đồ làm tăng thời gian chuẩn bị. Quân vẫn tự vệ khi có địch ở gần.

## Đối chiếu công nghệ bổ sung

Tiếp tục dùng `data2/empires.dat` của Rise of Rome đi cùng gói v3 ở trên. Giá, thời gian nghiên cứu và biểu tượng trong `pc_rules.hpp` được đối chiếu với DAT, gồm cả Kiếm ngắn (64) và Cẩu đá thần (36).
Các mục đó không bảo đảm mọi hiệu ứng đã được mô phỏng.

- Hậu cần (121, hiệu ứng 200): dòng lính bộ binh nhà Barracks và Slinger thuộc
  nhóm được giảm 0,5 suất; quân ở Archery Range vẫn tính một suất. Hàng chờ
  và HUD sử dụng nửa suất, không làm tròn trước khi xét sinh quân.
- Ba cấp nâng gỗ (107, 32, 110) cộng dồn tốc độ làm việc và số gỗ mang mỗi
  chuyến. Công Thành (111) cộng dồn với Đào Đá (109) đối với dân đào đá.
- Bảng khóa Palmyran và Macedonian theo hiệu ứng dân tộc 207 và 206, có xét công nghệ tiên quyết. Các nền văn minh khác chưa được rà lại toàn bộ.

## Đời khởi đầu ngoại tuyến

Theo [hướng dẫn Age of Empires gốc, trang 16 và 50](https://ftpmirror.your.org/pub/misc/ftp.atari.com/patches/ageofempires/AOE_Manual_EN.pdf),
Du mục bắt đầu ở đời Đá và người chơi tự chọn chỗ dựng Nhà chính. Bản iOS áp dụng Du mục
cho cả người và AI; Nhà chính đầu tiên vẫn dùng giá xây thông thường. Hậu Sắt bắt đầu ở đời
Sắt với các công nghệ có thể nghiên cứu của văn minh đã hoàn tất, không cấp thêm tài nguyên
hay nâng trang bị riêng của bản iOS. Các lựa chọn không đổi luật chơi online hoặc chiến dịch.
