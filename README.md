# Đế Chế Rebuild

**Bản rebuild cho iPhone/iPad do iOSVN phát triển.** Age of Empires © Microsoft / Ensemble Studios. Bản port iOS © iOSVN.
Phần rebuild phát hành theo [GPLv3 hoặc mới hơn](LICENSE); xem [ghi công và giấy phép thành phần](NOTICE.md).

<img src="ios/Assets.xcassets/AppIcon.appiconset/icon-1024.png" width="160" alt="Icon Đế Chế Rebuild">

Đế Chế (Age of Empires 1 / Rise of Rome) trên iPhone/iPad, dựa trên engine viết lại mã nguồn mở của Folkert van Verseveld ([folkertvanverseveld/aoe](https://github.com/folkertvanverseveld/aoe), Apache-2.0).

Màn hình chính dùng tranh đền cổ lúc hoàng hôn với tiêu đề **Đế Chế Rebuild**, các nút **Chơi ngay**, **Online — Sắp có**, **Cài đặt**. Online hiện là mục chờ cho bản sau. Thanh tài nguyên và nút trong trận được thiết kế lại cho màn hình cảm ứng.

<img src="docs/screenshots/home.png" width="960" alt="Màn hình chính Đế Chế Rebuild trên app đang chạy">

## Chơi một trận

Vào **Cài đặt** để chọn một trong 64 địa hình lấy từ các tệp chiến dịch PC, 16 nền văn minh, 1–7 đối thủ máy, độ khó và lượng tài nguyên. Chọn **Đóng → Chơi ngay**. Bạn có thể đổi bản đồ bằng cách bấm vào tên bản đồ, rồi chuyển trang.

| Thao tác | Cách thực hiện |
|---|---|
| Chọn dân | Chạm gần dân hoặc bấm **Khoanh dân** rồi kéo hình chữ nhật. **Dân rảnh** chọn tất cả dân đang rảnh. |
| Chọn cả nhóm | Giữ 0,38 giây rồi kéo. Chạm chân dung bên dưới để chọn riêng một người. |
| Di chuyển, làm việc | Chọn đơn vị rồi chạm đích. Dân có thể chạm cây, quả, mỏ hoặc chọn **Khai thác**. |
| Xây nhà | Chọn dân, bấm **Xây nhà**, chạm hình nhà rồi chạm ô trống. Có thể chọn nhiều dân cùng xây. |
| Xin dân, lên đời | Chọn **Nhà chính**. Có bốn đời, mỗi lần lên đời tăng sản lượng thu thập thêm 25% so với đời đầu. |
| Xin lính, nâng trang bị | Chọn **Nhà lính** để xin lính. Từ đời 2, chọn **Kho chứa** để nâng trang bị. Mỗi cấp cộng 5 máu và 1 công cho lính hiện có và lính mới. |
| Xem bản đồ | Vuốt để di chuyển, dùng hai ngón để thu phóng, chạm hoặc kéo trên bản đồ nhỏ để chuyển vị trí. |
| Xem 8 bên | Bấm **Bản đồ** trên thanh trên cùng. Chạm một điểm rồi bấm **Trở lại trận** để xem khu vực đó. |

Để thử địa hình lớn nhất, vào **Cài đặt**, chạm tên bản đồ và chọn **Birth of Rome** ở trang 2/8. Bản đồ này rộng 250 × 250 ô. Đặt số đối thủ là 7 để chơi với đủ 8 bên.
| Kết thúc trận | **Menu → Kết thúc trận và về menu**. **Quay lại** sẽ đóng bảng mà vẫn giữ trận. |

Ảnh từ bản chạy thử trên Linux với dữ liệu nhúng trong IPA, 1 người chơi và 7 máy.

<img src="docs/screenshots/rome-wide.png" width="960" alt="Căn cứ Yamato trên bản đồ Birth of Rome sau khi thu nhỏ bằng hai ngón">

<img src="docs/screenshots/rome-map.png" width="960" alt="Toàn bản đồ 250 × 250 ô và vị trí của 8 bên">

### Phạm vi bản port

Hình công trình dùng năm nhóm kiến trúc và thay đổi theo đời dựa trên bảng được chuyển từ `data2/empires.dat`. Engine viết lại hỗ trợ trận đấu với AI, dân, lính chùy, bốn công trình có thể xây và các lệnh trong bảng trên. Dữ liệu địa hình PC được chuyển sang các loại ô mà engine hỗ trợ, với rừng được lấy mẫu và khu căn cứ, tài nguyên được bố trí lại cho đấu tự do. Nếu thiếu tệp chiến dịch ở bản tự cài dữ liệu, game sinh địa hình thay thế.

Chưa hỗ trợ nhiệm vụ chiến dịch, lưu/tải trận, chạy nguyên bản kịch bản AI Windows, hải chiến, chơi mạng hoặc đầy đủ quân và công nghệ từng nước. Đường đi còn đơn giản, đơn vị có thể đi qua nước và vật cản. Các khác biệt về nền văn minh mới áp dụng cho một số chi phí và tốc độ thu thập. Xem [dữ liệu gameplay](docs/DATA-SOURCES.md).

## Cài đặt

1. Tải IPA (link luôn trỏ bản mới nhất):
   https://github.com/iOSVNNews/DeChe-iOS/releases/latest/download/DeChe.ipa
2. Cài bằng TrollStore / eSign / Sideloadly.
3. **Bản phát hành đã nhúng dữ liệu:** mở app, app tự tạo thư mục **Tệp → Trên iPhone → Đế Chế Rebuild** và giải nén dữ liệu lần đầu. Không cần tải hay chép thêm ZIP. Các lần mở sau dùng lại dữ liệu đã giải nén.
4. Đợi app chuẩn bị dữ liệu lần đầu, rồi bấm **Chơi ngay**.

Hỗ trợ iPhone/iPad, mục tiêu iOS **15.0 trở lên**, giao diện ngang. IPA cần được ký/cài phù hợp với thiết bị; bản build GitHub dùng chữ ký ad-hoc. Kiểm tra tự động gồm gameplay và giải nén dữ liệu trên Linux, build arm64 bằng Xcode; chưa thay thế việc thử cảm ứng/đồ họa trên iPhone thực tế.

Nếu dùng bản tự build không nhúng dữ liệu, chép **thư mục game Age of Empires / Rise of Rome của bạn** hoặc **file .zip** vào thư mục của app. Bản EGOPlay (`graphic.drs`, `sound.drs`) cũng dùng được. Thư mục game cần có:
   - `language.dll`
   - `data/` gồm `Interfac.drs`, `Border.drs`, `Terrain.drs`, `graphics.drs`, `sounds.drs`, …
   - `sound/` (không bắt buộc)
Mở lại app; nếu gặp lỗi, vào **Cài đặt → Thử lại dữ liệu**. App kiểm tra CRC từng file, giải nén vào thư mục tạm rồi mới thay dữ liệu cũ. ZIP lỗi được giữ lại và báo lỗi trên màn hình thiết lập.

Mã nguồn không chứa bộ cài game. GitHub Actions lấy gói tài nguyên [assets-ror-v3](https://github.com/iOSVNNews/DeChe-iOS/releases/tag/assets-ror-v3), kiểm tra SHA-256 rồi nhúng vào IPA. Gói v3 có **629 tệp, 244,3 MB sau giải nén**. Bộ chính AOE1 có 382 tệp. Thư mục AOEFULL có 247 tệp, giữ riêng các phiên bản trùng tên và bổ sung bản đồ. Tệp ngôn ngữ được đọc như bảng dữ liệu. Không kèm chương trình Windows, plugin hay savegame cá nhân.

Bản mới tự nâng cấp dữ liệu đã giải nén khi gói nhúng thay đổi. File tùy chỉnh không bị pack mới thay thế được giữ lại. Bộ đọc ghép dữ liệu theo loại tài nguyên và ID; `data2` ưu tiên hơn `data`, bao gồm hình kho lương **722** và nhà ở **723** của nhóm kiến trúc La Mã.

Chữ trong game dùng font Open Sans (đi kèm app, đủ dấu tiếng Việt).

## Cách hoạt động

- `engine/` chứa engine gốc cùng các thay đổi gameplay; `ios/compat/` nối OpenGL ES 3, poll thay epoll, thư mục Documents, giải nén dữ liệu và điều khiển cảm ứng.
- `ios/CMakeLists.txt` build SDL2 + SDL2_mixer từ mã nguồn, xuất app iOS (CMake → Xcode). Trên Linux cùng file này build được bản thử dùng OpenGL ES 3.
- GitHub Actions kiểm tra gameplay, thử 64 bản đồ với 2 và 8 bên, mở Cài đặt, chọn dân, xây nhà, luyện quân, lên đời, thoát về menu và vào trận lần nữa trên Linux trước khi build. Bố cục được kiểm tra ở 1280×600, 800×600 và 1920×900. Push lên `main` tự phát hành `DeChe.ipa`; nhánh khác tạo ảnh/log kiểm tra và không phát hành IPA.

Build iOS có dữ liệu: thêm `-DBB_DATA_ZIP=/path/to/DeChe-data.zip -DBB_DATA_SHA256=<SHA-256>` vào lệnh CMake. Dữ liệu phải nằm ở gốc ZIP theo cấu trúc `data/`, `data2/`, `sound/`, `language.dll`, `languagex.dll`.

Kiểm tra gameplay không cần màn hình trên Linux (cài SDL2, SDL2_mixer và GLES):

```sh
cmake -S ios -B build-tests -DBB_GAMEPLAY_TESTS=ON -DCMAKE_BUILD_TYPE=Debug
cmake --build build-tests --parallel 2
DECHE_TEST_DATA_ZIP=/path/to/DeChe-data.zip ctest --test-dir build-tests --output-on-failure
```

## Giấy phép

Rebuild: © 2026 iOSVN, GPL-3.0-or-later, xem [LICENSE](LICENSE). Engine gốc của Folkert van Verseveld giữ Apache-2.0; các thư viện và font giữ giấy phép riêng. Xem [NOTICE.md](NOTICE.md). Age of Empires và tài nguyên game thuộc Microsoft; giấy phép mã nguồn không cấp quyền đối với tài nguyên game.

Thông số đơn vị được đối chiếu với [decheonline](https://github.com/ericsnguyen9941/decheonline); chi tiết và giới hạn ở [docs/DATA-SOURCES.md](docs/DATA-SOURCES.md).
