# Đế Chế Rebuild

Phần rebuild và các cải tiến cho iOS: © 2026 iOSVN.
Phát hành bản kết hợp theo GNU GPL v3.0 hoặc mới hơn (GPL-3.0-or-later), xem `LICENSE`.
Dòng ghi công trong app: **© iOSVN**.

Engine gốc của Folkert van Verseveld lấy từ `folkertvanverseveld/aoe`, commit `8894335d`,
giữ giấy phép Apache-2.0 và các thông báo gốc tại `engine/LICENSE`, `engine/NOTICE.md`.
GPLv3 của phần rebuild không xóa quyền sử dụng mã nguồn gốc theo Apache-2.0.
Giấy phép Apache-2.0 trước đây của phần tích hợp cũng được giữ ở `LICENSES/Apache-2.0.txt`.

Dear ImGui: MIT, xem `engine/imgui/LICENSE.txt`.
miniz 1.09: public domain, Rich Geldreich; bản này sửa CRC-32 để chạy đúng trên LP64.
Tracy: BSD-3-Clause. SDL2 và SDL2_mixer: zlib.
Open Sans: SIL Open Font License, xem `ios/fonts/LICENSE-OpenSans.txt`.
Các bản giấy phép được kèm trong thư mục `licenses/` của app.

Age of Empires và tài nguyên game thuộc Microsoft/Ensemble Studios.
Đây là bản rebuild của người hâm mộ; giấy phép mã nguồn không cấp quyền đối với
tài nguyên game và không thể hiện sự bảo trợ của Microsoft.

Icon mới được tạo bằng công cụ imagegen tích hợp, chủ đề thành cổ màu đồng/vàng,
nền xanh đậm, chữ **Đế Chế Rebuild**. Prompt cuối: giữ hình thành cổ, thay riêng chữ
`iOSVN` thành `Đế Chế` và `Rebuild` trên hai dòng; icon vuông, nền kín.

Tranh nền menu được tạo bằng imagegen tích hợp theo ảnh tham khảo người dùng:
đền cổ, hoàng hôn, tiêu đề **Đế Chế Rebuild**. Prompt và thông tin chuyển định dạng
được lưu tại `ios/art/README.md`; các nút tương tác được vẽ bằng mã nguồn.
