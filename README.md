# Đế Chế iOS

Đế Chế (Age of Empires 1 / Rise of Rome) trên iPhone/iPad, dựa trên engine viết lại mã nguồn mở của Folkert van Verseveld ([folkertvanverseveld/aoe](https://github.com/folkertvanverseveld/aoe), Apache-2.0).

> **Trạng thái của engine gốc:** gameplay còn rất cơ bản, máy chỉ biết đi lấy tài nguyên. Chơi một mình: **Single Player → Random Map → Start Game**, app tự tạo trận và thêm máy.

## Cài đặt

1. Tải IPA (link luôn trỏ bản mới nhất):
   https://github.com/iOSVNNews/DeChe-iOS/releases/latest/download/DeChe.ipa
2. Cài bằng TrollStore / eSign / Sideloadly.
3. Mở app một lần rồi tắt. App tạo thư mục **Tệp → Trên iPhone → Đế Chế**.
4. Chép **thư mục game Age of Empires / Rise of Rome của bạn** (hoặc **file .zip** của thư mục đó, app tự giải nén) vào thư mục đó. Bản EGOPlay (`graphic.drs`, `sound.drs`) cũng dùng được. Thư mục game cần có:
   - `language.dll`
   - `data/` gồm `Interfac.drs`, `Border.drs`, `Terrain.drs`, `graphics.drs`, `sounds.drs`, …
   - `sound/` (không bắt buộc)
5. Mở lại app. App tự tìm thư mục game; bấm **Start**.

Repo không có dữ liệu game, bạn phải dùng bản game của chính mình. Bản Definitive Edition trên Steam không dùng được.

Chữ trong game dùng font Open Sans (đi kèm app, đủ dấu tiếng Việt).

## Điều khiển cảm ứng

| Thao tác | Tác dụng |
|---|---|
| Chạm vào lính / nhà của mình | Chọn |
| Chạm chỗ khác khi đang chọn lính | Ra lệnh: đi, đánh, khai thác, xây |
| Kéo 1 ngón | Cuộn bản đồ |
| Giữ 1 ngón rồi kéo | Khoanh chọn nhiều quân |
| Kéo 2 ngón | Cuộn bản đồ |
| Chụm / tách 2 ngón | Thu nhỏ / phóng to |
| Nút tròn bên phải | Nông dân rảnh, Chọn quân, Nhà chính, Bỏ chọn |
| Chọn nông dân → búa → hình nhà → chạm bản đồ | Xây nhà (nhà ở, nhà lính, kho lương, kho) |
| Nút II góc trái | Tạm dừng |
| Chạm ô chữ | Hiện bàn phím (tên người chơi, chat) |

## Cách hoạt động

- `ios/patch_upstream.py` chép engine gốc rồi sửa một số chỗ có kiểm tra: đổi OpenGL sang OpenGL ES 3, thêm cửa sổ toàn màn hình, thay epoll bằng poll (`ios/compat/bb_epoll.*`), đặt thư mục Documents, font, điều khiển cảm ứng, phóng giao diện về khung 600 px như bản 800×600.
- `ios/CMakeLists.txt` build SDL2 + SDL2_mixer từ mã nguồn, xuất app iOS (CMake → Xcode). Trên Linux cùng file này build được bản thử dùng OpenGL ES 3.
- GitHub Actions build mỗi lần push và mỗi ngày (khi engine gốc có commit mới), phát hành `DeChe.ipa` ở mục Releases.

## Giấy phép

Engine gốc: Apache-2.0 (Folkert van Verseveld). Phần iOS trong repo này: Apache-2.0. Font Open Sans: SIL Open Font License, xem `ios/fonts/LICENSE-OpenSans.txt`. Age of Empires là thương hiệu của Microsoft; repo này không chứa dữ liệu game.
