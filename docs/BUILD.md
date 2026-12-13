# Tự biên dịch và kiểm thử

Bản IPA trên GitHub dùng chữ ký ad-hoc. Các ảnh trong README được chụp từ bản chạy thử trên Linux. Cần thử trực tiếp trên iPhone hoặc iPad để đánh giá tốc độ và cảm ứng.

Nếu dùng bản tự build không nhúng dữ liệu, chép **thư mục game Age of Empires / Rise of Rome của bạn** hoặc **file .zip** vào thư mục của app. Bản EGOPlay (`graphic.drs`, `sound.drs`) cũng dùng được. Thư mục game cần có:
   - `language.dll`
   - `data/` gồm `Interfac.drs`, `Border.drs`, `Terrain.drs`, `graphics.drs`, `sounds.drs`, …
   - `sound/` (không bắt buộc)
Mở lại app; nếu gặp lỗi, vào **Cài đặt → Thử lại dữ liệu**. App kiểm tra CRC từng file, giải nén vào thư mục tạm rồi mới thay dữ liệu cũ. ZIP lỗi được giữ lại và báo lỗi trên màn hình thiết lập.

Mã nguồn không chứa bộ cài game. GitHub Actions lấy gói tài nguyên [assets-ror-v3](https://github.com/iOSVNNews/DeChe-iOS/releases/tag/assets-ror-v3), kiểm tra SHA-256 rồi nhúng vào IPA. Gói v3 có **629 tệp, 244,3 MB sau giải nén**. Bộ chính AOE1 có 382 tệp. Thư mục AOEFULL có 247 tệp, giữ riêng các phiên bản trùng tên và bổ sung bản đồ. Tệp ngôn ngữ được đọc như bảng dữ liệu. Không kèm chương trình Windows, plugin hay savegame cá nhân.

Bản mới tự nâng cấp dữ liệu đã giải nén khi gói nhúng thay đổi. File tùy chỉnh không bị pack mới thay thế được giữ lại. Bộ đọc ghép dữ liệu theo loại tài nguyên và ID; `data2` ưu tiên hơn `data`, bao gồm hình kho lương **722** và nhà ở **723** của nhóm kiến trúc La Mã.

Chữ trong game dùng font Open Sans (đi kèm app, đủ dấu tiếng Việt).

## Nhạc trong IPA

GitHub Actions chạy `bash tools/render-music.sh DeChe-data.zip music` trên Ubuntu với FluidSynth, fluid-soundfont-gm và FFmpeg. Bước này tạo 12 tệp MP3, kiểm tra mức tín hiệu rồi chuyển chúng cho bước đóng gói iOS. Khi tự build, truyền `-DBB_MUSIC_DIR=/path/to/music` cho CMake. Khi chạy thử giao diện trên Linux, đặt thư mục `music` cạnh chương trình DeChe.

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
