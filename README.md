# Đế Chế Rebuild

**Bản rebuild cho iPhone/iPad do iOSVN phát triển.** Trong app hiển thị nhỏ **© iOSVN**.
Phần rebuild phát hành theo [GPLv3 hoặc mới hơn](LICENSE); xem [ghi công và giấy phép thành phần](NOTICE.md).

<img src="ios/Assets.xcassets/AppIcon.appiconset/icon-1024.png" width="160" alt="Icon Đế Chế Rebuild">

Đế Chế (Age of Empires 1 / Rise of Rome) trên iPhone/iPad, dựa trên engine viết lại mã nguồn mở của Folkert van Verseveld ([folkertvanverseveld/aoe](https://github.com/folkertvanverseveld/aoe), Apache-2.0).

Màn hình chính dùng tranh đền cổ lúc hoàng hôn với tiêu đề **Đế Chế Rebuild**, các nút **Chơi ngay**, **Online — Sắp có**, **Cài đặt**. Online hiện là mục chờ cho bản sau. Thanh tài nguyên và nút trong trận được thiết kế lại cho màn hình cảm ứng.

<img src="docs/screenshots/home.png" width="960" alt="Màn hình chính Đế Chế Rebuild trên app đang chạy">

Đây là bản làm lại đang phát triển, chưa có đủ tính năng AoE PC: chưa hỗ trợ chiến dịch, lưu/tải trận, lên đời và toàn bộ hệ quân/công nghệ. Di chuyển chưa có tìm đường đầy đủ. Hiện có dân, Clubman, khai thác, xây nhà và luyện quân theo hàng đợi.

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

Mã nguồn không chứa dữ liệu game. Workflow lấy gói tài nguyên riêng ở release `assets-ror-v2`, kiểm tra SHA-256 rồi nhúng vào IPA. Gói v2 có **382 file, 83,5 MB sau giải nén**: dữ liệu `data` + `data2`, âm thanh, campaign, scenario, AI script, help/learn và tài nguyên phụ từ bộ cài được cung cấp. Không kèm chương trình Windows, DLL plugin hoặc savegame cá nhân. Có file campaign/AI script không có nghĩa engine iOS đã chạy được các chế độ đó; giới hạn tính năng ở trên vẫn áp dụng. Bản Definitive Edition trên Steam không dùng được.

Bản mới tự nâng cấp dữ liệu đã giải nén khi gói nhúng thay đổi. File tùy chỉnh không bị pack mới thay thế được giữ lại. Bộ đọc ghép dữ liệu theo loại tài nguyên và ID; `data2` ưu tiên hơn `data`, bao gồm ảnh Granary **723** của Rise of Rome.

Chữ trong game dùng font Open Sans (đi kèm app, đủ dấu tiếng Việt).

## Cách hoạt động

- `engine/` chứa engine gốc cùng các thay đổi gameplay; `ios/compat/` nối OpenGL ES 3, poll thay epoll, thư mục Documents, giải nén dữ liệu và điều khiển cảm ứng.
- `ios/CMakeLists.txt` build SDL2 + SDL2_mixer từ mã nguồn, xuất app iOS (CMake → Xcode). Trên Linux cùng file này build được bản thử dùng OpenGL ES 3.
- GitHub Actions kiểm tra gameplay, nạp toàn bộ asset, bấm nút Chơi ngay, thoát về menu và vào trận lần nữa trên Linux trước khi build. Bố cục được kiểm tra ở 1280×600 và 800×600. Push lên `main` tự phát hành `DeChe.ipa`; nhánh khác tạo ảnh/log kiểm tra và không phát hành IPA.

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
