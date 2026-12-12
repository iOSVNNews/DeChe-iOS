# Đế Chế iOS

Đế Chế (Age of Empires 1 / Rise of Rome) trên iPhone/iPad, dựa trên engine viết lại mã nguồn mở của Folkert van Verseveld ([folkertvanverseveld/aoe](https://github.com/folkertvanverseveld/aoe), Apache-2.0).

> **Trạng thái của engine gốc:** gameplay còn rất cơ bản. Nút "Single Player → Start Game" chưa làm. Muốn chơi thì vào **Multiplayer → host game**, nhập tên, bấm Claim, tăng số người chơi, tích "I'm Ready" rồi bấm Start Game. Máy chỉ biết đi lấy tài nguyên.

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

Font gốc của game (không bắt buộc): chép `COPRGTB.TTF`, `COPRGTL.TTF`, `ARIAL.TTF` vào thư mục `Fonts`. Nếu không có, app dùng font DejaVu đi kèm.

## Điều khiển cảm ứng

| Thao tác | Tác dụng |
|---|---|
| Chạm | Click chuột trái: chọn quân, bấm nút |
| Giữ khoảng 0,4 giây | Click chuột phải: ra lệnh đi, đánh, khai thác |
| Kéo 1 ngón | Khoanh chọn nhiều quân |
| Kéo 2 ngón | Cuộn bản đồ |
| Chụm / tách 2 ngón (trong trận) | Thu nhỏ / phóng to |
| Chạm ô chữ | Hiện bàn phím (tên người chơi, chat) |

## Cách hoạt động

- `ios/patch_upstream.py` chép engine gốc rồi sửa một số chỗ có kiểm tra: đổi OpenGL sang OpenGL ES 3, thêm cửa sổ toàn màn hình, thay epoll bằng poll (`ios/compat/bb_epoll.*`), đặt thư mục Documents, font, điều khiển cảm ứng, phóng giao diện về khung 600 px như bản 800×600.
- `ios/CMakeLists.txt` build SDL2 + SDL2_mixer từ mã nguồn, xuất app iOS (CMake → Xcode). Trên Linux cùng file này build được bản thử dùng OpenGL ES 3.
- GitHub Actions build mỗi lần push và mỗi ngày (khi engine gốc có commit mới), phát hành `DeChe.ipa` ở mục Releases.

## Giấy phép

Engine gốc: Apache-2.0 (Folkert van Verseveld). Phần iOS trong repo này: Apache-2.0. Font DejaVu: xem `ios/fonts/LICENSE-DejaVu.txt`. Age of Empires là thương hiệu của Microsoft; repo này không chứa dữ liệu game.
