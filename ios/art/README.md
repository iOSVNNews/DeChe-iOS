# Tranh nền màn hình chính

- Tạo bằng công cụ imagegen tích hợp, từ ảnh tham khảo do người dùng gửi.
- `main-menu.png`: ảnh gốc 1672×941.
- `main-menu.bmp`: chuyển định dạng RGB24 để SDL2 nạp trực tiếp; nhúng vào IPA, không cần tải qua mạng.
- Nút menu được vẽ và xử lý trong code, không nằm trong tranh.
- Bản PNG giống hệt trong `../Assets.xcassets/MenuLaunch.imageset` được iOS dùng làm ảnh khi khởi động qua `UILaunchScreen`. Xem [tài liệu Apple](https://developer.apple.com/documentation/bundleresources/information-property-list/uilaunchscreen).
- Chủ đề: đền cổ, hoàng hôn, tiêu đề Đế Chế Rebuild.

Prompt đã dùng:

```text
Use case: stylized-concept.
Asset type: final landscape background artwork for an iOS real-time strategy game's main menu, 16:9, high resolution.
Input image 1 is composition and mood reference only: the classic Age of Empires Rise of Rome menu with a monumental classical temple, warm sunset, dark columns and bronze lettering.
Primary request: recreate that nostalgic historical RTS main-menu aesthetic with fresh, polished artwork. An imposing ancient Greek/Roman temple viewed from a low diagonal angle, fluted massive stone columns on the right, triangular pediment across the upper half, dramatic amber sunset and distant ancient city to the left. Rich golden sandstone, burnt orange sky, deep brown shadows. Painterly cinematic game key art, detailed stone, warm rim light, no people. Preserve the reference's recognizable architectural composition but expand naturally to widescreen.
Text (verbatim): "ĐẾ CHẾ" on the first line and "REBUILD" directly below it. This is the ONLY text in the image. Exact Vietnamese diacritics on ĐẾ CHẾ. Large beautifully crafted classical Roman serif logo centered horizontally in the upper 28% of the image, dark crimson enamel letters with beveled gold/bronze edges and subtle engraved ornament, highly legible. NO Age of Empires logo, NO other words.
The middle and lower center (35% to 82% height) must be calm and dark enough for three real interactive menu buttons to be placed later in code. Keep temple detail visible there with soft shadows, do NOT draw buttons, frames, labels or interface elements into the artwork. Keep all logo text well inside a 10% horizontal safe margin, no text touching edges. Full bleed landscape art, no border, no watermark, no copyright text.
```

